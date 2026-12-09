/*
 * TOTP-SHA1 (RFC 6238 / RFC 4226 / RFC 4648 Base32), CItemData persistence,
 * and AutoType \2 expansion tests.
 */

#include <sodium.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "Command.h"
#include "ItemData.h"
#include "PWSAuxParse.h"
#include "PWScore.h"
#include "Report.h"
#include "TotpCore.h"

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
    m_path = fs::temp_directory_path() / (std::string("lumimaja_totp_test_") + hex);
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

StringX PathToStringX(const fs::path &p)
{
  const std::wstring w = p.wstring();
  return StringX(w.c_str(), w.size());
}

bool IsSixDigits(const StringX &s)
{
  if (s.size() != 6) {
    return false;
  }
  for (wchar_t ch : s) {
    if (ch < L'0' || ch > L'9') {
      return false;
    }
  }
  return true;
}

void TestPasswordSafeVectors()
{
  std::cout << "[1/6] PasswordSafe TOTP-SHA1 vectors...\n";

  struct Vector {
    const wchar_t *key;
    time_t ts;
    uint32_t expectedCode;
    const wchar_t *expectedStr;
  };

  const Vector vectors[] = {
      {L"y7p2mq33tdqbddp33cbvgquclcihdq27", 1696145833, 643493u, L"643493"},
      {L"y7p2mq33tdqbddp33cbvgquclcihdq27", 1696145913, 802888u, L"802888"},
      {L"ODAVH3CHB2ZBAVON", 1696146173, 77912u, L"077912"},
      {L"ODAVH3CHB2ZBAVON", 1696146302, 988442u, L"988442"},
      {L"YRUTW6JLVKRXEC7ZA7QMPXCGBSOO6HHT", 1696145984, 174075u, L"174075"},
      {L"YRUTW6JLVKRXEC7ZA7QMPXCGBSOO6HHT", 1696146044, 597507u, L"597507"},
  };

  for (const auto &v : vectors) {
    uint32_t code = PWSTotp::TOTP_INVALID_AUTH_CODE;
    const PWSTotp::TOTP_Result rc =
        PWSTotp::GenerateTotpCodeAtTime(StringX(v.key), v.ts, code);
    EXPECT(rc == PWSTotp::Success);
    EXPECT(code == v.expectedCode);
    EXPECT(PWSTotp::TotpCodeToString(code) == StringX(v.expectedStr));
  }
}

void TestRfc6238Vectors()
{
  std::cout << "[2/6] RFC 6238 Appendix B SHA-1 test vectors...\n";

  // ASCII "12345678901234567890" encoded in RFC 4648 Base32:
  const StringX rfcKey(L"GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ");

  struct Vector {
    time_t ts;
    uint32_t expected6Digit;
    const wchar_t *expectedStr;
  };

  // Official RFC 6238 Appendix B SHA-1 8-digit outputs modulo 10^6:
  // 94287082, 07081804, 14050471, 89005924, 69279037, 65353130
  const Vector vectors[] = {
      {59, 287082u, L"287082"},
      {1111111109, 81804u, L"081804"},
      {1111111111, 50471u, L"050471"},
      {1234567890, 5924u, L"005924"},
      {2000000000, 279037u, L"279037"},
      {static_cast<time_t>(20000000000LL), 353130u, L"353130"},
  };

  for (const auto &v : vectors) {
    uint32_t code = PWSTotp::TOTP_INVALID_AUTH_CODE;
    const PWSTotp::TOTP_Result rc =
        PWSTotp::GenerateTotpCodeAtTime(rfcKey, v.ts, code);
    EXPECT(rc == PWSTotp::Success);
    EXPECT(code == v.expected6Digit);
    EXPECT(PWSTotp::TotpCodeToString(code) == StringX(v.expectedStr));
  }
}

