/*
 * Argon2, PWSfileV3, and ConvertStringNFC regression & interoperability tests.
 */

#include <sodium.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Command.h"
#include "ItemData.h"
#include "PWScore.h"
#include "PWSfileV3.h"
#include "Util.h"
#include "argon2/argon2.h"

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void Check(bool cond, const char *expr, const char *file, int line)
{
  if (!cond) {
    std::cerr << "FAIL [" << file << ":" << line << "]: " << expr << "\n";
    ++g_failures;
  }
}

#define EXPECT(cond) Check((cond), #cond, __FILE__, __LINE__)

class TempDir {
public:
  TempDir()
  {
    std::array<uint8_t, 8> rnd{};
    randombytes_buf(rnd.data(), rnd.size());
    char hex[17] = {};
    for (size_t i = 0; i < rnd.size(); ++i) {
      std::snprintf(hex + i * 2, 3, "%02x", rnd[i]);
    }
    m_path = fs::temp_directory_path() / (std::string("lumimaja_argon2_test_") + hex);
    fs::create_directories(m_path);
  }

  ~TempDir()
  {
    std::error_code ec;
    fs::remove_all(m_path, ec);
  }

  TempDir(const TempDir &) = delete;
  TempDir &operator=(const TempDir &) = delete;

  const fs::path &path() const noexcept { return m_path; }

private:
  fs::path m_path;
};

struct RunnerGuard {
  explicit RunnerGuard(PWSfileV3::Argon2Runner runner)
  {
    PWSfileV3::SetArgon2Runner(std::move(runner));
  }
  ~RunnerGuard()
  {
    PWSfileV3::SetArgon2Runner(nullptr);
  }
  RunnerGuard(const RunnerGuard &) = delete;
  RunnerGuard &operator=(const RunnerGuard &) = delete;
};

struct LocaleGuard {
  std::string saved;
  explicit LocaleGuard(const char *loc)
  {
    const char *cur = std::setlocale(LC_ALL, nullptr);
    if (cur != nullptr) {
      saved = cur;
    }
    std::setlocale(LC_ALL, loc);
  }
  ~LocaleGuard()
  {
    if (!saved.empty()) {
      std::setlocale(LC_ALL, saved.c_str());
    }
  }
  LocaleGuard(const LocaleGuard &) = delete;
  LocaleGuard &operator=(const LocaleGuard &) = delete;
};

StringX PathToStringX(const fs::path &p)
{
  const std::wstring w = p.wstring();
  return StringX(w.c_str(), w.size());
}

std::vector<uint8_t> ReadAllBytes(const fs::path &p)
{
  std::ifstream in(p, std::ios::binary);
  if (!in) {
    throw std::runtime_error("failed to open file for reading: " + p.string());
  }
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),
                              std::istreambuf_iterator<char>());
}

