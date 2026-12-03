/*
* Copyright (c) 2003-2026 Rony Shapiro <ronys@pwsafe.org>.
* All rights reserved. Use of the code is allowed under the
* Artistic License 2.0 terms, as specified in the LICENSE file
* distributed with this code, or available from
* http://www.opensource.org/licenses/artistic-license-2.0.php
* Contributed by Ashley R. Thomas, 18-Oct-2023
*/
// TotpCore.cpp
//-----------------------------------------------------------------------------

/**
 * Self-contained TOTP-SHA1 implementation (RFC 4648 Base32, RFC 3174 SHA-1,
 * RFC 2104 HMAC-SHA1, RFC 4226 HOTP, RFC 6238 TOTP: 6 digits, 30-second step).
 */

#include "TotpCore.h"

#include <sodium/utils.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <vector>

#include "ItemData.h"
#include "UTF8Conv.h"
#include "Util.h"

namespace PWSTotp {

namespace {

constexpr size_t SHA1_BLOCK_SIZE = 64;
constexpr size_t SHA1_DIGEST_SIZE = 20;

inline uint32_t Rotl32(uint32_t v, unsigned shift) noexcept
{
  return (v << shift) | (v >> (32u - shift));
}

class Sha1 {
public:
  Sha1() noexcept { Reset(); }

  ~Sha1()
  {
    sodium_memzero(m_h.data(), m_h.size() * sizeof(uint32_t));
    sodium_memzero(m_buf.data(), m_buf.size());
    m_bufLen = 0;
    m_totalBytes = 0;
  }

  Sha1(const Sha1 &) = delete;
  Sha1 &operator=(const Sha1 &) = delete;

  void Reset() noexcept
  {
    m_h = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
    m_bufLen = 0;
    m_totalBytes = 0;
  }

  void Update(const uint8_t *data, size_t len) noexcept
  {
    if (len == 0 || data == nullptr) {
      return;
    }
    m_totalBytes += len;
    if (m_bufLen > 0) {
      const size_t take = std::min(len, SHA1_BLOCK_SIZE - m_bufLen);
      std::memcpy(m_buf.data() + m_bufLen, data, take);
      m_bufLen += take;
      data += take;
      len -= take;
      if (m_bufLen == SHA1_BLOCK_SIZE) {
        ProcessBlock(m_buf.data());
        m_bufLen = 0;
      }
    }
    while (len >= SHA1_BLOCK_SIZE) {
      ProcessBlock(data);
      data += SHA1_BLOCK_SIZE;
      len -= SHA1_BLOCK_SIZE;
    }
    if (len > 0) {
      std::memcpy(m_buf.data(), data, len);
      m_bufLen = len;
    }
  }

  void Final(std::array<uint8_t, SHA1_DIGEST_SIZE> &digest) noexcept
  {
    const uint64_t totalBits = m_totalBytes * 8ULL;
    m_buf[m_bufLen++] = 0x80u;
    if (m_bufLen > 56) {
      std::memset(m_buf.data() + m_bufLen, 0, SHA1_BLOCK_SIZE - m_bufLen);
      ProcessBlock(m_buf.data());
      m_bufLen = 0;
    }
    std::memset(m_buf.data() + m_bufLen, 0, 56 - m_bufLen);
    for (int i = 0; i < 8; ++i) {
      m_buf[56 + i] = static_cast<uint8_t>((totalBits >> (56 - i * 8)) & 0xFFu);
    }
    ProcessBlock(m_buf.data());

    for (size_t i = 0; i < 5; ++i) {
      digest[i * 4 + 0] = static_cast<uint8_t>((m_h[i] >> 24) & 0xFFu);
      digest[i * 4 + 1] = static_cast<uint8_t>((m_h[i] >> 16) & 0xFFu);
      digest[i * 4 + 2] = static_cast<uint8_t>((m_h[i] >> 8) & 0xFFu);
      digest[i * 4 + 3] = static_cast<uint8_t>(m_h[i] & 0xFFu);
    }
  }

private:
  void ProcessBlock(const uint8_t block[SHA1_BLOCK_SIZE]) noexcept
  {
    uint32_t w[80];
    ScopedMemZero wipeW(w, sizeof(w));

    for (size_t i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(block[i * 4 + 0]) << 24) |
             (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
             (static_cast<uint32_t>(block[i * 4 + 3]));
    }
    for (size_t i = 16; i < 80; ++i) {
      w[i] = Rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    }

    uint32_t a = m_h[0];
    uint32_t b = m_h[1];
    uint32_t c = m_h[2];
    uint32_t d = m_h[3];
    uint32_t e = m_h[4];

    for (size_t i = 0; i < 80; ++i) {
      uint32_t f = 0;
      uint32_t k = 0;
      if (i < 20) {
        f = (b & c) | ((~b) & d);
        k = 0x5A827999u;
      } else if (i < 40) {
        f = b ^ c ^ d;
        k = 0x6ED9EBA1u;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8F1BBCDCu;
      } else {
        f = b ^ c ^ d;
        k = 0xCA62C1D6u;
      }
      const uint32_t temp = Rotl32(a, 5) + f + e + k + w[i];
      e = d;
      d = c;
      c = Rotl32(b, 30);
      b = a;
      a = temp;
    }

    m_h[0] += a;
    m_h[1] += b;
    m_h[2] += c;
    m_h[3] += d;
    m_h[4] += e;
  }