void TestBase32EdgeCases()
{
  std::cout << "[3/6] Base32 normalization, padding, and error handling...\n";

  // Whitespace, dashes, mixed case, and trailing newline (like oathtool @file)
  uint32_t c1 = 0;
  uint32_t c2 = 0;
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(
             StringX(L"  odav-h3ch b2zb-avon \r\n"), 1696146173, c1) ==
         PWSTotp::Success);
  EXPECT(c1 == 77912u);

  // Explicit '=' padding for keys whose byte length is not a multiple of 5
  // "foo" -> "MZXW6===" (5 symbols + 3 '=')
  // "foobar" -> "MZXW6YTBOI======" (10 symbols + 6 '=')
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(StringX(L"MZXW6==="), 59, c1) ==
         PWSTotp::Success);
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(StringX(L"MZXW6"), 59, c2) ==
         PWSTotp::Success);
  EXPECT(c1 == c2);

  EXPECT(PWSTotp::GenerateTotpCodeAtTime(StringX(L"MZXW6YTBOI======"), 59, c1) ==
         PWSTotp::Success);
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(StringX(L"MZXW6YTBOI"), 59, c2) ==
         PWSTotp::Success);
  EXPECT(c1 == c2);

  // Empty and separator-only keys
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"")) == PWSTotp::TotpKeyNotFound);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"   - \t\r\n ")) ==
         PWSTotp::TotpKeyNotFound);

  // Invalid characters (0, 1, 8, 9, symbols, non-ASCII)
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAVH3CH02ZBAVON")) ==
         PWSTotp::InvalidCharactersInKey);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAVH3CH12ZBAVON")) ==
         PWSTotp::InvalidCharactersInKey);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAVH3CH82ZBAVON")) ==
         PWSTotp::InvalidCharactersInKey);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAVH3CH92ZBAVON")) ==
         PWSTotp::InvalidCharactersInKey);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAVH3CH$2ZBAVON")) ==
         PWSTotp::InvalidCharactersInKey);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"ODAV\u00e4AVON")) ==
         PWSTotp::InvalidCharactersInKey);

  // Malformed Base32 structure / padding / unused bits
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"========")) ==
         PWSTotp::KeyBase32DecodingFailure);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"JBSW=3DP")) ==
         PWSTotp::KeyBase32DecodingFailure);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"MZXW6==")) ==
         PWSTotp::KeyBase32DecodingFailure);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"A")) ==
         PWSTotp::KeyBase32DecodingFailure);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"AAA")) ==
         PWSTotp::KeyBase32DecodingFailure);
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"AAAAAA")) ==
         PWSTotp::KeyBase32DecodingFailure);
  // Non-zero trailing unused bits: "AB" -> 00000 00001 -> low 2 bits are 01 != 0
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"AB")) ==
         PWSTotp::KeyBase32DecodingFailure);
  // Valid 2-symbol key with zero trailing bits: "AE" -> 00000 00100 -> low 2 bits 00
  EXPECT(PWSTotp::ValidateTotpKey(StringX(L"AE")) == PWSTotp::Success);

  // Negative timestamp rejected
  uint32_t badCode = 123456u;
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(
             StringX(L"ODAVH3CHB2ZBAVON"), static_cast<time_t>(-1), badCode) ==
         PWSTotp::InvalidTotpConfiguration);
  EXPECT(badCode == PWSTotp::TOTP_INVALID_AUTH_CODE);

  // Error strings are non-empty for every enum value
  EXPECT(!PWSTotp::GetTotpErrorString(PWSTotp::Success).empty());
  EXPECT(!PWSTotp::GetTotpErrorString(PWSTotp::InvalidTotpConfiguration).empty());
  EXPECT(!PWSTotp::GetTotpErrorString(PWSTotp::TotpKeyNotFound).empty());
  EXPECT(!PWSTotp::GetTotpErrorString(PWSTotp::InvalidCharactersInKey).empty());
  EXPECT(!PWSTotp::GetTotpErrorString(PWSTotp::KeyBase32DecodingFailure).empty());
}

void TestItemDataLiveTotp()
{
  std::cout << "[4/6] CItemData live TOTP generation and interval math...\n";

  CItemData item;
  item.CreateUUID();
  item.SetTitle(StringX(L"GitHub"));
  item.SetUser(StringX(L"octocat"));
  item.SetPassword(StringX(L"s3cr3t"));

  EXPECT(!item.IsTwoFactorKeySet());
  EXPECT(item.IsTwoFactorKeyEmpty());
  EXPECT(item.GetTotpAuthCode().empty());
  EXPECT(PWSTotp::ValidateTotpConfiguration(item) == PWSTotp::TotpKeyNotFound);

  item.SetTwoFactorKey(StringX(L"GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"));
  EXPECT(item.IsTwoFactorKeySet());
  EXPECT(!item.IsTwoFactorKeyEmpty());
  EXPECT(item.GetTwoFactorKey() == StringX(L"GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"));

  time_t basisTime = 0;
  double ratio = -1.0;
  EXPECT(PWSTotp::ValidateTotpConfiguration(item, &basisTime, &ratio) ==
         PWSTotp::Success);
  EXPECT(basisTime > 0);
  EXPECT(ratio >= 0.0 && ratio < 1.0);

  StringX codeStr;
  time_t codeTime = 0;
  EXPECT(PWSTotp::GetNextTotpAuthCodeString(item, codeStr, &codeTime, &ratio) ==
         PWSTotp::Success);
  EXPECT(IsSixDigits(codeStr));

  // Verify consistency with GenerateTotpCodeAtTime at the exact same timestamp
  uint32_t expectedNum = 0;
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(item.GetTwoFactorKey(), codeTime, expectedNum) ==
         PWSTotp::Success);
  EXPECT(codeStr == PWSTotp::TotpCodeToString(expectedNum));

  // Convenience wrapper on CItemData
  EXPECT(IsSixDigits(item.GetTotpAuthCode()));
}