void WriteAllBytes(const fs::path &p, const std::vector<uint8_t> &bytes)
{
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  if (!out) {
    throw std::runtime_error("failed to open file for writing: " + p.string());
  }
  if (!bytes.empty()) {
    out.write(reinterpret_cast<const char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  }
}

bool HasTmpFiles(const fs::path &dir)
{
  for (const auto &entry : fs::directory_iterator(dir)) {
    if (entry.path().extension() == ".tmp") {
      return true;
    }
  }
  return false;
}

std::vector<uint8_t> HexToBytes(const char *hex)
{
  std::vector<uint8_t> out;
  auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  int hi = -1;
  for (const char *p = hex; *p != '\0'; ++p) {
    if (*p == ' ') continue;
    int v = nibble(*p);
    if (v < 0) continue;
    if (hi < 0) {
      hi = v;
    } else {
      out.push_back(static_cast<uint8_t>((hi << 4) | v));
      hi = -1;
    }
  }
  return out;
}

void CreateSampleDb(const fs::path &dbPath,
                    const StringX &passkey,
                    uint32 passes,
                    uint32 memKiB,
                    const StringX &title = L"TestTitle",
                    const StringX &secret = L"S3cret!Pass")
{
  PWScore core;
  core.NewFile(passkey);
  core.SetHashPasses(passes);
  core.SetHashMemKiB(memKiB);

  CItemData item;
  item.CreateUUID();
  item.SetTitle(title);
  item.SetPassword(secret);
  core.Execute(AddEntryCommand::Create(&core, item));

  const int rc = core.WriteFile(PathToStringX(dbPath));
  EXPECT(rc == PWScore::SUCCESS);
}

// Re-encrypts a valid .lumi3 file's decrypted payload under custom v1.3 Argon2
// parameters (type, passes, memKiB, lanes) to produce authentic test fixtures.
void RewrapVaultWithParams(const fs::path &srcPath,
                           const fs::path &dstPath,
                           const StringX &passkey,
                           uint8_t newArgon2Type,
                           uint32 newPasses,
                           uint32 newMemKiB,
                           uint32 newLanes)
{
  const std::vector<uint8_t> src = ReadAllBytes(srcPath);
  EXPECT(src.size() > sizeof(PWSfileV3::PTHDR) + sizeof(PWSfileV3::ENCSIZEHDR));

  PWSfileV3::PTHDR oldHdr{};
  std::memcpy(&oldHdr, src.data(), sizeof(oldHdr));

  unsigned char oldPtag[PWSfileV3::ARGON2_TAGLEN]{};
  const int chk = PWSfileV3::CheckPasskey(PathToStringX(srcPath), passkey, nullptr, oldPtag);
  EXPECT(chk == PWScore::SUCCESS);

  uint8_t oldNonce[crypto_aead_chacha20poly1305_NPUBBYTES];
  uint8_t oldKey[crypto_aead_chacha20poly1305_KEYBYTES];
  std::memcpy(oldNonce, oldPtag, sizeof(oldNonce));
  std::memcpy(oldKey, oldPtag + sizeof(oldNonce), sizeof(oldKey));

  uint64_t sz64 = 0;
  unsigned long long ptlen = 0;
  EXPECT(crypto_aead_chacha20poly1305_decrypt(
             reinterpret_cast<unsigned char *>(&sz64), &ptlen, nullptr,
             src.data() + sizeof(PWSfileV3::PTHDR), sizeof(PWSfileV3::ENCSIZEHDR),
             nullptr, 0, oldNonce, oldKey) == 0);
  sz64 = getInt64(reinterpret_cast<const unsigned char *>(&sz64));

  oldNonce[0]++;
  std::vector<uint8_t> plaintext(sz64);
  const size_t ctOffset = sizeof(PWSfileV3::PTHDR) + sizeof(PWSfileV3::ENCSIZEHDR);
  EXPECT(crypto_aead_chacha20poly1305_decrypt(
             plaintext.data(), &ptlen, nullptr,
             src.data() + ctOffset, sz64 + crypto_aead_chacha20poly1305_ABYTES,
             nullptr, 0, oldNonce, oldKey) == 0);

  PWSfileV3::PTHDR newHdr = oldHdr;
  newHdr.taghdr.Argon2Type = newArgon2Type;
  randombytes_buf(newHdr.salt, sizeof(newHdr.salt));
  putInt32(newHdr.nPasses, newPasses);
  putInt32(newHdr.nMemKiB, newMemKiB);
  putInt32(newHdr.nLanes, newLanes);

  unsigned char *pstr = nullptr;
  size_t passLen = 0;
  EXPECT(ConvertStringNFC(passkey, pstr, passLen));
  ZeroingByteArray pstrOwner(pstr, ZeroingByteArrayDeleter{passLen + 1});

  argon2_type a2type = Argon2_id;
  if (newArgon2Type == PWSfileV3::V3_ARGON2_D13) a2type = Argon2_d;
  else if (newArgon2Type == PWSfileV3::V3_ARGON2_I13) a2type = Argon2_i;
  else if (newArgon2Type == PWSfileV3::V3_ARGON2_ID13) a2type = Argon2_id;

  unsigned char newPtag[PWSfileV3::ARGON2_TAGLEN]{};
  argon2_context ctx{};
  ctx.out = newPtag;
  ctx.outlen = sizeof(newPtag);
  ctx.pwd = pstrOwner.get();
  ctx.pwdlen = static_cast<uint32_t>(passLen);
  ctx.salt = newHdr.salt;
  ctx.saltlen = sizeof(newHdr.salt);
  ctx.ad = reinterpret_cast<uint8_t *>(&newHdr.taghdr);
  ctx.adlen = sizeof(newHdr.taghdr);
  ctx.t_cost = newPasses;
  ctx.m_cost = newMemKiB;
  ctx.lanes = newLanes;
  ctx.threads = std::min<uint32>(newLanes, 4);
  ctx.version = ARGON2_VERSION_13;
  ctx.flags = ARGON2_FLAG_CLEAR_PASSWORD;
  EXPECT(argon2_ctx(&ctx, a2type) == ARGON2_OK);

  EXPECT(crypto_generichash_blake2b(newHdr.HPtag, sizeof(newHdr.HPtag),
                                    newPtag, sizeof(newPtag), nullptr, 0) == 0);

  uint8_t newNonce[crypto_aead_chacha20poly1305_NPUBBYTES];
  uint8_t newKey[crypto_aead_chacha20poly1305_KEYBYTES];
  std::memcpy(newNonce, newPtag, sizeof(newNonce));
  std::memcpy(newKey, newPtag + sizeof(newNonce), sizeof(newKey));

  PWSfileV3::ENCSIZEHDR encsz{};
  putInt64(reinterpret_cast<unsigned char *>(&encsz.sz), plaintext.size());
  unsigned long long ctlen = 0;
  EXPECT(crypto_aead_chacha20poly1305_encrypt(
             reinterpret_cast<unsigned char *>(&encsz), &ctlen,
             reinterpret_cast<unsigned char *>(&encsz.sz), sizeof(encsz.sz),
             nullptr, 0, nullptr, newNonce, newKey) == 0);

  newNonce[0]++;
  std::vector<uint8_t> ct(plaintext.size() + crypto_aead_chacha20poly1305_ABYTES);
  EXPECT(crypto_aead_chacha20poly1305_encrypt(
             ct.data(), &ctlen, plaintext.data(), plaintext.size(),
             nullptr, 0, nullptr, newNonce, newKey) == 0);

  std::vector<uint8_t> out;
  out.reserve(sizeof(newHdr) + sizeof(encsz) + ct.size());
  const auto *hdrBytes = reinterpret_cast<const uint8_t *>(&newHdr);
  const auto *szBytes = reinterpret_cast<const uint8_t *>(&encsz);
  out.insert(out.end(), hdrBytes, hdrBytes + sizeof(newHdr));
  out.insert(out.end(), szBytes, szBytes + sizeof(encsz));
  out.insert(out.end(), ct.begin(), ct.end());
  WriteAllBytes(dstPath, out);
}

// 1. Official RFC 9106 Section 5.1 (Argon2d), 5.2 (Argon2i), 5.3 (Argon2id) KATs
void test_rfc9106_kats()
{
  std::cout << "[RUN] test_rfc9106_kats\n";

  struct Kat {
    const char *name;
    argon2_type type;
    const char *expectedHex;
  };

  const Kat kats[] = {
      {"RFC 9106 5.1 Argon2d", Argon2_d,
       "51 2b 39 1b 6f 11 62 97 53 71 d3 09 19 73 42 94 "
       "f8 68 e3 be 39 84 f3 c1 a1 3a 4d b9 fa be 4a cb"},
      {"RFC 9106 5.2 Argon2i", Argon2_i,
       "c8 14 d9 d1 dc 7f 37 aa 13 f0 d7 7f 24 94 bd a1 "
       "c8 de 6b 01 6d d3 88 d2 99 52 a4 c4 67 2b 6c e8"},
      {"RFC 9106 5.3 Argon2id", Argon2_id,
       "0d 64 0d f5 8d 78 76 6c 08 c0 37 a3 4a 8b 53 c9 "
       "d0 1e f0 45 2d 75 b6 5e b5 25 20 e9 6b 01 e6 59"},
  };

  for (const auto &kat : kats) {
    const std::vector<uint8_t> expected = HexToBytes(kat.expectedHex);
    EXPECT(expected.size() == 32);

    for (uint32_t threads : {1u, 4u}) {
      std::array<uint8_t, 32> pwd;
      pwd.fill(0x01);
      std::array<uint8_t, 16> salt;
      salt.fill(0x02);
      std::array<uint8_t, 8> secret;
      secret.fill(0x03);
      std::array<uint8_t, 12> ad;
      ad.fill(0x04);
      std::array<uint8_t, 32> out{};

      argon2_context ctx{};
      ctx.out = out.data();
      ctx.outlen = static_cast<uint32_t>(out.size());
      ctx.pwd = pwd.data();
      ctx.pwdlen = static_cast<uint32_t>(pwd.size());
      ctx.salt = salt.data();
      ctx.saltlen = static_cast<uint32_t>(salt.size());
      ctx.secret = secret.data();
      ctx.secretlen = static_cast<uint32_t>(secret.size());
      ctx.ad = ad.data();
      ctx.adlen = static_cast<uint32_t>(ad.size());
      ctx.t_cost = 3;
      ctx.m_cost = 32;
      ctx.lanes = 4;
      ctx.threads = threads;
      ctx.version = ARGON2_VERSION_13;
      ctx.flags = ARGON2_DEFAULT_FLAGS;

      EXPECT(argon2_ctx(&ctx, kat.type) == ARGON2_OK);
      EXPECT(std::memcmp(out.data(), expected.data(), expected.size()) == 0);
    }
  }
}

// 2. ConvertStringNFC locale-independence, NFC equivalence, SMP, invalid codepoints
void test_convert_string_nfc_locale_independent()
{
  std::cout << "[RUN] test_convert_string_nfc_locale_independent\n";
  LocaleGuard locGuard("C");

  // NFD "e + combining acute" vs NFC "é"
  const StringX nfd(L"e\u0301");
  const StringX nfc(L"\u00e9");
  unsigned char *p1 = nullptr;
  unsigned char *p2 = nullptr;
  size_t l1 = 0, l2 = 0;
  EXPECT(ConvertStringNFC(nfd, p1, l1));
  ZeroingByteArray g1(p1, ZeroingByteArrayDeleter{l1 + 1});
  EXPECT(ConvertStringNFC(nfc, p2, l2));
  ZeroingByteArray g2(p2, ZeroingByteArrayDeleter{l2 + 1});
  EXPECT(l1 == 2 && l2 == 2);
  EXPECT(p1[0] == 0xC3 && p1[1] == 0xA9);
  EXPECT(std::memcmp(p1, p2, l1) == 0);

  // SMP emoji U+1F512 (🔒) -> F0 9F 94 92
  const StringX emoji(L"\U0001F512");
  unsigned char *pe = nullptr;
  size_t le = 0;
  EXPECT(ConvertStringNFC(emoji, pe, le));
  ZeroingByteArray ge(pe, ZeroingByteArrayDeleter{le + 1});
  EXPECT(le == 4);
  EXPECT(pe[0] == 0xF0 && pe[1] == 0x9F && pe[2] == 0x94 && pe[3] == 0x92);

  // Empty string
  unsigned char *pEmpty = nullptr;
  size_t lEmpty = 99;
  EXPECT(ConvertStringNFC(StringX(L""), pEmpty, lEmpty));
  ZeroingByteArray gEmpty(pEmpty, ZeroingByteArrayDeleter{lEmpty + 1});
  EXPECT(lEmpty == 0);

  // Invalid code points rejected cleanly
  if constexpr (sizeof(wchar_t) == 4) {
    const wchar_t invalidCodepoints[] = {
        static_cast<wchar_t>(0xD800),
        static_cast<wchar_t>(0xDFFF),
        static_cast<wchar_t>(0x110000),
    };
    for (wchar_t bad : invalidCodepoints) {
      StringX badStr(1, bad);
      unsigned char *pb = reinterpret_cast<unsigned char *>(0x1);
      size_t lb = 42;
      EXPECT(!ConvertStringNFC(badStr, pb, lb));
      EXPECT(pb == nullptr);
      EXPECT(lb == 0);
    }
  }

  // End-to-end vault created with NFD passphrase, unlocked with NFC passphrase under "C" locale
  TempDir tmp;
  const fs::path dbPath = tmp.path() / "nfc_test.lumi3";
  const StringX nfdPass(L"cafe\u0301-\U0001F512");
  const StringX nfcPass(L"caf\u00e9-\U0001F512");
  CreateSampleDb(dbPath, nfdPass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB);

  PWScore reader;
  EXPECT(reader.ReadFile(PathToStringX(dbPath), nfcPass) == PWScore::SUCCESS);
  EXPECT(reader.GetNumEntries() == 1);
}

void test_nfc_spaces_embedded_nul_and_passkey_validation()
{
  std::cout << "[RUN] test_nfc_spaces_embedded_nul_and_passkey_validation\n";

  // Non-ASCII Zs spaces map to ASCII 0x20
  const wchar_t zsSpaces[] = {
      0x00A0, // NO-BREAK SPACE
      0x1680, // OGHAM SPACE MARK
      0x2000, // EN QUAD (canonically decomposes to U+2002)
      0x2001, // EM QUAD (canonically decomposes to U+2003)
      0x2002, // EN SPACE
      0x2003, // EM SPACE
      0x2009, // THIN SPACE
      0x202F, // NARROW NO-BREAK SPACE
      0x205F, // MEDIUM MATHEMATICAL SPACE
      0x3000, // IDEOGRAPHIC SPACE
  };
  for (wchar_t sp : zsSpaces) {
    StringX s;
    s.push_back(L'a');
    s.push_back(sp);
    s.push_back(L'b');
    unsigned char *out = nullptr;
    size_t len = 0;
    EXPECT(ConvertStringNFC(s, out, len));
    ZeroingByteArray guard(out, ZeroingByteArrayDeleter{len + 1});
    EXPECT(len == 3);
    EXPECT(out[0] == 'a' && out[1] == 0x20 && out[2] == 'b' && out[3] == '\0');
  }

  // Hangul Jamo composition (U+1100 U+1161 -> U+AC00 = EA B0 80)
  {
    const StringX hangulNfd(L"\u1100\u1161");
    unsigned char *out = nullptr;
    size_t len = 0;
    EXPECT(ConvertStringNFC(hangulNfd, out, len));
    ZeroingByteArray guard(out, ZeroingByteArrayDeleter{len + 1});
    EXPECT(len == 3);
    EXPECT(out[0] == 0xEA && out[1] == 0xB0 && out[2] == 0x80);
  }

  // Canonical ordering + composition: a + dot-below + circumflex == a + circumflex + dot-below
  {
    const StringX s1(L"a\u0323\u0302");
    const StringX s2(L"a\u0302\u0323");
    unsigned char *p1 = nullptr, *p2 = nullptr;
    size_t l1 = 0, l2 = 0;
    EXPECT(ConvertStringNFC(s1, p1, l1));
    ZeroingByteArray g1(p1, ZeroingByteArrayDeleter{l1 + 1});
    EXPECT(ConvertStringNFC(s2, p2, l2));
    ZeroingByteArray g2(p2, ZeroingByteArrayDeleter{l2 + 1});
    EXPECT(l1 == 3 && l2 == 3);
    EXPECT(std::memcmp(p1, p2, l1) == 0);
    EXPECT(p1[0] == 0xE1 && p1[1] == 0xBA && p1[2] == 0xAD);
  }

  // Backward compatibility: embedded NUL, C0/C1 controls, Zl/Zp, PUA, noncharacters,
  // and unassigned code points remain valid in ConvertStringNFC for vault decryption
  {
    StringX withNul;
    withNul.push_back(L'a');
    withNul.push_back(L'\0');
    withNul.push_back(L'b');
    unsigned char *out = nullptr;
    size_t len = 0;
    EXPECT(ConvertStringNFC(withNul, out, len));
    ZeroingByteArray guard(out, ZeroingByteArrayDeleter{len + 1});
    EXPECT(len == 3);
    EXPECT(out[0] == 'a' && out[1] == '\0' && out[2] == 'b' && out[3] == '\0');
  }
  {
    const StringX legacyCtrl(L"pw\t\r\n\u0085");
    unsigned char *out = nullptr;
    size_t len = 0;
    EXPECT(ConvertStringNFC(legacyCtrl, out, len));
    ZeroingByteArray guard(out, ZeroingByteArrayDeleter{len + 1});
    EXPECT(len == 7); // "pw\t\r\n" (5) + U+0085 (C2 85)
    EXPECT(out[5] == 0xC2 && out[6] == 0x85);
  }
  {
    const StringX legacySpecial(L"\u2028\u2029\uE000\uFDD0\uFFFF\u0378");
    unsigned char *out = nullptr;
    size_t len = 0;
    EXPECT(ConvertStringNFC(legacySpecial, out, len));
    ZeroingByteArray guard(out, ZeroingByteArrayDeleter{len + 1});
    EXPECT(len > 0);
  }

  // End-to-end vault: Zs spaces in passphrase match ASCII space on unlock
  {
    TempDir tmp;
    const fs::path dbPath = tmp.path() / "zs_space_test.lumi3";
    const StringX zsPass(L"my\u00a0secret\u3000pass");
    const StringX asciiPass(L"my secret pass");
    CreateSampleDb(dbPath, zsPass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB);

    PWScore reader;
    EXPECT(reader.ReadFile(PathToStringX(dbPath), asciiPass) == PWScore::SUCCESS);
    EXPECT(reader.GetNumEntries() == 1);
  }

  // ValidateNewPasskey accepts normal Unicode (including Zs spaces)
  EXPECT(ValidateNewPasskey(StringX(L"Normal Pass! 123")));
  EXPECT(ValidateNewPasskey(StringX(L"cafe\u0301 \u00a0\u3000\U0001F512")));

  // Reject Cc (C0/C1 controls), Co (PUA), Zl/Zp, permanent noncharacters, and Cn (unassigned)
  const wchar_t rejectedBmpCodepoints[] = {
      0x0000, // Cc: NUL
      0x0009, // Cc: TAB
      0x000A, // Cc: LF
      0x000D, // Cc: CR
      0x001B, // Cc: ESC
      0x001F, // Cc: US
      0x007F, // Cc: DEL
      0x0080, // Cc: C1 start
      0x0085, // Cc: NEL
      0x009F, // Cc: C1 end
      0x2028, // Zl: Line Separator
      0x2029, // Zp: Paragraph Separator
      0xE000, // Co: PUA start
      0xF8FF, // Co: PUA end
      0xFDD0, // Noncharacter start
      0xFDEF, // Noncharacter end
      0xFFFE, // Noncharacter
      0xFFFF, // Noncharacter
      0x0378, // Cn: Unassigned (Greek block)
  };
  for (wchar_t cp : rejectedBmpCodepoints) {
    StringX s(L"abc");
    s.push_back(cp);
    s += L"def";
    EXPECT(!ValidateNewPasskey(s));
  }

  if constexpr (sizeof(wchar_t) == 4) {
    const wchar_t rejectedSupplementaryAndInvalid[] = {
        static_cast<wchar_t>(0xD800),   // Invalid surrogate
        static_cast<wchar_t>(0xDFFF),   // Invalid surrogate
        static_cast<wchar_t>(0x110000), // Out of range
        static_cast<wchar_t>(0x1FFFE),  // Plane 1 noncharacter
        static_cast<wchar_t>(0x1FFFF),  // Plane 1 noncharacter
        static_cast<wchar_t>(0x10FFFE), // Plane 16 noncharacter
        static_cast<wchar_t>(0x10FFFF), // Plane 16 noncharacter
        static_cast<wchar_t>(0xF0000),  // Co: Supplementary PUA-A
        static_cast<wchar_t>(0x100000), // Co: Supplementary PUA-B
        static_cast<wchar_t>(0x40000),  // Cn: Unassigned (Plane 4)
    };
    for (wchar_t bad : rejectedSupplementaryAndInvalid) {
      EXPECT(!ValidateNewPasskey(StringX(1, bad)));
    }
  }
}

// 3. Default write parameters, t >= 3 enforcement, and distinct salts per save
void test_default_write_params_and_distinct_salts()
{
  std::cout << "[RUN] test_default_write_params_and_distinct_salts\n";
  TempDir tmp;

  // Verify default parameters on fresh PWScore
  {
    PWScore fresh;
    EXPECT(fresh.GetHashPasses() == DEFAULT_HASH_PASSES);
    EXPECT(fresh.GetHashPasses() >= 3);
    EXPECT(fresh.GetHashMemKiB() == DEFAULT_HASH_MEM_KIB);
  }

  const fs::path db1 = tmp.path() / "db1.lumi3";
  const fs::path db2 = tmp.path() / "db2.lumi3";
  const StringX pass(L"DefaultParamPass!42");

  // Explicitly try setting t=1 and confirm WriteHeader clamps to t >= 3
  CreateSampleDb(db1, pass, 1, MIN_HASH_MEM_KIB);
  CreateSampleDb(db2, pass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB);

  const std::vector<uint8_t> b1 = ReadAllBytes(db1);
  const std::vector<uint8_t> b2 = ReadAllBytes(db2);
  EXPECT(b1.size() > sizeof(PWSfileV3::PTHDR));
  EXPECT(b2.size() > sizeof(PWSfileV3::PTHDR));

  PWSfileV3::PTHDR h1{}, h2{};
  std::memcpy(&h1, b1.data(), sizeof(h1));
  std::memcpy(&h2, b2.data(), sizeof(h2));

  EXPECT(std::memcmp(h1.taghdr.tag, "LuM3", 4) == 0);
  EXPECT(h1.taghdr.Argon2Type == PWSfileV3::V3_ARGON2_ID13);
  EXPECT(h1.taghdr.AEAD == PWSfileV3::V3_AEAD_CHACHA20POLY1305);
  EXPECT(h1.taghdr.Hash == PWSfileV3::V3_HASH_BLAKE2B);
  EXPECT(getInt32(h1.nPasses) == MIN_HASH_PASSES);
  EXPECT(getInt32(h1.nPasses) >= 3);
  EXPECT(getInt32(h1.nMemKiB) == MIN_HASH_MEM_KIB);
  const uint32 lanes = getInt32(h1.nLanes);
  EXPECT(lanes >= ARGON2_MIN_LANES && lanes <= MAX_WRITE_HASH_LANES);

  // Consecutive saves must use distinct 32-byte random salts
  EXPECT(std::memcmp(h1.salt, h2.salt, sizeof(h1.salt)) != 0);
}

// 4. Existing DB preserved on ARGON2_FAIL and aborted writes / destructor cleanup
void test_preserve_db_on_argon2_fail_and_abort_close()
{
  std::cout << "[RUN] test_preserve_db_on_argon2_fail_and_abort_close\n";
  TempDir tmp;
  const fs::path dbPath = tmp.path() / "preserve.lumi3";
  const StringX pass(L"PreservePass!99");

  CreateSampleDb(dbPath, pass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB, L"OriginalEntry", L"OrigSecret");
  const std::vector<uint8_t> origBytes = ReadAllBytes(dbPath);
  EXPECT(!HasTmpFiles(tmp.path()));

  // Subcase A: injected Argon2 OOM failure during WriteFile
  {
    PWScore core;
    EXPECT(core.ReadFile(PathToStringX(dbPath), pass) == PWScore::SUCCESS);

    CItemData extra;
    extra.CreateUUID();
    extra.SetTitle(L"UnsavedEntry");
    extra.SetPassword(L"UnsavedSecret");
    core.Execute(AddEntryCommand::Create(&core, extra));
    EXPECT(core.IsChanged());

    RunnerGuard failRunner([](const std::function<int()> &) -> int {
      return ARGON2_MEMORY_ALLOCATION_ERROR;
    });
    const int rc = core.WriteFile(PathToStringX(dbPath));
    EXPECT(rc == PWScore::ARGON2_FAIL);
    EXPECT(core.IsChanged());
    EXPECT(!HasTmpFiles(tmp.path()));
    EXPECT(ReadAllBytes(dbPath) == origBytes);
  }

  // Subcase B: m_HashMemKiB exceeding 85% RAM / available RAM cap
  {
    PWScore core;
    EXPECT(core.ReadFile(PathToStringX(dbPath), pass) == PWScore::SUCCESS);
    const uint32 maxAllowed = PWSfileV3::GetMaxAllowedArgon2MemKiB();
    core.SetHashMemKiB(maxAllowed < UINT32_MAX - 1024 ? maxAllowed + 1024 : UINT32_MAX);
    const int rc = core.WriteFile(PathToStringX(dbPath));
    EXPECT(rc == PWScore::ARGON2_FAIL);
    EXPECT(!HasTmpFiles(tmp.path()));
    EXPECT(ReadAllBytes(dbPath) == origBytes);
  }

  // Subcase C: PWSfileV3 opened for Write and destroyed without Close()
  {
    PWSfileV3 f(PathToStringX(dbPath), PWSfile::Write, PWSfile::V30);
    f.SetHashPasses(MIN_HASH_PASSES);
    f.SetHashMemKiB(MIN_HASH_MEM_KIB);
    EXPECT(f.Open(pass) == PWSfile::SUCCESS);
    // Destroy f without calling Close() -> must discard temp file and keep origBytes
  }
  EXPECT(!HasTmpFiles(tmp.path()));
  EXPECT(ReadAllBytes(dbPath) == origBytes);

  // Verify original database still decrypts cleanly
  PWScore verify;
  EXPECT(verify.ReadFile(PathToStringX(dbPath), pass) == PWScore::SUCCESS);
  EXPECT(verify.GetNumEntries() == 1);
  EXPECT(verify.GetEntryIter()->second.GetTitle() == L"OriginalEntry");
}

// 5. Crafted / adversarial headers and dropped v1.0 variants
void test_crafted_headers_and_dropped_v10()
{
  std::cout << "[RUN] test_crafted_headers_and_dropped_v10\n";
  TempDir tmp;
  const fs::path badPath = tmp.path() / "crafted.lumi3";
  const StringX pass(L"AnyPassphrase");

  auto makeValidBaseHdr = []() {
    PWSfileV3::PTHDR hdr{};
    std::memcpy(hdr.taghdr.tag, "LuM3", 4);
    hdr.taghdr.Argon2Type = PWSfileV3::V3_ARGON2_ID13;
    hdr.taghdr.AEAD = PWSfileV3::V3_AEAD_CHACHA20POLY1305;
    hdr.taghdr.Hash = PWSfileV3::V3_HASH_BLAKE2B;
    randombytes_buf(hdr.salt, sizeof(hdr.salt));
    putInt32(hdr.nPasses, 3);
    putInt32(hdr.nMemKiB, MIN_HASH_MEM_KIB);
    putInt32(hdr.nLanes, 2);
    return hdr;
  };

  auto writeHdr = [&](const PWSfileV3::PTHDR &hdr) {
    const auto *p = reinterpret_cast<const uint8_t *>(&hdr);
    WriteAllBytes(badPath, std::vector<uint8_t>(p, p + sizeof(hdr)));
  };

  std::atomic<int> argon2Calls{0};
  RunnerGuard countRunner([&](const std::function<int()> &work) -> int {
    ++argon2Calls;
    return work();
  });

  // Out-of-bounds KDF parameters must fail before invoking argon2_ctx
  struct BadParamCase {
    uint32 passes;
    uint32 memKiB;
    uint32 lanes;
  };
  const BadParamCase badParams[] = {
      {3, 0xFFFFFFFFu, 2},
      {3, 0u, 2},
      {3, ARGON2_MIN_MEMORY - 1, 1},
      {3, 8 * 4 - 1, 4},
      {0, MIN_HASH_MEM_KIB, 2},
      {MAX_HASH_PASSES + 1, MIN_HASH_MEM_KIB, 2},
      {0xFFFFFFFFu, MIN_HASH_MEM_KIB, 2},
      {3, MIN_HASH_MEM_KIB, 0},
      {3, MIN_HASH_MEM_KIB, MAX_HASH_LANES + 1},
      {3, MIN_HASH_MEM_KIB, 0xFFFFFFu},
  };
  for (const auto &tc : badParams) {
    PWSfileV3::PTHDR hdr = makeValidBaseHdr();
    putInt32(hdr.nPasses, tc.passes);
    putInt32(hdr.nMemKiB, tc.memKiB);
    putInt32(hdr.nLanes, tc.lanes);
    writeHdr(hdr);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::ARGON2_FAIL);
    EXPECT(argon2Calls.load() == 0);
  }

  // Dropped Argon2 v1.0 and invalid types
  const uint8_t unsupportedTypes[] = {
      PWSfileV3::V3_ARGON2_DS10,
      PWSfileV3::V3_ARGON2_ID10,
      PWSfileV3::V3_ARGON2_D10,
      PWSfileV3::V3_ARGON2_I10,
      0xFF,
  };
  for (uint8_t t : unsupportedTypes) {
    PWSfileV3::PTHDR hdr = makeValidBaseHdr();
    hdr.taghdr.Argon2Type = t;
    writeHdr(hdr);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::ARGON2_FAIL);
    EXPECT(argon2Calls.load() == 0);
  }

  // Wrong magic tag
  {
    PWSfileV3::PTHDR hdr = makeValidBaseHdr();
    hdr.taghdr.tag[0] = 'X';
    writeHdr(hdr);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::NOT_LUMI3_FILE);
  }

  // Unsupported AEAD / Hash
  {
    PWSfileV3::PTHDR hdr = makeValidBaseHdr();
    hdr.taghdr.AEAD = PWSfileV3::V3_AEAD_NORX6461;
    writeHdr(hdr);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::CRYPTO_ERROR);
  }
  {
    PWSfileV3::PTHDR hdr = makeValidBaseHdr();
    hdr.taghdr.Hash = PWSfileV3::V3_HASH_SHAKE256;
    writeHdr(hdr);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::CRYPTO_ERROR);
  }

  // Truncated header
  {
    WriteAllBytes(badPath, std::vector<uint8_t>(20, 0x41));
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(badPath), pass) == PWScore::TRUNCATED_FILE);
  }
  EXPECT(argon2Calls.load() == 0);
}

