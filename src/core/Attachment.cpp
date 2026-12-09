/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include "Attachment.h"

#include <sodium.h>

#ifdef HAVE_BLAKE3
#include <blake3.h>
#endif

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <sstream>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <unistd.h>

#include "utf8proc.h"

namespace PWSAttachment {

namespace {

class ScopedFd {
public:
  explicit ScopedFd(int fd = -1) noexcept : m_fd(fd) {}
  ~ScopedFd() { Close(); }

  ScopedFd(const ScopedFd &) = delete;
  ScopedFd &operator=(const ScopedFd &) = delete;

  ScopedFd(ScopedFd &&other) noexcept : m_fd(other.m_fd) { other.m_fd = -1; }
  ScopedFd &operator=(ScopedFd &&other) noexcept
  {
    if (this != &other) {
      Close();
      m_fd = other.m_fd;
      other.m_fd = -1;
    }
    return *this;
  }

  int get() const noexcept { return m_fd; }
  bool valid() const noexcept { return m_fd >= 0; }
  void reset(int fd = -1) noexcept
  {
    Close();
    m_fd = fd;
  }

private:
  void Close() noexcept
  {
    if (m_fd >= 0) {
      ::close(m_fd);
      m_fd = -1;
    }
  }
  int m_fd{-1};
};

void AppendU32LE(std::vector<uint8_t> &out, uint32_t v)
{
  out.push_back(static_cast<uint8_t>(v & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void AppendU64LE(std::vector<uint8_t> &out, uint64_t v)
{
  for (unsigned shift = 0; shift < 64; shift += 8) {
    out.push_back(static_cast<uint8_t>((v >> shift) & 0xFFu));
  }
}

bool ReadU8(const uint8_t *buf, size_t len, size_t &off, uint8_t &val) noexcept
{
  if (off >= len) {
    return false;
  }
  val = buf[off++];
  return true;
}

bool ReadU32LE(const uint8_t *buf, size_t len, size_t &off, uint32_t &val) noexcept
{
  if (len - off < 4) {
    return false;
  }
  val = static_cast<uint32_t>(buf[off]) |
        (static_cast<uint32_t>(buf[off + 1]) << 8) |
        (static_cast<uint32_t>(buf[off + 2]) << 16) |
        (static_cast<uint32_t>(buf[off + 3]) << 24);
  off += 4;
  return true;
}

bool ReadU64LE(const uint8_t *buf, size_t len, size_t &off, uint64_t &val) noexcept
{
  if (len - off < 8) {
    return false;
  }
  val = 0;
  for (unsigned i = 0; i < 8; ++i) {
    val |= (static_cast<uint64_t>(buf[off + i]) << (i * 8));
  }
  off += 8;
  return true;
}

bool ReadBytes(const uint8_t *buf, size_t len, size_t &off, uint8_t *dst, size_t n) noexcept
{
  if (len - off < n) {
    return false;
  }
  if (n > 0) {
    std::memcpy(dst, buf + off, n);
  }
  off += n;
  return true;
}

void ComputeBlake2b256(const uint8_t *data, size_t len,
                       std::array<uint8_t, kDigestBytes> &out) noexcept
{
  const uint8_t empty = 0;
  const uint8_t *ptr = (data != nullptr && len > 0) ? data : &empty;
  crypto_generichash_blake2b(out.data(), out.size(), ptr, len, nullptr, 0);
}

void ComputeSha256(const uint8_t *data, size_t len,
                   std::array<uint8_t, kDigestBytes> &out) noexcept
{
  const uint8_t empty = 0;
  const uint8_t *ptr = (data != nullptr && len > 0) ? data : &empty;
  crypto_hash_sha256(out.data(), ptr, len);
}

bool ComputeBlake3(const uint8_t *data, size_t len,
                   std::array<uint8_t, kDigestBytes> &out) noexcept
{
#ifdef HAVE_BLAKE3
  blake3_hasher hasher;
  blake3_hasher_init(&hasher);
  if (data != nullptr && len > 0) {
    blake3_hasher_update(&hasher, data, len);
  }
  blake3_hasher_finalize(&hasher, out.data(), out.size());
  sodium_memzero(&hasher, sizeof(hasher));
  return true;
#else
  (void)data;
  (void)len;
  out.fill(0);
  return false;
#endif
}

bool WideToUtf8(const std::wstring &ws, std::string &utf8Out)
{
  utf8Out.clear();
  if (ws.empty()) {
    return true;
  }
  utf8Out.reserve(ws.size());
  std::array<utf8proc_uint8_t, 4> buf{};
  static_assert(sizeof(wchar_t) == 4, "Expected 32-bit UTF-32 wchar_t");
  for (const wchar_t wc : ws) {
    if (wc < 0 || wc > 0x10FFFF) {
      utf8Out.clear();
      return false;
    }
    const auto cp = static_cast<utf8proc_int32_t>(wc); // NOLINT(bugprone-signed-char-misuse)
    if (!utf8proc_codepoint_valid(cp)) {
      utf8Out.clear();
      return false;
    }
    const utf8proc_ssize_t n = utf8proc_encode_char(cp, buf.data());
    if (n <= 0 || n > 4) {
      utf8Out.clear();
      return false;
    }
    utf8Out.append(reinterpret_cast<const char *>(buf.data()), static_cast<size_t>(n));
  }
  return true;
}

bool Utf8ToWide(const char *data, size_t len, std::wstring &wsOut)
{
  wsOut.clear();
  if (len == 0) {
    return true;
  }
  if (data == nullptr) {
    return false;
  }
  const auto *bytes = reinterpret_cast<const utf8proc_uint8_t *>(data);
  wsOut.reserve(len);
  size_t pos = 0;
  while (pos < len) {
    utf8proc_int32_t cp = 0;
    const utf8proc_ssize_t step = utf8proc_iterate(
        bytes + pos, static_cast<utf8proc_ssize_t>(len - pos), &cp);
    if (step <= 0 || cp < 0 || !utf8proc_codepoint_valid(cp)) {
      wsOut.clear();
      return false;
    }
    wsOut.push_back(static_cast<wchar_t>(cp));
    pos += static_cast<size_t>(step);
  }
  return true;
}

bool NormalizeUtf8Nfc(const std::string &utf8In, std::string &utf8Out)
{
  utf8Out.clear();
  if (utf8In.empty()) {
    return true;
  }
  if (utf8In.find('\0') != std::string::npos) {
    return false;
  }
  utf8proc_uint8_t *normalized = utf8proc_NFC(
      reinterpret_cast<const utf8proc_uint8_t *>(utf8In.c_str()));
  if (normalized == nullptr) {
    return false;
  }
  utf8Out.assign(reinterpret_cast<const char *>(normalized));
  utf8proc_free(normalized);
  return true;
}

bool IsForbiddenTempDir(const std::string &normalizedDir) noexcept
{
  static constexpr const char *kBlockedPrefixes[] = {
      "/tmp",
      "/var/tmp",
      "/dev/shm",
  };
  for (const char *prefix : kBlockedPrefixes) {
    const size_t plen = std::strlen(prefix);
    if (normalizedDir.size() >= plen &&
        normalizedDir.compare(0, plen, prefix) == 0 &&
        (normalizedDir.size() == plen || normalizedDir[plen] == '/')) {
      return true;
    }
  }
  return false;
}

bool IsRemoteOrFuseFs(unsigned long fsType) noexcept
{
  switch (fsType) {
    case 0x6969UL:     // NFS_SUPER_MAGIC
    case 0x517BUL:     // SMB_SUPER_MAGIC
    case 0xFE534D42UL: // SMB2_SUPER_MAGIC
    case 0xFF534D42UL: // CIFS_SUPER_MAGIC
    case 0x65735546UL: // FUSE_SUPER_MAGIC
    case 0x5346414FUL: // AFS_SUPER_MAGIC
    case 0x73757245UL: // CODA_SUPER_MAGIC
    case 0x00c36400UL: // CEPH_SUPER_MAGIC
    case 0x01021997UL: // V9FS_MAGIC
      return true;
    default:
      return false;
  }
}

std::string CleanHomePath()
{
  const char *home = std::getenv("HOME");
  if (home == nullptr || home[0] != '/') {
    return {};
  }
  std::string h(home);
  while (h.size() > 1 && h.back() == '/') {
    h.pop_back();
  }
  return h;
}

bool IsInsidePath(const std::string &dir, const std::string &base) noexcept
{
  if (base.empty()) {
    return false;
  }
  if (dir == base) {
    return true;
  }
  if (base == "/") {
    return !dir.empty() && dir[0] == '/';
  }
  return dir.size() > base.size() &&
         dir.compare(0, base.size(), base) == 0 &&
         dir[base.size()] == '/';
}

// Opens the parent directory component-by-component with O_NOFOLLOW | O_DIRECTORY
// so symlinks anywhere in the directory chain are rejected without TOCTOU races.
bool OpenVerifiedParentDir(const std::filesystem::path &destPath,
                           ScopedFd &dirFdOut,
                           std::string &finalNameOut,
                           std::string &normalizedDirOut,
                           SaveCheckResult &checkOut)
{
  checkOut = SaveCheckResult{};
  checkOut.decision = SavePolicyDecision::Blocked;

  if (destPath.empty()) {
    checkOut.reason = L"Destination path is empty.";
    return false;
  }

  std::filesystem::path absPath = destPath;
  if (!absPath.is_absolute()) {
    std::error_code ec;
    absPath = std::filesystem::absolute(destPath, ec);
    if (ec || !absPath.is_absolute()) {
      checkOut.reason = L"Destination path must be an absolute path.";
      return false;
    }
  }

  const std::string rawFull = absPath.string();
  if (rawFull.find('\0') != std::string::npos) {
    checkOut.reason = L"Destination path contains NUL bytes.";
    return false;
  }

  const std::string rawFilename = absPath.filename().string();
  if (rawFilename.empty() || rawFilename == "." || rawFilename == ".." ||
      rawFilename.find('/') != std::string::npos ||
      rawFilename.find('\\') != std::string::npos) {
    checkOut.reason = L"Invalid destination filename.";
    return false;
  }
  for (const unsigned char ch : rawFilename) {
    if (ch < 0x20u || ch == 0x7fu) {
      checkOut.reason = L"Destination filename contains control characters.";
      return false;
    }
  }

  const std::filesystem::path parentPath = absPath.parent_path();
  if (parentPath.empty()) {
    checkOut.reason = L"Destination parent directory is missing.";
    return false;
  }

  ScopedFd curFd(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!curFd.valid()) {
    checkOut.reason = L"Unable to open root directory for path verification.";
    return false;
  }

  std::string normDir = "/";
  for (const auto &part : parentPath) {
    const std::string comp = part.string();
    if (comp.empty() || comp == "/" || comp == ".") {
      continue;
    }
    if (comp == "..") {
      checkOut.reason = L"Parent traversal ('..') is not allowed in destination path.";
      return false;
    }
    const int nextFd = ::openat(curFd.get(), comp.c_str(),
                                O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (nextFd < 0) {
      const int err = errno;
      if (err == ELOOP || err == ENOTDIR) {
        checkOut.reason = L"Destination directory path contains a symbolic link or non-directory component.";
      } else if (err == ENOENT) {
        checkOut.reason = L"Destination directory does not exist.";
      } else if (err == EACCES || err == EPERM) {
        checkOut.reason = L"Permission denied accessing destination directory.";
      } else {
        checkOut.reason = L"Cannot safely open destination directory.";
      }
      return false;
    }
    curFd.reset(nextFd);
    if (normDir.size() > 1) {
      normDir.push_back('/');
    }
    normDir += comp;
  }

  struct stat dirSt {};
  if (::fstat(curFd.get(), &dirSt) != 0 || !S_ISDIR(dirSt.st_mode)) {
    checkOut.reason = L"Destination parent is not a valid directory.";
    return false;
  }

  if (IsForbiddenTempDir(normDir)) {
    checkOut.reason = L"Saving attachments into /tmp, /var/tmp, or /dev/shm is blocked for security.";
    return false;
  }

  if ((dirSt.st_mode & S_IWOTH) != 0) {
    checkOut.reason = L"Destination directory is world-writable and blocked for security.";
    return false;
  }

  if (dirSt.st_uid != ::geteuid()) {
    checkOut.reason = L"Destination directory is not owned by the current user.";
    return false;
  }

  // Inspect existing target entry without following symlinks
  struct stat targetSt {};
  if (::fstatat(curFd.get(), rawFilename.c_str(), &targetSt, AT_SYMLINK_NOFOLLOW) == 0) {
    if (S_ISLNK(targetSt.st_mode)) {
      checkOut.reason = L"Destination file is a symbolic link and cannot be overwritten.";
      return false;
    }
    if (!S_ISREG(targetSt.st_mode)) {
      checkOut.reason = L"Destination path is a directory or special file (FIFO/socket/device).";
      return false;
    }
    if (targetSt.st_uid != ::geteuid()) {
      checkOut.reason = L"Existing destination file is not owned by the current user.";
      return false;
    }
    checkOut.targetExists = true;
  } else if (errno != ENOENT) {
    checkOut.reason = L"Cannot inspect destination file safely.";
    return false;
  }

  struct statfs fsSt {};
  if (::fstatfs(curFd.get(), &fsSt) == 0 &&
      IsRemoteOrFuseFs(static_cast<unsigned long>(fsSt.f_type))) {
    checkOut.isRemoteOrFuse = true;
  }

  const std::string homeDir = CleanHomePath();
  if (!homeDir.empty() && !IsInsidePath(normDir, homeDir)) {
    checkOut.isOutsideHome = true;
  }

  if (checkOut.isRemoteOrFuse || checkOut.isOutsideHome) {
    checkOut.decision = SavePolicyDecision::NeedsConfirmation;
    if (checkOut.isRemoteOrFuse && checkOut.isOutsideHome) {
      checkOut.reason = L"Destination is outside your home directory and on a network or FUSE filesystem.";
    } else if (checkOut.isRemoteOrFuse) {
      checkOut.reason = L"Destination is on a network or FUSE filesystem.";
    } else {
      checkOut.reason = L"Destination is outside your home directory.";
    }
  } else {
    checkOut.decision = SavePolicyDecision::Allowed;
  }

  dirFdOut = std::move(curFd);
  finalNameOut = rawFilename;
  normalizedDirOut = normDir;
  return true;
}

bool WriteAllAndHash(int fd, const uint8_t *data, size_t len,
                     std::array<uint8_t, kDigestBytes> &writtenDigestOut) noexcept
{
  crypto_generichash_blake2b_state st;
  if (crypto_generichash_blake2b_init(&st, nullptr, 0, writtenDigestOut.size()) != 0) {
    return false;
  }

  size_t total = 0;
  while (total < len) {
    const ssize_t n = ::write(fd, data + total, len - total);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      sodium_memzero(&st, sizeof(st));
      return false;
    }
    if (n == 0) {
      sodium_memzero(&st, sizeof(st));
      return false;
    }
    crypto_generichash_blake2b_update(&st, data + total, static_cast<size_t>(n));
    total += static_cast<size_t>(n);
  }

  const int finRc = crypto_generichash_blake2b_final(&st, writtenDigestOut.data(),
                                                     writtenDigestOut.size());
  sodium_memzero(&st, sizeof(st));
  return finRc == 0;
}

std::wstring AsciiToWide(const std::string &s)
{
  return std::wstring(s.begin(), s.end());
}

} // namespace

std::string BytesToHex(const uint8_t *data, size_t len)
{
  if (data == nullptr || len == 0) {
    return {};
  }
  std::string hex(len * 2 + 1, '\0');
  sodium_bin2hex(&hex[0], hex.size(), data, len);
  hex.resize(len * 2);
  return hex;
}

bool HexToDigest32(const std::string &hex, std::array<uint8_t, kDigestBytes> &out)
{
  out.fill(0);
  if (hex.size() != kDigestBytes * 2) {
    return false;
  }
  size_t binLen = 0;
  if (sodium_hex2bin(out.data(), out.size(), hex.c_str(), hex.size(),
                     nullptr, &binLen, nullptr) != 0 ||
      binLen != kDigestBytes) {
    out.fill(0);
    return false;
  }
  return true;
}

std::string EncodeBase64(const uint8_t *data, size_t len)
{
  if (data == nullptr || len == 0) {
    return {};
  }
  const size_t maxLen = sodium_base64_encoded_len(len, sodium_base64_VARIANT_ORIGINAL);
  std::string out(maxLen, '\0');
  sodium_bin2base64(&out[0], out.size(), data, len, sodium_base64_VARIANT_ORIGINAL);
  out.resize(std::strlen(out.c_str()));
  return out;
}

bool DecodeBase64(const std::string &b64, std::vector<uint8_t> &out)
{
  if (!out.empty()) {
    sodium_memzero(out.data(), out.size());
    out.clear();
  }
  if (b64.empty()) {
    return true;
  }
  const size_t maxBin = (b64.size() / 4 + 1) * 3;
  std::vector<uint8_t> tmp(maxBin, 0);
  size_t binLen = 0;
  if (sodium_base642bin(tmp.data(), tmp.size(), b64.c_str(), b64.size(),
                        " \t\r\n", &binLen, nullptr,
                        sodium_base64_VARIANT_ORIGINAL) != 0) {
    sodium_memzero(tmp.data(), tmp.size());
    return false;
  }
  tmp.resize(binLen);
  out.swap(tmp);
  return true;
}

std::string AttachmentMetadata::Sha256Hex() const
{
  return hasSha256 ? BytesToHex(sha256.data(), sha256.size()) : std::string{};
}

std::string AttachmentMetadata::Blake2bHex() const
{
  return hasBlake2b ? BytesToHex(blake2b.data(), blake2b.size()) : std::string{};
}

std::string AttachmentMetadata::Blake3Hex() const
{
  return hasBlake3 ? BytesToHex(blake3.data(), blake3.size()) : std::string{};
}

std::string AttachmentMetadata::IntegrityHex() const
{
  return BytesToHex(integrityBlake2b.data(), integrityBlake2b.size());
}

StringX AttachmentMetadata::FormatSearchText() const
{
  StringX out(filename.c_str());
  if (hasSha256) {
    out += L" ";
    out += AsciiToWide(Sha256Hex()).c_str();
  }
  if (hasBlake2b) {
    out += L" ";
    out += AsciiToWide(Blake2bHex()).c_str();
  }
  if (hasBlake3) {
    out += L" ";
    out += AsciiToWide(Blake3Hex()).c_str();
  }
  return out;
}

StringX AttachmentMetadata::FormatPlaintextSummary() const
{
  std::wostringstream oss;
  oss << filename << L" (" << size << L" bytes";
  if (isUtf8Text) {
    oss << L", " << lineCount << L" lines, " << wordCount << L" words";
  }
  if (hasSha256) {
    oss << L", sha256:" << AsciiToWide(Sha256Hex());
  }
  if (hasBlake2b) {
    oss << L", blake2b:" << AsciiToWide(Blake2bHex());
  }
  if (hasBlake3) {
    oss << L", blake3:" << AsciiToWide(Blake3Hex());
  }
  oss << L")";
  return StringX(oss.str().c_str());
}

AttachmentItem::~AttachmentItem()
{
  Clear();
}

AttachmentItem::AttachmentItem(AttachmentItem &&other) noexcept
    : meta(std::move(other.meta)), data(std::move(other.data))
{
}

AttachmentItem &AttachmentItem::operator=(AttachmentItem &&other) noexcept
{
  if (this != &other) {
    Clear();
    meta = std::move(other.meta);
    data = std::move(other.data);
  }
  return *this;
}

void AttachmentItem::Clear() noexcept
{
  if (!data.empty()) {
    sodium_memzero(data.data(), data.size());
    data.clear();
  }
  meta.sourcePath.clear();
  meta.integrityBlake2b.fill(0);
  meta.sha256.fill(0);
  meta.blake2b.fill(0);
  meta.blake3.fill(0);
}

bool AttachmentItem::VerifyIntegrity() const noexcept
{
  if (data.size() != meta.size) {
    return false;
  }
  std::array<uint8_t, kDigestBytes> actual{};
  ComputeBlake2b256(data.data(), data.size(), actual);
  const bool ok =
      (sodium_memcmp(actual.data(), meta.integrityBlake2b.data(), kDigestBytes) == 0);
  sodium_memzero(actual.data(), actual.size());
  return ok;
}

bool IsBlake3Available() noexcept
{
#ifdef HAVE_BLAKE3
  return true;
#else
  return false;
#endif
}

bool NormalizeAndSanitizeFilename(const std::wstring &input, std::wstring &outName)
{
  outName.clear();
  if (input.empty()) {
    return false;
  }

  // Extract basename after any forward or backward slash
  size_t sepPos = input.find_last_of(L"/\\");
  std::wstring base = (sepPos == std::wstring::npos) ? input : input.substr(sepPos + 1);

  std::string utf8;
  if (!WideToUtf8(base, utf8) || utf8.empty()) {
    return false;
  }

  std::string nfc;
  if (!NormalizeUtf8Nfc(utf8, nfc) || nfc.empty()) {
    return false;
  }

  // Strip NUL, path separators (in case NFC produced any), and ASCII control characters
  std::string cleaned;
  cleaned.reserve(nfc.size());
  for (const unsigned char ch : nfc) {
    if (ch < 0x20u || ch == 0x7fu || ch == '/' || ch == '\\') {
      continue;
    }
    cleaned.push_back(static_cast<char>(ch));
  }

  // Trim leading/trailing spaces
  size_t first = 0;
  while (first < cleaned.size() && cleaned[first] == ' ') {
    ++first;
  }
  size_t last = cleaned.size();
  while (last > first && cleaned[last - 1] == ' ') {
    --last;
  }
  cleaned = cleaned.substr(first, last - first);

  if (cleaned.empty() || cleaned == "." || cleaned == "..") {
    return false;
  }

  return Utf8ToWide(cleaned.data(), cleaned.size(), outName) && !outName.empty();
}

bool NormalizeSourcePath(const std::wstring &input, std::wstring &outPath)
{
  outPath.clear();
  if (input.empty()) {
    return false;
  }

  std::string utf8;
  if (!WideToUtf8(input, utf8) || utf8.empty()) {
    return false;
  }

  std::string nfc;
  if (!NormalizeUtf8Nfc(utf8, nfc) || nfc.empty()) {
    return false;
  }

  // Must be an absolute POSIX path without NUL or ASCII control characters
  if (nfc[0] != '/' || nfc.size() > 65535) {
    return false;
  }
  for (const unsigned char ch : nfc) {
    if (ch < 0x20u || ch == 0x7fu) {
      return false;
    }
  }

  return Utf8ToWide(nfc.data(), nfc.size(), outPath) && !outPath.empty();
}

AttachmentDiff CompareAttachments(const AttachmentItem &oldItem,
                                  const AttachmentItem &newItem) noexcept
{
  AttachmentDiff diff;
  diff.oldSize = oldItem.meta.size;
  diff.newSize = newItem.meta.size;
  diff.sizeDelta = static_cast<int64_t>(newItem.meta.size) -
                   static_cast<int64_t>(oldItem.meta.size);
  diff.oldIsText = oldItem.meta.isUtf8Text;
  diff.newIsText = newItem.meta.isUtf8Text;
  diff.oldLines = oldItem.meta.isUtf8Text ? oldItem.meta.lineCount : 0;
  diff.newLines = newItem.meta.isUtf8Text ? newItem.meta.lineCount : 0;
  diff.lineDelta = static_cast<int64_t>(diff.newLines) -
                   static_cast<int64_t>(diff.oldLines);
  diff.oldWords = oldItem.meta.isUtf8Text ? oldItem.meta.wordCount : 0;
  diff.newWords = newItem.meta.isUtf8Text ? newItem.meta.wordCount : 0;
  diff.wordDelta = static_cast<int64_t>(diff.newWords) -
                   static_cast<int64_t>(diff.oldWords);
  diff.identical =
      (oldItem.meta.size == newItem.meta.size) &&
      (sodium_memcmp(oldItem.meta.integrityBlake2b.data(),
                     newItem.meta.integrityBlake2b.data(),
                     kDigestBytes) == 0);
  return diff;
}

bool AnalyzeUtf8Text(const uint8_t *data, size_t len,
                     uint64_t &lineCount, uint64_t &wordCount) noexcept
{
  lineCount = 0;
  wordCount = 0;
  if (len == 0) {
    return true;
  }
  if (data == nullptr) {
    return false;
  }

  size_t pos = 0;
  bool inWord = false;
  uint64_t newlines = 0;
  uint64_t words = 0;

  while (pos < len) {
    utf8proc_int32_t cp = 0;
    const utf8proc_ssize_t step = utf8proc_iterate(
        data + pos, static_cast<utf8proc_ssize_t>(len - pos), &cp);
    if (step <= 0 || cp < 0) {
      return false;
    }
    // Reject NUL and non-whitespace ASCII control chars (binary content)
    if (cp == 0 || (cp < 0x20 && cp != '\t' && cp != '\n' && cp != '\r' &&
                    cp != '\f' && cp != '\v') ||
        cp == 0x7f) {
      return false;
    }
    if (cp == '\n') {
      ++newlines;
    }
    const bool isSpace = (cp == ' ' || cp == '\t' || cp == '\n' ||
                          cp == '\r' || cp == '\f' || cp == '\v' ||
                          utf8proc_category(cp) == UTF8PROC_CATEGORY_ZS);
    if (isSpace) {
      inWord = false;
    } else if (!inWord) {
      inWord = true;
      ++words;
    }
    pos += static_cast<size_t>(step);
  }

  lineCount = newlines + ((data[len - 1] == '\n') ? 0ULL : 1ULL);
  wordCount = words;
  return true;
}

bool BuildAttachment(const std::wstring &rawFilename,
                     const uint8_t *data, size_t len,
                     const HashOptions &hashOpts,
                     AttachmentItem &outItem,
                     std::wstring &errorOut)
{
  errorOut.clear();
  outItem.Clear();

  if (len > kMaxHardAttachmentBytes) {
    errorOut = L"Attachment exceeds the maximum supported size (100 MiB).";
    return false;
  }

  std::wstring cleanName;
  if (!NormalizeAndSanitizeFilename(rawFilename, cleanName)) {
    errorOut = L"Attachment filename is invalid or empty after NFC normalization.";
    return false;
  }

  outItem.meta.filename = std::move(cleanName);
  outItem.meta.size = static_cast<uint64_t>(len);
  if (len > 0 && data != nullptr) {
    outItem.data.assign(data, data + len);
  }

  uint64_t lines = 0;
  uint64_t words = 0;
  outItem.meta.isUtf8Text = AnalyzeUtf8Text(outItem.data.data(), outItem.data.size(), lines, words);
  outItem.meta.lineCount = outItem.meta.isUtf8Text ? lines : 0;
  outItem.meta.wordCount = outItem.meta.isUtf8Text ? words : 0;

  ComputeBlake2b256(outItem.data.data(), outItem.data.size(), outItem.meta.integrityBlake2b);

  outItem.meta.hasSha256 = hashOpts.recordSha256;
  if (hashOpts.recordSha256) {
    ComputeSha256(outItem.data.data(), outItem.data.size(), outItem.meta.sha256);
  }

  outItem.meta.hasBlake2b = hashOpts.recordBlake2b;
  if (hashOpts.recordBlake2b) {
    outItem.meta.blake2b = outItem.meta.integrityBlake2b;
  }

  if (hashOpts.recordBlake3 && IsBlake3Available()) {
    outItem.meta.hasBlake3 = ComputeBlake3(outItem.data.data(), outItem.data.size(),
                                           outItem.meta.blake3);
  } else {
    outItem.meta.hasBlake3 = false;
  }

  return true;
}

bool LoadAttachmentFromFile(const std::filesystem::path &path,
                            uint64_t maxBytes,
                            const HashOptions &hashOpts,
                            AttachmentItem &outItem,
                            std::wstring &errorOut)
{
  errorOut.clear();
  outItem.Clear();

  const uint64_t effectiveLimit = std::min(maxBytes, kMaxHardAttachmentBytes);
  const std::string pathStr = path.string();
  if (pathStr.empty()) {
    errorOut = L"File path is empty.";
    return false;
  }

  ScopedFd fd(::open(pathStr.c_str(), O_RDONLY | O_CLOEXEC));
  if (!fd.valid()) {
    errorOut = L"Unable to open file for reading.";
    return false;
  }

  struct stat st {};
  if (::fstat(fd.get(), &st) != 0) {
    errorOut = L"Unable to inspect file metadata.";
    return false;
  }
  if (!S_ISREG(st.st_mode)) {
    errorOut = L"Only regular files can be attached.";
    return false;
  }
  if (st.st_size < 0 || static_cast<uint64_t>(st.st_size) > effectiveLimit) {
    std::wostringstream oss;
    oss << L"File exceeds the configured maximum attachment size ("
        << (effectiveLimit / (1024ULL * 1024ULL)) << L" MiB).";
    errorOut = oss.str();
    return false;
  }

  std::vector<uint8_t> buf;
  buf.reserve(static_cast<size_t>(st.st_size));
  std::array<uint8_t, 16384> chunk{};
  while (true) {
    const ssize_t n = ::read(fd.get(), chunk.data(), chunk.size());
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      sodium_memzero(chunk.data(), chunk.size());
      if (!buf.empty()) {
        sodium_memzero(buf.data(), buf.size());
      }
      errorOut = L"Error reading file contents.";
      return false;
    }
    if (n == 0) {
      break;
    }
    if (buf.size() + static_cast<size_t>(n) > effectiveLimit) {
      sodium_memzero(chunk.data(), chunk.size());
      if (!buf.empty()) {
        sodium_memzero(buf.data(), buf.size());
      }
      errorOut = L"File grew beyond the configured maximum attachment size while reading.";
      return false;
    }
    buf.insert(buf.end(), chunk.data(), chunk.data() + n);
  }
  sodium_memzero(chunk.data(), chunk.size());

  const std::string rawNameUtf8 = path.filename().string();
  std::wstring rawNameWide;
  if (!Utf8ToWide(rawNameUtf8.data(), rawNameUtf8.size(), rawNameWide)) {
    rawNameWide = path.filename().wstring();
  }
  const bool ok = BuildAttachment(rawNameWide, buf.data(), buf.size(),
                                  hashOpts, outItem, errorOut);
  if (!buf.empty()) {
    sodium_memzero(buf.data(), buf.size());
  }
  if (ok) {
    std::error_code ec;
    std::filesystem::path absPath = std::filesystem::absolute(path, ec);
    if (!ec && !absPath.empty()) {
      absPath = absPath.lexically_normal();
      const std::string absUtf8 = absPath.string();
      std::wstring absWide;
      std::wstring normSource;
      if (Utf8ToWide(absUtf8.data(), absUtf8.size(), absWide) &&
          NormalizeSourcePath(absWide, normSource)) {
        outItem.meta.sourcePath = std::move(normSource);
      }
    }
  }
  return ok;
}

bool SerializeAttachments(const AttachmentList &items, std::vector<uint8_t> &blobOut)
{
  if (!blobOut.empty()) {
    sodium_memzero(blobOut.data(), blobOut.size());
    blobOut.clear();
  }
  if (items.empty()) {
    return true;
  }
  if (items.size() > kMaxAttachmentsPerEntry) {
    return false;
  }

  blobOut.push_back(kBlobFormatVersion);
  AppendU32LE(blobOut, static_cast<uint32_t>(items.size()));

  for (const AttachmentItem &item : items) {
    if (item.data.size() > kMaxHardAttachmentBytes) {
      sodium_memzero(blobOut.data(), blobOut.size());
      blobOut.clear();
      return false;
    }

    std::wstring cleanName;
    if (!NormalizeAndSanitizeFilename(item.meta.filename, cleanName)) {
      sodium_memzero(blobOut.data(), blobOut.size());
      blobOut.clear();
      return false;
    }
    std::string utf8Name;
    if (!WideToUtf8(cleanName, utf8Name) || utf8Name.size() > 65535) {
      sodium_memzero(blobOut.data(), blobOut.size());
      blobOut.clear();
      return false;
    }

    std::string utf8SourcePath;
    if (!item.meta.sourcePath.empty()) {
      std::wstring cleanSourcePath;
      if (NormalizeSourcePath(item.meta.sourcePath, cleanSourcePath)) {
        if (!WideToUtf8(cleanSourcePath, utf8SourcePath) ||
            utf8SourcePath.size() > 65535) {
          utf8SourcePath.clear();
        }
      }
    }

    AppendU32LE(blobOut, static_cast<uint32_t>(utf8Name.size()));
    blobOut.insert(blobOut.end(), utf8Name.begin(), utf8Name.end());

    uint8_t flags = 0;
    if (item.meta.isUtf8Text) flags = static_cast<uint8_t>(flags | kFlagIsUtf8Text);
    if (item.meta.hasSha256)  flags = static_cast<uint8_t>(flags | kFlagHasSha256);
    if (item.meta.hasBlake2b) flags = static_cast<uint8_t>(flags | kFlagHasBlake2b);
    if (item.meta.hasBlake3)  flags = static_cast<uint8_t>(flags | kFlagHasBlake3);
    if (!utf8SourcePath.empty()) {
      flags = static_cast<uint8_t>(flags | kFlagHasSourcePath);
    }
    blobOut.push_back(flags);

    AppendU64LE(blobOut, item.meta.lineCount);
    AppendU64LE(blobOut, item.meta.wordCount);

    blobOut.insert(blobOut.end(), item.meta.integrityBlake2b.begin(),
                   item.meta.integrityBlake2b.end());
    if (item.meta.hasSha256) {
      blobOut.insert(blobOut.end(), item.meta.sha256.begin(), item.meta.sha256.end());
    }
    if (item.meta.hasBlake2b) {
      blobOut.insert(blobOut.end(), item.meta.blake2b.begin(), item.meta.blake2b.end());
    }
    if (item.meta.hasBlake3) {
      blobOut.insert(blobOut.end(), item.meta.blake3.begin(), item.meta.blake3.end());
    }
    if (!utf8SourcePath.empty()) {
      AppendU32LE(blobOut, static_cast<uint32_t>(utf8SourcePath.size()));
      blobOut.insert(blobOut.end(), utf8SourcePath.begin(), utf8SourcePath.end());
    }

    AppendU32LE(blobOut, static_cast<uint32_t>(item.data.size()));
    blobOut.insert(blobOut.end(), item.data.begin(), item.data.end());
  }

  return true;
}

namespace {

bool DeserializeImpl(const uint8_t *blob, size_t blobLen,
                     AttachmentList *itemsOut,
                     std::vector<AttachmentMetadata> *metaOut)
{
  if (itemsOut != nullptr) {
    itemsOut->clear();
  }
  if (metaOut != nullptr) {
    metaOut->clear();
  }
  if (blob == nullptr || blobLen == 0) {
    return true;
  }

  size_t off = 0;
  uint8_t version = 0;
  uint32_t count = 0;
  if (!ReadU8(blob, blobLen, off, version) ||
      (version != kBlobFormatVersionV1 && version != kBlobFormatVersion) ||
      !ReadU32LE(blob, blobLen, off, count) || count > kMaxAttachmentsPerEntry) {
    return false;
  }

  if (itemsOut != nullptr) {
    itemsOut->reserve(count);
  }
  if (metaOut != nullptr) {
    metaOut->reserve(count);
  }

  for (uint32_t i = 0; i < count; ++i) {
    uint32_t nameLen = 0;
    if (!ReadU32LE(blob, blobLen, off, nameLen) || nameLen == 0 ||
        nameLen > 65535 || blobLen - off < nameLen) {
      return false;
    }
    std::wstring rawName;
    if (!Utf8ToWide(reinterpret_cast<const char *>(blob + off), nameLen, rawName)) {
      return false;
    }
    off += nameLen;

    AttachmentMetadata meta;
    if (!NormalizeAndSanitizeFilename(rawName, meta.filename)) {
      return false;
    }

    uint8_t flags = 0;
    if (!ReadU8(blob, blobLen, off, flags)) {
      return false;
    }
    meta.isUtf8Text = (flags & kFlagIsUtf8Text) != 0;
    meta.hasSha256  = (flags & kFlagHasSha256) != 0;
    meta.hasBlake2b = (flags & kFlagHasBlake2b) != 0;
    meta.hasBlake3  = (flags & kFlagHasBlake3) != 0;
    const bool hasSourcePath = (flags & kFlagHasSourcePath) != 0;
    if (hasSourcePath && version < kBlobFormatVersion) {
      return false;
    }

    if (!ReadU64LE(blob, blobLen, off, meta.lineCount) ||
        !ReadU64LE(blob, blobLen, off, meta.wordCount) ||
        !ReadBytes(blob, blobLen, off, meta.integrityBlake2b.data(), kDigestBytes)) {
      return false;
    }
    if (meta.hasSha256 && !ReadBytes(blob, blobLen, off, meta.sha256.data(), kDigestBytes)) {
      return false;
    }
    if (meta.hasBlake2b && !ReadBytes(blob, blobLen, off, meta.blake2b.data(), kDigestBytes)) {
      return false;
    }
    if (meta.hasBlake3 && !ReadBytes(blob, blobLen, off, meta.blake3.data(), kDigestBytes)) {
      return false;
    }
    if (hasSourcePath) {
      uint32_t srcLen = 0;
      if (!ReadU32LE(blob, blobLen, off, srcLen) || srcLen == 0 ||
          srcLen > 65535 || blobLen - off < srcLen) {
        return false;
      }
      std::wstring rawSourcePath;
      if (!Utf8ToWide(reinterpret_cast<const char *>(blob + off), srcLen, rawSourcePath)) {
        return false;
      }
      off += srcLen;
      if (!NormalizeSourcePath(rawSourcePath, meta.sourcePath)) {
        return false;
      }
    }

    uint32_t dataLen = 0;
    if (!ReadU32LE(blob, blobLen, off, dataLen) ||
        dataLen > kMaxHardAttachmentBytes ||
        blobLen - off < dataLen) {
      return false;
    }
    meta.size = dataLen;

    if (itemsOut != nullptr) {
      AttachmentItem item;
      item.meta = std::move(meta);
      if (dataLen > 0) {
        item.data.assign(blob + off, blob + off + dataLen);
      }
      if (!item.VerifyIntegrity()) {
        item.Clear();
        itemsOut->clear();
        return false;
      }
      itemsOut->push_back(std::move(item));
    } else if (metaOut != nullptr) {
      metaOut->push_back(std::move(meta));
    }
    off += dataLen;
  }

  return off == blobLen;
}

} // namespace

bool DeserializeAttachments(const uint8_t *blob, size_t blobLen, AttachmentList &itemsOut)
{
  return DeserializeImpl(blob, blobLen, &itemsOut, nullptr);
}

bool DeserializeAttachmentsMetadata(const uint8_t *blob, size_t blobLen,
                                    std::vector<AttachmentMetadata> &metaOut)
{
  return DeserializeImpl(blob, blobLen, nullptr, &metaOut);
}

SaveCheckResult InspectSaveDestination(const std::filesystem::path &destPath)
{
  ScopedFd dirFd;
  std::string finalName;
  std::string normDir;
  SaveCheckResult result;
  (void)OpenVerifiedParentDir(destPath, dirFd, finalName, normDir, result);
  return result;
}

bool SaveAttachmentVerified(const AttachmentItem &item,
                            const std::filesystem::path &destPath,
                            bool allowOutsideOrRemote,
                            bool allowOverwrite,
                            std::wstring &errorOut)
{
  errorOut.clear();

  if (!item.VerifyIntegrity()) {
    errorOut = L"Attachment integrity check failed before writing; aborting save.";
    return false;
  }

  ScopedFd dirFd;
  std::string finalName;
  std::string normDir;
  SaveCheckResult check;
  if (!OpenVerifiedParentDir(destPath, dirFd, finalName, normDir, check)) {
    errorOut = check.reason;
    return false;
  }

  if (check.decision == SavePolicyDecision::Blocked) {
    errorOut = check.reason;
    return false;
  }
  if (check.decision == SavePolicyDecision::NeedsConfirmation && !allowOutsideOrRemote) {
    errorOut = check.reason;
    return false;
  }
  if (check.targetExists && !allowOverwrite) {
    errorOut = L"Destination file already exists and overwrite was not confirmed.";
    return false;
  }

  // Create private 0600 temporary file inside the verified directory fd
  std::string tmpName;
  ScopedFd tmpFd;
  for (int attempt = 0; attempt < 16; ++attempt) {
    std::array<uint8_t, 8> rnd{};
    randombytes_buf(rnd.data(), rnd.size());
    tmpName = ".lumimaja_att_" + BytesToHex(rnd.data(), rnd.size()) + ".tmp";
    const int fd = ::openat(dirFd.get(), tmpName.c_str(),
                            O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                            S_IRUSR | S_IWUSR);
    if (fd >= 0) {
      tmpFd.reset(fd);
      break;
    }
    if (errno != EEXIST) {
      errorOut = L"Failed to create temporary file in verified destination directory.";
      return false;
    }
  }
  if (!tmpFd.valid()) {
    errorOut = L"Failed to allocate unique temporary filename in destination directory.";
    return false;
  }

  const auto cleanupTmp = [&]() {
    tmpFd.reset();
    ::unlinkat(dirFd.get(), tmpName.c_str(), 0);
  };

  if (::fchmod(tmpFd.get(), S_IRUSR | S_IWUSR) != 0) {
    cleanupTmp();
    errorOut = L"Failed to enforce 0600 permissions on temporary file.";
    return false;
  }

  struct stat tmpSt {};
  if (::fstat(tmpFd.get(), &tmpSt) != 0 || !S_ISREG(tmpSt.st_mode) ||
      tmpSt.st_uid != ::geteuid() || (tmpSt.st_mode & 0777) != (S_IRUSR | S_IWUSR)) {
    cleanupTmp();
    errorOut = L"Temporary file failed ownership or 0600 mode verification.";
    return false;
  }

  std::array<uint8_t, kDigestBytes> writtenDigest{};
  if (!WriteAllAndHash(tmpFd.get(), item.data.data(), item.data.size(), writtenDigest)) {
    sodium_memzero(writtenDigest.data(), writtenDigest.size());
    cleanupTmp();
    errorOut = L"Failed while writing attachment data to disk.";
    return false;
  }

  const bool digestMatch =
      (sodium_memcmp(writtenDigest.data(), item.meta.integrityBlake2b.data(), kDigestBytes) == 0);
  sodium_memzero(writtenDigest.data(), writtenDigest.size());
  if (!digestMatch) {
    cleanupTmp();
    errorOut = L"Written bytes failed integrity hash verification.";
    return false;
  }

  if (::fsync(tmpFd.get()) != 0) {
    cleanupTmp();
    errorOut = L"fsync failed on temporary attachment file.";
    return false;
  }
  tmpFd.reset();

  // Atomically rename temp file to final destination after fsync
  int renameRc = -1;
#if defined(__linux__) && defined(RENAME_NOREPLACE)
  if (!allowOverwrite) {
    renameRc = ::renameat2(dirFd.get(), tmpName.c_str(),
                           dirFd.get(), finalName.c_str(),
                           RENAME_NOREPLACE);
    if (renameRc != 0 && errno == ENOSYS) {
      struct stat existSt {};
      if (::fstatat(dirFd.get(), finalName.c_str(), &existSt, AT_SYMLINK_NOFOLLOW) == 0) {
        errno = EEXIST;
      } else {
        renameRc = ::renameat(dirFd.get(), tmpName.c_str(),
                              dirFd.get(), finalName.c_str());
      }
    }
  } else {
    renameRc = ::renameat(dirFd.get(), tmpName.c_str(),
                          dirFd.get(), finalName.c_str());
  }
#else
  renameRc = ::renameat(dirFd.get(), tmpName.c_str(),
                        dirFd.get(), finalName.c_str());
#endif

  if (renameRc != 0) {
    const int err = errno;
    ::unlinkat(dirFd.get(), tmpName.c_str(), 0);
    if (err == EEXIST) {
      errorOut = L"Destination file appeared concurrently; refusing to overwrite.";
    } else {
      errorOut = L"Failed to atomically rename temporary file to destination.";
    }
    return false;
  }

  (void)::fsync(dirFd.get());
  return true;
}

} // namespace PWSAttachment