void TestDatabasePersistenceRoundTrip()
{
  std::cout << "[5/6] .lumi3 database persistence round-trip for TWOFACTORKEY...\n";

  TempDir tmp;
  const StringX dbPath = PathToStringX(tmp.path() / "totp_roundtrip.lumi3");
  const StringX pass(L"TestPassphrase!42");
  const StringX secret(L"JBSWY3DPEHPK3PXP");

  // Create and save DB with fast Argon2 parameters
  {
    PWScore core;
    core.NewFile(pass);
    core.SetCurFile(dbPath);
    core.SetHashPasses(3);
    core.SetHashMemKiB(8 * 1024);

    CItemData item;
    item.CreateUUID();
    item.SetTitle(StringX(L"GitHub"));
    item.SetUser(StringX(L"alice"));
    item.SetPassword(StringX(L"hunter2"));
    item.SetTwoFactorKey(secret);
    core.Execute(AddEntryCommand::Create(&core, item));

    const int rc = core.WriteCurFile();
    EXPECT(rc == PWScore::SUCCESS);
  }

  // Reload from disk and verify TWOFACTORKEY survived encrypted round-trip
  {
    PWScore core;
    const int rc = core.ReadFile(dbPath, pass);
    EXPECT(rc == PWScore::SUCCESS);
    EXPECT(core.GetNumEntries() == 1);

    auto it = core.GetEntryIter();
    EXPECT(it != core.GetEntryEndIter());
    if (it != core.GetEntryEndIter()) {
      const CItemData &loaded = it->second;
      EXPECT(loaded.GetTitle() == StringX(L"GitHub"));
      EXPECT(loaded.IsTwoFactorKeySet());
      EXPECT(loaded.GetTwoFactorKey() == secret);
      EXPECT(IsSixDigits(loaded.GetTotpAuthCode()));

      // Clearing the key and re-saving removes it cleanly
      CItemData updated = loaded;
      updated.SetTwoFactorKey(StringX(L""));
      EXPECT(!updated.IsTwoFactorKeySet());
      core.Execute(EditEntryCommand::Create(&core, loaded, updated));
      EXPECT(core.WriteFile(dbPath) == PWScore::SUCCESS);
    }
  }

  // Verify cleared key persists as unset
  {
    PWScore core;
    EXPECT(core.ReadFile(dbPath, pass) == PWScore::SUCCESS);
    EXPECT(core.GetNumEntries() == 1);
    auto it = core.GetEntryIter();
    if (it != core.GetEntryEndIter()) {
      EXPECT(!it->second.IsTwoFactorKeySet());
      EXPECT(it->second.GetTwoFactorKey().empty());
      EXPECT(it->second.GetTotpAuthCode().empty());
    }
  }
}