// 6. Tampered header/ciphertext/HPtag and CheckPasskey failure side effects
void test_tampered_file_and_checkpasskey_side_effects()
{
  std::cout << "[RUN] test_tampered_file_and_checkpasskey_side_effects\n";
  TempDir tmp;
  const fs::path goodPath = tmp.path() / "good.lumi3";
  const fs::path mutPath = tmp.path() / "mutated.lumi3";
  const StringX pass(L"TamperTest!Pass");

  CreateSampleDb(goodPath, pass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB);
  const std::vector<uint8_t> goodBytes = ReadAllBytes(goodPath);

  auto testFlipCheck = [&](size_t byteOffset, uint8_t xorMask, int expectedRc, bool fullRead) {
    std::vector<uint8_t> mut = goodBytes;
    mut.at(byteOffset) ^= xorMask;
    WriteAllBytes(mutPath, mut);
    if (fullRead) {
      PWScore core;
      EXPECT(core.ReadFile(PathToStringX(mutPath), pass) == expectedRc);
    } else {
      EXPECT(PWSfileV3::CheckPasskey(PathToStringX(mutPath), pass) == expectedRc);
    }
  };

  // Flip Argon2Type from ID13 (6) -> D13 (4)
  testFlipCheck(offsetof(PWSfileV3::PTHDR, taghdr) + offsetof(PWSfileV3::TAGHDR, Argon2Type),
                static_cast<uint8_t>(PWSfileV3::V3_ARGON2_ID13 ^ PWSfileV3::V3_ARGON2_D13),
                PWScore::WRONG_PASSWORD, false);
  // Flip salt bit
  testFlipCheck(offsetof(PWSfileV3::PTHDR, salt) + 5, 0x01, PWScore::WRONG_PASSWORD, false);
  // Flip nPasses from 3 -> 4 (still valid bounds)
  {
    std::vector<uint8_t> mut = goodBytes;
    putInt32(mut.data() + offsetof(PWSfileV3::PTHDR, nPasses), 4);
    WriteAllBytes(mutPath, mut);
    EXPECT(PWSfileV3::CheckPasskey(PathToStringX(mutPath), pass) == PWScore::WRONG_PASSWORD);
  }
  // Flip HPtag bit
  testFlipCheck(offsetof(PWSfileV3::PTHDR, HPtag), 0x80, PWScore::WRONG_PASSWORD, false);
  // Flip ENCSZ ciphertext bit
  testFlipCheck(sizeof(PWSfileV3::PTHDR) + 2, 0x01, PWScore::CRYPTO_ERROR, true);
  // Flip payload ciphertext bit
  testFlipCheck(goodBytes.size() - 1, 0x01, PWScore::CRYPTO_ERROR, true);
  // Truncate payload
  {
    std::vector<uint8_t> trunc(goodBytes.begin(), goodBytes.end() - 4);
    WriteAllBytes(mutPath, trunc);
    PWScore core;
    EXPECT(core.ReadFile(PathToStringX(mutPath), pass) == PWScore::TRUNCATED_FILE);
  }

  // Failed CheckPasskey must not mutate tCOST/mCOST and must wipe caller aPtag
  {
    unsigned char aPtag[PWSfileV3::ARGON2_TAGLEN];
    std::memset(aPtag, 0xAA, sizeof(aPtag));
    uint32 tCost = 999;
    uint32 mCost = 888;
    const int rc = PWSfileV3::CheckPasskey(
        PathToStringX(goodPath), StringX(L"WrongPassword"), nullptr, aPtag, &tCost, &mCost);
    EXPECT(rc == PWScore::WRONG_PASSWORD);
    EXPECT(tCost == 999);
    EXPECT(mCost == 888);
    const bool allZero = std::all_of(aPtag, aPtag + sizeof(aPtag),
                                     [](unsigned char b) { return b == 0; });
    EXPECT(allZero);
  }
}