  std::array<uint32_t, 5> m_h{};
  std::array<uint8_t, SHA1_BLOCK_SIZE> m_buf{};
  size_t m_bufLen{0};
  uint64_t m_totalBytes{0};
};

void HmacSha1(const uint8_t *key, size_t keyLen,
              const uint8_t *msg, size_t msgLen,
              std::array<uint8_t, SHA1_DIGEST_SIZE> &out) noexcept
{
  std::array<uint8_t, SHA1_BLOCK_SIZE> keyBlock{};
  std::array<uint8_t, SHA1_BLOCK_SIZE> ipad{};
  std::array<uint8_t, SHA1_BLOCK_SIZE> opad{};
  std::array<uint8_t, SHA1_DIGEST_SIZE> innerDigest{};

  ScopedMemZero wipeKeyBlock(keyBlock.data(), keyBlock.size());
  ScopedMemZero wipeIpad(ipad.data(), ipad.size());
  ScopedMemZero wipeOpad(opad.data(), opad.size());
  ScopedMemZero wipeInner(innerDigest.data(), innerDigest.size());

  if (keyLen > SHA1_BLOCK_SIZE) {
    Sha1 keyHash;
    keyHash.Update(key, keyLen);
    std::array<uint8_t, SHA1_DIGEST_SIZE> hashedKey{};
    ScopedMemZero wipeHashedKey(hashedKey.data(), hashedKey.size());
    keyHash.Final(hashedKey);
    std::memcpy(keyBlock.data(), hashedKey.data(), hashedKey.size());
  } else if (keyLen > 0 && key != nullptr) {
    std::memcpy(keyBlock.data(), key, keyLen);
  }

  for (size_t i = 0; i < SHA1_BLOCK_SIZE; ++i) {
    ipad[i] = keyBlock[i] ^ 0x36u;
    opad[i] = keyBlock[i] ^ 0x5Cu;
  }

  Sha1 inner;
  inner.Update(ipad.data(), ipad.size());
  inner.Update(msg, msgLen);
  inner.Final(innerDigest);

  Sha1 outer;
  outer.Update(opad.data(), opad.size());
  outer.Update(innerDigest.data(), innerDigest.size());
  outer.Final(out);
}

int Base32Value(wchar_t c) noexcept
{
  if (c >= L'A' && c <= L'Z') return static_cast<int>(c - L'A');
  if (c >= L'a' && c <= L'z') return static_cast<int>(c - L'a');
  if (c >= L'2' && c <= L'7') return static_cast<int>(c - L'2') + 26;
  return -1;
}

bool IsIgnoredSeparator(wchar_t c) noexcept
{
  return c == L' ' || c == L'-' || c == L'\t' || c == L'\r' || c == L'\n';
}

TOTP_Result DecodeBase32Key(const StringX &base32Key, std::vector<uint8_t> &decodedOut)
{
  decodedOut.clear();
  if (base32Key.empty()) {
    return TotpKeyNotFound;
  }

  std::vector<uint8_t> symbols;
  symbols.reserve(base32Key.size());
  struct VecWiper {
    std::vector<uint8_t> &v;
    ~VecWiper()
    {
      if (!v.empty()) {
        sodium_memzero(v.data(), v.size());
      }
    }
  } symbolsWiper{symbols};

  bool seenPadding = false;
  size_t padCount = 0;

  for (wchar_t c : base32Key) {
    if (IsIgnoredSeparator(c)) {
      continue;
    }
    if (c == L'=') {
      seenPadding = true;
      ++padCount;
      continue;
    }
    const int val = Base32Value(c);
    if (val < 0) {
      return InvalidCharactersInKey;
    }
    if (seenPadding) {
      return KeyBase32DecodingFailure;
    }
    symbols.push_back(static_cast<uint8_t>(val));
  }

  if (symbols.empty()) {
    return padCount == 0 ? TotpKeyNotFound : KeyBase32DecodingFailure;
  }

  const size_t rem = symbols.size() % 8;
  if (rem == 1 || rem == 3 || rem == 6) {
    return KeyBase32DecodingFailure;
  }
  if (padCount > 0) {
    const size_t expectedPad = (rem == 0) ? 0 : (8 - rem);
    if (padCount != expectedPad) {
      return KeyBase32DecodingFailure;
    }
  }

  decodedOut.reserve((symbols.size() * 5) / 8);
  uint32_t acc = 0;
  int bits = 0;
  for (uint8_t v : symbols) {
    acc = (acc << 5) | v;
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      decodedOut.push_back(static_cast<uint8_t>((acc >> bits) & 0xFFu));
    }
  }
  if (bits > 0) {
    const uint32_t trailingMask = (1u << bits) - 1u;
    if ((acc & trailingMask) != 0) {
      if (!decodedOut.empty()) {
        sodium_memzero(decodedOut.data(), decodedOut.size());
        decodedOut.clear();
      }
      return KeyBase32DecodingFailure;
    }
  }