void TestAutoTypeExpansion()
{
  std::cout << "[6/6] AutoType \\2 placeholder expansion...\n";

  // Direct overload with explicit sx_totp
  {
    std::vector<size_t> offsets;
    const StringX expanded = PWSAuxParse::GetAutoTypeString(
        StringX(L"\\u\\t\\p\\t\\2\\n"),
        StringX(L"Group"),
        StringX(L"Title"),
        StringX(L"alice"),
        StringX(L"pw123"),
        StringX(L""),
        StringX(L""),
        StringX(L""),
        offsets,
        StringX(L"077912"));
    EXPECT(expanded == StringX(L"alice\tpw123\t077912\r"));
  }

  // CItemData + PWScore overload (normal entry)
  {
    PWScore core;
    core.NewFile(StringX(L"pw"));

    CItemData base;
    base.CreateUUID();
    base.SetTitle(StringX(L"Base"));
    base.SetUser(StringX(L"bob"));
    base.SetPassword(StringX(L"secret"));
    base.SetTwoFactorKey(StringX(L"ODAVH3CHB2ZBAVON"));
    base.SetAutoType(StringX(L"\\u:\\2"));
    core.Execute(AddEntryCommand::Create(&core, base));

    std::vector<size_t> offsets;
    const StringX expanded = PWSAuxParse::GetAutoTypeString(base, core, offsets);
    EXPECT(expanded.size() == 10); // "bob:" (4) + 6 digits
    EXPECT(expanded.substr(0, 4) == StringX(L"bob:"));
    EXPECT(IsSixDigits(expanded.substr(4)));

    // Verify shortcut uses its own username and inherits base entry's AutoType & TOTP key
    CItemData sc;
    sc.CreateUUID();
    sc.SetTitle(StringX(L"Shortcut"));
    sc.SetUser(StringX(L"scuser"));
    sc.SetShortcut();
    sc.SetPassword(StringX(L"[Shortcut]"));
    core.Execute(AddEntryCommand::Create(&core, sc, base.GetUUID()));

    offsets.clear();
    const StringX scExpanded = PWSAuxParse::GetAutoTypeString(sc, core, offsets);
    EXPECT(scExpanded.size() == 13); // "scuser:" (7) + 6 digits
    EXPECT(scExpanded.substr(0, 7) == StringX(L"scuser:"));
    EXPECT(IsSixDigits(scExpanded.substr(7)));
  }
}

void TestOtpAuthUriBuildAndParse()
{
  std::cout << "[7/7] otpauth:// URI building and secret extraction...\n";

  // Build URI with normalized secret, percent-encoded title/user
  StringX uri;
  EXPECT(PWSTotp::BuildOtpAuthUri(
             StringX(L"  odav-h3ch b2zb-avon "),
             StringX(L"GitHub Work"),
             StringX(L"alice+1@example.com"),
             uri) == PWSTotp::Success);
  EXPECT(uri == StringX(L"otpauth://totp/GitHub%20Work:alice%2B1%40example.com"
                        L"?secret=ODAVH3CHB2ZBAVON&issuer=GitHub%20Work"
                        L"&algorithm=SHA1&digits=6&period=30"));

  // Round-trip extract secret from built URI
  EXPECT(PWSTotp::IsOtpAuthUri(uri));
  StringX extracted;
  EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(uri, extracted) == PWSTotp::Success);
  EXPECT(extracted == StringX(L"ODAVH3CHB2ZBAVON"));

  // Extracted secret generates identical TOTP code
  uint32_t code = 0;
  EXPECT(PWSTotp::GenerateTotpCodeAtTime(extracted, 1696146173, code) == PWSTotp::Success);
  EXPECT(code == 77912u);

  // Build from CItemData and fallback label when title/user empty
  {
    CItemData item;
    item.SetTwoFactorKey(StringX(L"MZXW6==="));
    StringX fallbackUri;
    EXPECT(PWSTotp::BuildOtpAuthUri(item, fallbackUri) == PWSTotp::Success);
    EXPECT(fallbackUri == StringX(L"otpauth://totp/Lumimaja?secret=MZXW6&algorithm=SHA1&digits=6&period=30"));
  }

  // Case-insensitive scheme/params, padding, fragment, and leading/trailing whitespace
  {
    StringX s;
    EXPECT(PWSTotp::IsOtpAuthUri(StringX(L"  OTPAUTH://TOTP/Example:bob?SECRET=jbswy3dpehpk3pxp&ALGORITHM=sha1&digits=6&period=30#frag\n")));
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"  OTPAUTH://TOTP/Example:bob?SECRET=jbswy3dpehpk3pxp&ALGORITHM=sha1&digits=6&period=30#frag\n"),
               s) == PWSTotp::Success);
    EXPECT(s == StringX(L"JBSWY3DPEHPK3PXP"));
  }

  // Non-URI plain Base32 is not detected as otpauth://
  EXPECT(!PWSTotp::IsOtpAuthUri(StringX(L"ODAVH3CHB2ZBAVON")));
  EXPECT(!PWSTotp::IsOtpAuthUri(StringX(L"")));

  // Reject unsupported or malformed otpauth:// URIs
  {
    StringX bad;
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://hotp/Test:bob?secret=ODAVH3CHB2ZBAVON&counter=1"), bad) ==
           PWSTotp::InvalidTotpConfiguration);
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://totp/Test:bob?secret=ODAVH3CHB2ZBAVON&algorithm=SHA256"), bad) ==
           PWSTotp::InvalidTotpConfiguration);
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://totp/Test:bob?secret=ODAVH3CHB2ZBAVON&digits=8"), bad) ==
           PWSTotp::InvalidTotpConfiguration);
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://totp/Test:bob?secret=ODAVH3CHB2ZBAVON&period=60"), bad) ==
           PWSTotp::InvalidTotpConfiguration);
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://totp/Test:bob?issuer=Test"), bad) ==
           PWSTotp::TotpKeyNotFound);
    EXPECT(PWSTotp::ExtractSecretFromOtpAuthUri(
               StringX(L"otpauth://totp/Test:bob?secret=INVALID0189"), bad) ==
           PWSTotp::InvalidCharactersInKey);
  }
}