// 7. v1.3 read compat (D13/I13/ID13, t=1, high nLanes > CPUs), auto-upgrade, single KDF run
void test_v13_compat_high_lanes_upgrade_and_single_run()
{
  std::cout << "[RUN] test_v13_compat_high_lanes_upgrade_and_single_run\n";
  TempDir tmp;
  const fs::path basePath = tmp.path() / "base.lumi3";
  const StringX pass(L"CompatUpgrade!77");
  CreateSampleDb(basePath, pass, MIN_HASH_PASSES, MIN_HASH_MEM_KIB, L"CompatEntry", L"CompatSecret");

  struct VariantCase {
    const char *file;
    uint8_t argon2Type;
    uint32 passes;
    uint32 lanes;
  };
  const VariantCase cases[] = {
      {"d13_t1.lumi3", PWSfileV3::V3_ARGON2_D13, 1, 2},
      {"i13_t1.lumi3", PWSfileV3::V3_ARGON2_I13, 1, 2},
      {"id13_lanes64.lumi3", PWSfileV3::V3_ARGON2_ID13, 3, 64},
  };

  for (const auto &vc : cases) {
    const fs::path fixturePath = tmp.path() / vc.file;
    RewrapVaultWithParams(basePath, fixturePath, pass, vc.argon2Type,
                          vc.passes, MIN_HASH_MEM_KIB, vc.lanes);

    std::atomic<int> argon2Calls{0};
    RunnerGuard countRunner([&](const std::function<int()> &work) -> int {
      ++argon2Calls;
      return work();
    });

    PWScore reader;
    EXPECT(reader.ReadFile(PathToStringX(fixturePath), pass) == PWScore::SUCCESS);
    // Must invoke Argon2 exactly once on ReadFile (no duplicate CheckPasskey)
    EXPECT(argon2Calls.load() == 1);
    EXPECT(reader.GetNumEntries() == 1);
    EXPECT(reader.GetEntryIter()->second.GetTitle() == L"CompatEntry");
    EXPECT(reader.GetEntryIter()->second.GetPassword() == L"CompatSecret");
    EXPECT(reader.GetHashPasses() == vc.passes);
    EXPECT(reader.GetHashMemKiB() == MIN_HASH_MEM_KIB);
  }

  // Re-saving a legacy t=1 D13 vault must auto-upgrade to Argon2id v1.3 and t >= 3
  {
    const fs::path d13Path = tmp.path() / "d13_t1.lumi3";
    const fs::path upgradedPath = tmp.path() / "upgraded.lumi3";
    PWScore core;
    EXPECT(core.ReadFile(PathToStringX(d13Path), pass) == PWScore::SUCCESS);
    EXPECT(core.GetHashPasses() == 1);
    EXPECT(core.WriteFile(PathToStringX(upgradedPath)) == PWScore::SUCCESS);

    const std::vector<uint8_t> bytes = ReadAllBytes(upgradedPath);
    PWSfileV3::PTHDR hdr{};
    std::memcpy(&hdr, bytes.data(), sizeof(hdr));
    EXPECT(hdr.taghdr.Argon2Type == PWSfileV3::V3_ARGON2_ID13);
    EXPECT(getInt32(hdr.nPasses) == MIN_HASH_PASSES);
    EXPECT(getInt32(hdr.nPasses) >= 3);

    PWScore verify;
    EXPECT(verify.ReadFile(PathToStringX(upgradedPath), pass) == PWScore::SUCCESS);
    EXPECT(verify.GetEntryIter()->second.GetPassword() == L"CompatSecret");
  }
}