  return decodedOut.empty() ? KeyBase32DecodingFailure : Success;
}

bool IsAsciiWhitespace(wchar_t c) noexcept
{
  return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
}

StringX TrimWhitespace(const StringX &s)
{
  size_t start = 0;
  while (start < s.size() && IsAsciiWhitespace(s[start])) {
    ++start;
  }
  size_t end = s.size();
  while (end > start && IsAsciiWhitespace(s[end - 1])) {
    --end;
  }
  return s.substr(start, end - start);
}

bool EqualsAsciiIgnoreCase(const StringX &a, const wchar_t *b) noexcept
{
  size_t i = 0;
  for (; b[i] != L'\0'; ++i) {
    if (i >= a.size()) {
      return false;
    }
    wchar_t ca = a[i];
    wchar_t cb = b[i];
    if (ca >= L'A' && ca <= L'Z') ca = static_cast<wchar_t>(ca - L'A' + L'a');
    if (cb >= L'A' && cb <= L'Z') cb = static_cast<wchar_t>(cb - L'A' + L'a');
    if (ca != cb) {
      return false;
    }
  }
  return i == a.size();
}

bool StartsWithAsciiIgnoreCase(const StringX &s, const wchar_t *prefix) noexcept
{
  for (size_t i = 0; prefix[i] != L'\0'; ++i) {
    if (i >= s.size()) {
      return false;
    }
    wchar_t ca = s[i];
    wchar_t cb = prefix[i];
    if (ca >= L'A' && ca <= L'Z') ca = static_cast<wchar_t>(ca - L'A' + L'a');
    if (cb >= L'A' && cb <= L'Z') cb = static_cast<wchar_t>(cb - L'A' + L'a');
    if (ca != cb) {
      return false;
    }
  }
  return true;
}

int HexDigitValue(wchar_t c) noexcept
{
  if (c >= L'0' && c <= L'9') return static_cast<int>(c - L'0');
  if (c >= L'A' && c <= L'F') return static_cast<int>(c - L'A') + 10;
  if (c >= L'a' && c <= L'f') return static_cast<int>(c - L'a') + 10;
  return -1;
}

bool IsUnreservedUriByte(uint8_t b) noexcept
{
  return (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') ||
         (b >= '0' && b <= '9') || b == '-' || b == '_' || b == '.' || b == '~';
}

StringX PercentEncodeUtf8(const StringX &input)
{
  static constexpr wchar_t kHex[] = L"0123456789ABCDEF";
  CUTF8Conv conv;
  const unsigned char *utf8 = nullptr;
  size_t utf8Len = 0;
  if (!conv.ToUTF8(input, utf8, utf8Len) || utf8 == nullptr) {
    return StringX();
  }
  StringX out;
  out.reserve(utf8Len * 3);
  for (size_t i = 0; i < utf8Len; ++i) {
    const uint8_t b = utf8[i];
    if (IsUnreservedUriByte(b)) {
      out.push_back(static_cast<wchar_t>(b));
    } else {
      out.push_back(L'%');
      out.push_back(kHex[(b >> 4) & 0x0Fu]);
      out.push_back(kHex[b & 0x0Fu]);
    }
  }
  return out;
}

bool PercentDecodeAscii(const StringX &encoded, StringX &decodedOut)
{
  decodedOut.clear();
  decodedOut.reserve(encoded.size());
  for (size_t i = 0; i < encoded.size(); ++i) {
    const wchar_t c = encoded[i];
    if (c == L'%') {
      if (i + 2 >= encoded.size()) {
        return false;
      }
      const int hi = HexDigitValue(encoded[i + 1]);
      const int lo = HexDigitValue(encoded[i + 2]);
      if (hi < 0 || lo < 0) {
        return false;
      }
      decodedOut.push_back(static_cast<wchar_t>((hi << 4) | lo));
      i += 2;
    } else if (c == L'+') {
      decodedOut.push_back(L' ');
    } else {
      decodedOut.push_back(c);
    }
  }
  return true;
}

StringX NormalizeBase32Secret(const StringX &base32Key)
{
  StringX normalized;
  normalized.reserve(base32Key.size());
  for (wchar_t c : base32Key) {
    if (IsIgnoredSeparator(c) || c == L'=') {
      continue;
    }
    if (c >= L'a' && c <= L'z') {
      c = static_cast<wchar_t>(c - L'a' + L'A');
    }
    normalized.push_back(c);
  }
  return normalized;
}

} // namespace

std::wstring GetTotpErrorString(TOTP_Result r)
{
  switch (r) {
    case Success:
      return L"The Authentication Code operation was successful";
    case InvalidTotpConfiguration:
      return L"The Authentication Code configuration is invalid";
    case TotpKeyNotFound:
      return L"The authentication secret was not found";
    case InvalidCharactersInKey:
      return L"Allowed characters are A-Z, 2-7, space, dash, and optional '=' padding";
    case KeyBase32DecodingFailure:
      return L"Invalid Base32 authentication secret";
    default:
      return L"An unknown Authentication Code error occurred";
  }
}

void GetCurrentTotpIntervalInformation(uint8_t time_step_seconds, time_t start_time,
                                       time_t& time_now, double& ratio_expired)
{
  if (time_step_seconds == 0) {
    time_step_seconds = TOTP_DEFAULT_TIME_STEP_SECONDS;
  }
  const int64_t one_second_msecs = 1000;
  const int64_t interval_msecs = static_cast<int64_t>(time_step_seconds) * one_second_msecs;
  const int64_t start_time_msecs = static_cast<int64_t>(start_time) * one_second_msecs;

  const auto chrono_time_now = std::chrono::system_clock::now().time_since_epoch();
  time_now = static_cast<time_t>(
      std::chrono::duration_cast<std::chrono::seconds>(chrono_time_now).count());
  const int64_t time_now_msecs =
      std::chrono::duration_cast<std::chrono::milliseconds>(chrono_time_now).count();
  const int64_t elapsed_msecs = time_now_msecs - start_time_msecs;
  int64_t rem = elapsed_msecs % interval_msecs;
  if (rem < 0) {
    rem += interval_msecs;
  }
  ratio_expired = static_cast<double>(rem) / static_cast<double>(interval_msecs);
}

TOTP_Result GenerateTotpCodeAtTime(const StringX& base32Key, time_t timeNow,
                                   uint32_t& totpCode)
{
  totpCode = TOTP_INVALID_AUTH_CODE;
  if (timeNow < 0) {
    return InvalidTotpConfiguration;
  }

  std::vector<uint8_t> keyBytes;
  struct KeyWiper {
    std::vector<uint8_t> &v;
    ~KeyWiper()
    {
      if (!v.empty()) {
        sodium_memzero(v.data(), v.size());
      }
    }
  } wipeKey{keyBytes};

  const TOTP_Result decRes = DecodeBase32Key(base32Key, keyBytes);
  if (decRes != Success) {
    return decRes;
  }

  const uint64_t step = static_cast<uint64_t>(timeNow) / TOTP_DEFAULT_TIME_STEP_SECONDS;
  uint8_t counter[8];
  for (int i = 7; i >= 0; --i) {
    counter[i] = static_cast<uint8_t>(step >> ((7 - i) * 8));
  }

  std::array<uint8_t, SHA1_DIGEST_SIZE> mac{};
  ScopedMemZero wipeMac(mac.data(), mac.size());
  HmacSha1(keyBytes.data(), keyBytes.size(), counter, sizeof(counter), mac);

  const size_t offset = static_cast<size_t>(mac[SHA1_DIGEST_SIZE - 1] & 0x0Fu);
  const uint32_t binCode =
      (static_cast<uint32_t>(mac[offset] & 0x7Fu) << 24) |
      (static_cast<uint32_t>(mac[offset + 1]) << 16) |
      (static_cast<uint32_t>(mac[offset + 2]) << 8) |
      static_cast<uint32_t>(mac[offset + 3]);

  totpCode = binCode % 1000000u;
  return Success;
}

TOTP_Result GetNextTotpAuthCode(const CItemData& data, uint32_t& totpCode,
                                time_t* pBasisTimeNow, double* pRatioExpired)
{
  totpCode = TOTP_INVALID_AUTH_CODE;

  const StringX totp_key = data.GetTwoFactorKey();
  if (totp_key.empty()) {
    return TotpKeyNotFound;
  }

  time_t time_now = 0;
  double ratio_expired = 0.0;
  GetCurrentTotpIntervalInformation(TOTP_DEFAULT_TIME_STEP_SECONDS, 0,
                                    time_now, ratio_expired);
  if (pBasisTimeNow != nullptr) {
    *pBasisTimeNow = time_now;
  }
  if (pRatioExpired != nullptr) {
    *pRatioExpired = ratio_expired;
  }
  return GenerateTotpCodeAtTime(totp_key, time_now, totpCode);
}

StringX TotpCodeToString(uint32_t totp_auth_code)
{
  wchar_t buf[16];
  ScopedMemZero wipeBuf(buf, sizeof(buf));
  std::swprintf(buf, sizeof(buf) / sizeof(buf[0]), L"%0*u",
                static_cast<int>(TOTP_DEFAULT_AUTH_CODE_LENGTH), totp_auth_code);
  return StringX(buf);
}

TOTP_Result GetNextTotpAuthCodeString(const CItemData& data, StringX& totpAuthCodeStr,
                                      time_t* pBasisTimeNow, double* pRatioExpired)
{
  totpAuthCodeStr.clear();
  uint32_t totp_auth_code = TOTP_INVALID_AUTH_CODE;
  const TOTP_Result result = GetNextTotpAuthCode(data, totp_auth_code,
                                                 pBasisTimeNow, pRatioExpired);
  if (result == Success) {
    totpAuthCodeStr = TotpCodeToString(totp_auth_code);
  }
  return result;
}

TOTP_Result ValidateTotpKey(const StringX& base32Key)
{
  std::vector<uint8_t> keyBytes;
  struct KeyWiper {
    std::vector<uint8_t> &v;
    ~KeyWiper()
    {
      if (!v.empty()) {
        sodium_memzero(v.data(), v.size());
      }
    }
  } wipeKey{keyBytes};
  return DecodeBase32Key(base32Key, keyBytes);
}

TOTP_Result ValidateTotpConfiguration(const CItemData& data,
                                      time_t* pBasisTimeNow, double* pRatioExpired)
{
  uint32_t totp_auth_code = TOTP_INVALID_AUTH_CODE;
  const TOTP_Result result = GetNextTotpAuthCode(data, totp_auth_code,
                                                 pBasisTimeNow, pRatioExpired);
  sodium_memzero(&totp_auth_code, sizeof(totp_auth_code));
  return result;
}

bool IsOtpAuthUri(const StringX& text) noexcept
{
  size_t start = 0;
  while (start < text.size() && IsAsciiWhitespace(text[start])) {
    ++start;
  }
  if (start >= text.size()) {
    return false;
  }
  constexpr wchar_t kScheme[] = L"otpauth://";
  for (size_t i = 0; kScheme[i] != L'\0'; ++i) {
    if (start + i >= text.size()) {
      return false;
    }
    wchar_t c = text[start + i];
    if (c >= L'A' && c <= L'Z') {
      c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    if (c != kScheme[i]) {
      return false;
    }
  }
  return true;
}

TOTP_Result ExtractSecretFromOtpAuthUri(const StringX& uri, StringX& secretOut)
{
  secretOut.clear();
  const StringX trimmed = TrimWhitespace(uri);
  if (!StartsWithAsciiIgnoreCase(trimmed, L"otpauth://totp/")) {
    return InvalidTotpConfiguration;
  }

  const size_t qPos = trimmed.find(L'?');
  if (qPos == StringX::npos || qPos + 1 >= trimmed.size()) {
    return TotpKeyNotFound;
  }

  size_t queryEnd = trimmed.find(L'#', qPos + 1);
  if (queryEnd == StringX::npos) {
    queryEnd = trimmed.size();
  }

  StringX secretCandidate;
  size_t pos = qPos + 1;
  while (pos < queryEnd) {
    size_t amp = trimmed.find(L'&', pos);
    if (amp == StringX::npos || amp > queryEnd) {
      amp = queryEnd;
    }
    if (amp > pos) {
      const StringX pair = trimmed.substr(pos, amp - pos);
      const size_t eq = pair.find(L'=');
      if (eq != StringX::npos) {
        const StringX rawKey = pair.substr(0, eq);
        const StringX rawVal = pair.substr(eq + 1);
        StringX decodedKey;
        StringX decodedVal;
        if (!PercentDecodeAscii(rawKey, decodedKey) ||
            !PercentDecodeAscii(rawVal, decodedVal)) {
          return InvalidTotpConfiguration;
        }
        if (EqualsAsciiIgnoreCase(decodedKey, L"secret")) {
          secretCandidate = decodedVal;
        } else if (EqualsAsciiIgnoreCase(decodedKey, L"algorithm")) {
          if (!EqualsAsciiIgnoreCase(decodedVal, L"SHA1")) {
            return InvalidTotpConfiguration;
          }
        } else if (EqualsAsciiIgnoreCase(decodedKey, L"digits")) {
          if (decodedVal != L"6") {
            return InvalidTotpConfiguration;
          }
        } else if (EqualsAsciiIgnoreCase(decodedKey, L"period")) {
          if (decodedVal != L"30") {
            return InvalidTotpConfiguration;
          }
        }
      }
    }
    pos = amp + 1;
  }

  if (secretCandidate.empty()) {
    return TotpKeyNotFound;
  }

  const TOTP_Result rc = ValidateTotpKey(secretCandidate);
  if (rc != Success) {
    return rc;
  }

  secretOut = NormalizeBase32Secret(secretCandidate);
  return Success;
}

TOTP_Result BuildOtpAuthUri(const StringX& base32Key,
                            const StringX& title,
                            const StringX& user,
                            StringX& uriOut)
{
  uriOut.clear();
  const TOTP_Result rc = ValidateTotpKey(base32Key);
  if (rc != Success) {
    return rc;
  }

  const StringX normalizedSecret = NormalizeBase32Secret(base32Key);
  const StringX encTitle = PercentEncodeUtf8(title);
  const StringX encUser = PercentEncodeUtf8(user);

  StringX label;
  if (!encTitle.empty() && !encUser.empty()) {
    label = encTitle + L":" + encUser;
  } else if (!encTitle.empty()) {
    label = encTitle;
  } else if (!encUser.empty()) {
    label = encUser;
  } else {
    label = L"Lumimaja";
  }

  uriOut = L"otpauth://totp/" + label + L"?secret=" + normalizedSecret;
  if (!encTitle.empty()) {
    uriOut += L"&issuer=" + encTitle;
  }
  uriOut += L"&algorithm=SHA1&digits=6&period=30";
  return Success;
}

TOTP_Result BuildOtpAuthUri(const CItemData& data, StringX& uriOut)
{
  return BuildOtpAuthUri(data.GetTwoFactorKey(), data.GetTitle(), data.GetUser(), uriOut);
}

} // namespace PWSTotp