void TestPlaintextAndXmlRoundTrip()
{
  std::cout << "[8/8] Plain Text and XML export/import round-trip for TWOFACTORKEY...\n";

  TempDir tmp;
  const StringX secret(L"ODAVH3CHB2ZBAVON");
  const fs::path txtPath = tmp.path() / "totp_export.txt";
  const fs::path xmlPath = tmp.path() / "totp_export.xml";

  // Build source DB with a TOTP entry
  PWScore srcCore;
  srcCore.NewFile(StringX(L"MasterPass!123"));
  {
    CItemData item;
    item.CreateUUID();
    item.SetGroup(StringX(L"Work"));
    item.SetTitle(StringX(L"GitHub"));
    item.SetUser(StringX(L"octocat"));
    item.SetPassword(StringX(L"s3cr3t-pw"));
    item.SetEmail(StringX(L"octocat@example.com"));
    item.SetTwoFactorKey(secret);
    item.SetNotes(StringX(L"Backup notes"));
    srcCore.Execute(AddEntryCommand::Create(&srcCore, item));
  }

  CItemData::FieldBits allFields;
  allFields.set();

  // 1) Plain Text Export -> Import
  {
    int numExported = 0;
    const int wrc = srcCore.WritePlaintextFile(
        PathToStringX(txtPath), allFields, stringT(), 0, 0, L'\u00bb', numExported);
    EXPECT(wrc == PWScore::SUCCESS);
    EXPECT(numExported == 1);

    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!123"));
    stringT strErrors;
    int numImported = 0, numSkipped = 0, numPWHErrors = 0, numRenamed = 0, numNoPolicy = 0;
    CReport rpt;
    Command *pcmd = nullptr;
    const int irc = dstCore.ImportPlaintextFile(
        StringX(), PathToStringX(txtPath), L'\t', L'\u00bb', false,
        strErrors, numImported, numSkipped, numPWHErrors, numRenamed, numNoPolicy,
        rpt, pcmd);
    if (irc != PWScore::SUCCESS) {
      std::wcerr << L"Plaintext import irc=" << irc << L" err=" << strErrors
                 << L" numSkipped=" << numSkipped << L"\n";
    }
    EXPECT(irc == PWScore::SUCCESS);
    EXPECT(numImported == 1);
    EXPECT(pcmd != nullptr);
    if (pcmd != nullptr) {
      dstCore.Execute(pcmd);
    }
    EXPECT(dstCore.GetNumEntries() == 1);
    auto it = dstCore.GetEntryIter();
    if (it != dstCore.GetEntryEndIter()) {
      EXPECT(it->second.GetTitle() == StringX(L"GitHub"));
      EXPECT(it->second.IsTwoFactorKeySet());
      EXPECT(it->second.GetTwoFactorKey() == secret);
      EXPECT(IsSixDigits(it->second.GetTotpAuthCode()));
    }
  }

  // 2) Legacy Plain Text Import (without Two Factor Key column) still works
  {
    const fs::path legacyTxt = tmp.path() / "legacy.txt";
    {
      std::ofstream out(legacyTxt, std::ios::binary);
      out << "Group/Title\tUsername\tPassword\tNotes\n";
      out << "LegacyEntry\talice\tpass123\t\"hello\"\n";
    }
    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!123"));
    stringT strErrors;
    int numImported = 0, numSkipped = 0, numPWHErrors = 0, numRenamed = 0, numNoPolicy = 0;
    CReport rpt;
    Command *pcmd = nullptr;
    const int irc = dstCore.ImportPlaintextFile(
        StringX(), PathToStringX(legacyTxt), L'\t', L'\u00bb', false,
        strErrors, numImported, numSkipped, numPWHErrors, numRenamed, numNoPolicy,
        rpt, pcmd);
    EXPECT(irc == PWScore::SUCCESS);
    EXPECT(numImported == 1);
    if (pcmd != nullptr) {
      dstCore.Execute(pcmd);
    }
    EXPECT(dstCore.GetNumEntries() == 1);
    auto it = dstCore.GetEntryIter();
    if (it != dstCore.GetEntryEndIter()) {
      EXPECT(!it->second.IsTwoFactorKeySet());
    }
  }

  // 3) XML Export -> Import with full XSD schema validation
  {
    int numExported = 0;
    CReport exportRpt;
    const int wrc = srcCore.WriteXMLFile(
        PathToStringX(xmlPath), allFields, stringT(), 0, 0, L'\u00bb', numExported,
        nullptr, false, &exportRpt);
    EXPECT(wrc == PWScore::SUCCESS);
    EXPECT(numExported == 1);

    // Verify <twofactorkey> element is present in exported XML (plain or CDATA)
    {
      std::ifstream in(xmlPath);
      const std::string xmlContent((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
      EXPECT(xmlContent.find("<twofactorkey>") != std::string::npos);
      EXPECT(xmlContent.find("ODAVH3CHB2ZBAVON") != std::string::npos);
      EXPECT(xmlContent.find("</twofactorkey>") != std::string::npos);
    }

    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!123"));
    stringT strXMLErrors, strSkippedList, strPWHErrorList, strRenameList;
    int numValidated = 0, numImported = 0, numSkipped = 0;
    int numPWHErrors = 0, numRenamed = 0, numNoPolicy = 0;
    int numRenamedPolicies = 0, numShortcutsRemoved = 0;
    CReport rpt;
    Command *pcmd = nullptr;
    const fs::path xsdPath(LUMIMAJA_XSD_PATH);
    const int irc = dstCore.ImportXMLFile(
        stringT(), xmlPath.wstring(), xsdPath.wstring(), false,
        strXMLErrors, strSkippedList, strPWHErrorList, strRenameList,
        numValidated, numImported, numSkipped, numPWHErrors, numRenamed,
        numNoPolicy, numRenamedPolicies, numShortcutsRemoved,
        rpt, pcmd);
    if (irc != PWScore::SUCCESS) {
      std::wcerr << L"XML import error: " << strXMLErrors << L"\n";
    }
    EXPECT(irc == PWScore::SUCCESS);
    EXPECT(numValidated == 1);
    EXPECT(numImported == 1);
    EXPECT(pcmd != nullptr);
    if (pcmd != nullptr) {
      dstCore.Execute(pcmd);
    }
    EXPECT(dstCore.GetNumEntries() == 1);
    auto it = dstCore.GetEntryIter();
    if (it != dstCore.GetEntryEndIter()) {
      EXPECT(it->second.GetTitle() == StringX(L"GitHub"));
      EXPECT(it->second.IsTwoFactorKeySet());
      EXPECT(it->second.GetTwoFactorKey() == secret);
      EXPECT(IsSixDigits(it->second.GetTotpAuthCode()));
    }
  }
}

} // namespace

int main()
{
  try {
    if (sodium_init() < 0) {
      std::cerr << "FATAL: sodium_init() failed\n";
      return 1;
    }

    TestPasswordSafeVectors();
    TestRfc6238Vectors();
    TestBase32EdgeCases();
    TestItemDataLiveTotp();
    TestDatabasePersistenceRoundTrip();
    TestAutoTypeExpansion();
    TestOtpAuthUriBuildAndParse();
    TestPlaintextAndXmlRoundTrip();

    if (g_failures == 0) {
      std::cout << "ALL TOTP TESTS PASSED.\n";
      return 0;
    }
    std::cerr << g_failures << " TOTP test assertion(s) FAILED.\n";
    return 1;
  } catch (const std::exception &e) {
    std::cerr << "FATAL: unhandled exception in totp_tests: " << e.what() << "\n";
    return 1;
  } catch (...) {
    std::cerr << "FATAL: unhandled unknown exception in totp_tests\n";
    return 1;
  }
}