// 8. PWScore::ReInit() restores default KDF parameters
void test_pwscore_reinit_resets_kdf_params()
{
  std::cout << "[RUN] test_pwscore_reinit_resets_kdf_params\n";
  PWScore core;
  core.SetHashPasses(9);
  core.SetHashMemKiB(64U << 10);
  EXPECT(core.GetHashPasses() == 9);
  EXPECT(core.GetHashMemKiB() == (64U << 10));

  core.ReInit(true);
  EXPECT(core.GetHashPasses() == DEFAULT_HASH_PASSES);
  EXPECT(core.GetHashMemKiB() == DEFAULT_HASH_MEM_KIB);
}

// 9. Database salt is non-zero and strictly unique on every write/re-save
void test_salt_unique_and_nonzero_on_each_write()
{
  std::cout << "[RUN] test_salt_unique_and_nonzero_on_each_write\n";
  TempDir tmp;
  const fs::path dbPath = tmp.path() / "salt_rotation.lumi3";
  const StringX pass(L"SaltRotationPass!55");

  PWScore core;
  core.NewFile(pass);
  core.SetHashPasses(MIN_HASH_PASSES);
  core.SetHashMemKiB(MIN_HASH_MEM_KIB);

  CItemData item;
  item.CreateUUID();
  item.SetTitle(L"SaltCheck");
  item.SetPassword(L"SaltSecret");
  core.Execute(AddEntryCommand::Create(&core, item));

  using SaltBytes = std::array<uint8_t, SaltLengthV3>;
  using HptagBytes = std::array<uint8_t, PWSfileV3::HPTAGLEN>;
  std::vector<SaltBytes> seenSalts;
  std::vector<HptagBytes> seenHptags;

  auto recordAndCheck = [&](const fs::path &p) {
    const std::vector<uint8_t> raw = ReadAllBytes(p);
    EXPECT(raw.size() > sizeof(PWSfileV3::PTHDR));
    PWSfileV3::PTHDR hdr{};
    std::memcpy(&hdr, raw.data(), sizeof(hdr));

    SaltBytes salt{};
    std::memcpy(salt.data(), hdr.salt, salt.size());
    const bool nonZero = std::any_of(salt.begin(), salt.end(),
                                     [](uint8_t b) { return b != 0; });
    EXPECT(nonZero);

    for (const auto &prev : seenSalts) {
      EXPECT(salt != prev);
    }
    seenSalts.push_back(salt);

    HptagBytes hptag{};
    std::memcpy(hptag.data(), hdr.HPtag, hptag.size());
    for (const auto &prev : seenHptags) {
      EXPECT(hptag != prev);
    }
    seenHptags.push_back(hptag);
  };

  // Three consecutive writes from the same PWScore instance
  for (int i = 0; i < 3; ++i) {
    EXPECT(core.WriteFile(PathToStringX(dbPath)) == PWScore::SUCCESS);
    recordAndCheck(dbPath);
  }

  // Two more writes after re-opening the database from disk
  for (int i = 0; i < 2; ++i) {
    PWScore reopened;
    EXPECT(reopened.ReadFile(PathToStringX(dbPath), pass) == PWScore::SUCCESS);
    EXPECT(reopened.WriteFile(PathToStringX(dbPath)) == PWScore::SUCCESS);
    recordAndCheck(dbPath);
  }

  EXPECT(seenSalts.size() == 5);
}

} // namespace

int main()
{
  if (sodium_init() < 0) {
    std::cerr << "sodium_init failed\n";
    return 1;
  }

  try {
    test_rfc9106_kats();
    test_convert_string_nfc_locale_independent();
    test_nfc_spaces_embedded_nul_and_passkey_validation();
    test_default_write_params_and_distinct_salts();
    test_preserve_db_on_argon2_fail_and_abort_close();
    test_crafted_headers_and_dropped_v10();
    test_tampered_file_and_checkpasskey_side_effects();
    test_v13_compat_high_lanes_upgrade_and_single_run();
    test_pwscore_reinit_resets_kdf_params();
    test_salt_unique_and_nonzero_on_each_write();
  } catch (const std::exception &ex) {
    std::cerr << "UNHANDLED EXCEPTION: " << ex.what() << "\n";
    return 1;
  }

  if (g_failures != 0) {
    std::cerr << "FAILED: " << g_failures << " check(s) failed\n";
    return 1;
  }
  std::cout << "ALL ARGON2 TESTS PASSED\n";
  return 0;
}
