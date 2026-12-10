/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include <sodium.h>

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "core/Command.h"
#include "core/ItemData.h"
#include "core/PWCharPool.h"
#include "core/PWPolicy.h"
#include "core/PWScore.h"
#include "core/PWSprefs.h"
#include "core/PWSfileV3.h"

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

#define EXPECT(cond)                                                           \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond      \
                << "\n";                                                       \
      ++g_failures;                                                            \
    }                                                                          \
  } while (false)

StringX PathToStringX(const fs::path &p)
{
  const std::wstring ws = p.wstring();
  return StringX(ws.c_str());
}

class TempDir {
public:
  TempDir()
  {
    uint32_t rnd = randombytes_random();
    m_path = fs::temp_directory_path() /
             ("lumimaja_policy_test_" + std::to_string(rnd));
    fs::create_directories(m_path);
  }
  ~TempDir()
  {
    std::error_code ec;
    fs::remove_all(m_path, ec);
  }
  const fs::path &path() const { return m_path; }

private:
  fs::path m_path;
};

struct TableRow {
  int row;
  stringT name;
  stringT value;
};

void CollectTableRow(int row, const stringT &name, const stringT &value,
                     void *table)
{
  auto *rows = static_cast<std::vector<TableRow> *>(table);
  rows->push_back({row, name, value});
}

void TestPolicySerializationAndTable()
{
  std::cout << "[1/4] PWPolicy serialization, validation, and Policy2Table...\n";

  PWPolicy pol;
  pol.flags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
              PWPolicy::UseDigits | PWPolicy::UseSymbols;
  pol.length = 24;
  pol.symbols = StringX(L"!@#$");

  const StringX encoded(pol);
  EXPECT(encoded.length() == 7);

  PWPolicy decoded(encoded);
  EXPECT(decoded.flags == pol.flags);
  EXPECT(decoded.length == pol.length);

  // Malformed encodings must produce an empty policy
  const PWPolicy emptyPol;
  EXPECT(PWPolicy(StringX(L"")) == emptyPol);
  EXPECT(PWPolicy(StringX(L"0000010")) == emptyPol); // zero flags
  EXPECT(PWPolicy(StringX(L"8000000")) == emptyPol); // zero length
  EXPECT(PWPolicy(StringX(L"8000401")) == emptyPol); // length 1025 > 1024
  EXPECT(PWPolicy(StringX(L"ZZZZ010")) == emptyPol); // non-hex

  // Policy2Table should report symbol set when UseSymbols is enabled
  std::vector<TableRow> rows;
  pol.Policy2Table(CollectTableRow, &rows);
  EXPECT(rows.size() == 6);
  bool foundCustomSymbols = false;
  for (const auto &r : rows) {
    if (r.value.find(L"!@#$") != stringT::npos) {
      foundCustomSymbols = true;
    }
  }
  EXPECT(foundCustomSymbols);

  // When UseSymbols is cleared, symbol set should not appear
  pol.flags &= ~PWPolicy::UseSymbols;
  rows.clear();
  pol.Policy2Table(CollectTableRow, &rows);
  EXPECT(rows.size() == 6);
  bool foundCustomSymbolsAfterDisable = false;
  for (const auto &r : rows) {
    if (r.value.find(L"!@#$") != stringT::npos) {
      foundCustomSymbolsAfterDisable = true;
    }
  }
  EXPECT(!foundCustomSymbolsAfterDisable);
}

void TestPasswordGenerationEdgeCases()
{
  std::cout << "[2/4] PWPolicy::MakeRandomPassword & CPasswordCharPool edge cases...\n";

  // Standard random password with custom symbols
  PWPolicy strong;
  strong.flags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                 PWPolicy::UseDigits | PWPolicy::UseSymbols;
  strong.length = 20;
  strong.symbols = StringX(L"%^&*");
  const StringX pw = strong.MakeRandomPassword();
  EXPECT(pw.length() == 20);

  // Pronounceable passwords including short lengths (must not OOB write)
  for (uint32 len : {1u, 2u, 3u, 12u}) {
    PWPolicy pron;
    pron.flags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                 PWPolicy::MakePronounceable;
    pron.length = len;
    const StringX ppw = pron.MakeRandomPassword();
    EXPECT(!ppw.empty());
    EXPECT(ppw.length() <= len);
  }

  // Invalid policies must fail gracefully with empty string
  PWPolicy zeroLen;
  zeroLen.flags = PWPolicy::UseLowercase;
  zeroLen.length = 0;
  EXPECT(zeroLen.MakeRandomPassword().empty());

  PWPolicy pronOnly;
  pronOnly.flags = PWPolicy::MakePronounceable;
  pronOnly.length = 12;
  EXPECT(pronOnly.MakeRandomPassword().empty());

  // GetStandardSymbols must return non-empty built-in symbol set
  EXPECT(!CPasswordCharPool::GetStandardSymbols().empty());
}

void TestNamedPoliciesAndUseCount()
{
  std::cout << "[3/4] PWScore named policy lookup, commands, and usecount...\n";

  PWScore core;
  core.NewFile(StringX(L"TestMasterPass!123"));

  // Empty policy name returns false cleanly
  PWPolicy fetched;
  EXPECT(!core.GetPolicyFromName(StringX(L""), fetched));
  EXPECT(core.GetPolicyFromName(StringX(L"Default Policy"), fetched));

  PWPolicy banking;
  banking.flags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                  PWPolicy::UseDigits;
  banking.length = 16;

  PWPolicy wifi;
  wifi.flags = PWPolicy::UseLowercase | PWPolicy::UseDigits | PWPolicy::UseSymbols;
  wifi.length = 24;
  wifi.symbols = StringX(L"-_!@");

  PSWDPolicyMap polMap;
  polMap[StringX(L"Banking")] = banking;
  polMap[StringX(L"WiFi")] = wifi;

  core.Execute(DBPolicyNamesCommand::Create(&core, polMap,
                                            DBPolicyNamesCommand::NP_REPLACEALL));
  EXPECT(core.GetPasswordPolicies().size() == 2);
  EXPECT(core.GetPolicyFromName(StringX(L"Banking"), fetched));
  EXPECT(fetched == banking);

  // Add a normal entry using Banking
  CItemData entry;
  entry.CreateUUID();
  entry.SetGroup(StringX(L"Finance"));
  entry.SetTitle(StringX(L"Main Bank"));
  entry.SetUser(StringX(L"alice"));
  entry.SetPassword(StringX(L"SecretPass123!"));
  entry.SetPolicyName(StringX(L"Banking"));
  core.Execute(AddEntryCommand::Create(&core, entry));

  EXPECT(core.GetPasswordPolicies().at(StringX(L"Banking")).usecount == 1);
  EXPECT(core.GetPasswordPolicies().at(StringX(L"WiFi")).usecount == 0);

  // Edit entry to become a shortcut base and switch policy to WiFi
  CItemData edited = entry;
  edited.SetShortcutBase();
  edited.SetPolicyName(StringX(L"WiFi"));
  core.Execute(EditEntryCommand::Create(&core, entry, edited));

  EXPECT(core.GetPasswordPolicies().at(StringX(L"Banking")).usecount == 0);
  EXPECT(core.GetPasswordPolicies().at(StringX(L"WiFi")).usecount == 1);

  // Delete the base entry and verify usecount decrements to 0
  core.Execute(DeleteEntryCommand::Create(&core, edited));
  EXPECT(core.GetPasswordPolicies().at(StringX(L"WiFi")).usecount == 0);

  // Undo delete restores usecount to 1
  core.Undo();
  EXPECT(core.GetPasswordPolicies().at(StringX(L"WiFi")).usecount == 1);
}

void TestV3PolicyPersistenceRoundTrip()
{
  std::cout << "[4/4] PWSfileV3 named & specific policy persistence round-trip...\n";

  TempDir tmp;
  const StringX dbPath = PathToStringX(tmp.path() / "policies.psafe3");
  const StringX passkey(L"PolicyRoundTripPass!42");

  PWPolicy namedCustom;
  namedCustom.flags = PWPolicy::UseLowercase | PWPolicy::UseUppercase |
                      PWPolicy::UseDigits | PWPolicy::UseSymbols;
  namedCustom.length = 22;
  namedCustom.symbols = StringX(L"!@#%^&*");

  PWPolicy namedDefaultSym;
  namedDefaultSym.flags = PWPolicy::UseLowercase | PWPolicy::UseDigits;
  namedDefaultSym.length = 14;

  PWPolicy entrySpecific;
  entrySpecific.flags = PWPolicy::UseUppercase | PWPolicy::UseDigits |
                        PWPolicy::UseSymbols;
  entrySpecific.length = 18;
  entrySpecific.symbols = StringX(L"+-=_");

  {
    PWScore writer;
    writer.NewFile(passkey);
    writer.SetCurFile(dbPath);

    PSWDPolicyMap polMap;
    polMap[StringX(L"Corporate")] = namedCustom;
    polMap[StringX(L"PinStyle")] = namedDefaultSym;
    writer.Execute(DBPolicyNamesCommand::Create(
        &writer, polMap, DBPolicyNamesCommand::NP_REPLACEALL));

    CItemData e1;
    e1.CreateUUID();
    e1.SetGroup(StringX(L"Work"));
    e1.SetTitle(StringX(L"VPN"));
    e1.SetUser(StringX(L"bob"));
    e1.SetPassword(StringX(L"VpnSecret123!"));
    e1.SetPolicyName(StringX(L"Corporate"));
    writer.Execute(AddEntryCommand::Create(&writer, e1));

    CItemData e2;
    e2.CreateUUID();
    e2.SetGroup(StringX(L"Work"));
    e2.SetTitle(StringX(L"Router"));
    e2.SetUser(StringX(L"admin"));
    e2.SetPassword(StringX(L"RouterSecret456!"));
    e2.SetPWPolicy(entrySpecific);
    e2.SetSymbols(entrySpecific.symbols);
    writer.Execute(AddEntryCommand::Create(&writer, e2));

    const int rc = writer.WriteCurFile();
    EXPECT(rc == PWScore::SUCCESS);
  }

  {
    PWScore reader;
    const int rc = reader.ReadFile(dbPath, passkey);
    EXPECT(rc == PWScore::SUCCESS);

    const PSWDPolicyMap &loadedMap = reader.GetPasswordPolicies();
    EXPECT(loadedMap.size() == 2);

    auto corpIt = loadedMap.find(StringX(L"Corporate"));
    EXPECT(corpIt != loadedMap.end());
    if (corpIt != loadedMap.end()) {
      EXPECT(corpIt->second == namedCustom);
      EXPECT(corpIt->second.usecount == 1);
    }

    auto pinIt = loadedMap.find(StringX(L"PinStyle"));
    EXPECT(pinIt != loadedMap.end());
    if (pinIt != loadedMap.end()) {
      EXPECT(pinIt->second == namedDefaultSym);
      EXPECT(pinIt->second.usecount == 0);
    }

    bool sawVpn = false;
    bool sawRouter = false;
    for (auto it = reader.GetEntryIter(); it != reader.GetEntryEndIter(); ++it) {
      const CItemData &ci = it->second;
      if (ci.GetTitle() == StringX(L"VPN")) {
        sawVpn = true;
        EXPECT(ci.GetPolicyName() == StringX(L"Corporate"));
        EXPECT(ci.GetPWPolicy().empty());
        EXPECT(ci.GetSymbols().empty());
      } else if (ci.GetTitle() == StringX(L"Router")) {
        sawRouter = true;
        EXPECT(ci.GetPolicyName().empty());
        PWPolicy restored;
        ci.GetPWPolicy(restored);
        restored.symbols = ci.GetSymbols();
        EXPECT(restored == entrySpecific);
      }
    }
    EXPECT(sawVpn);
    EXPECT(sawRouter);
  }
}

} // namespace

int main()
try {
  if (sodium_init() < 0) {
    std::cerr << "Failed to initialize libsodium\n";
    return 1;
  }

  TestPolicySerializationAndTable();
  TestPasswordGenerationEdgeCases();
  TestNamedPoliciesAndUseCount();
  TestV3PolicyPersistenceRoundTrip();

  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
  }
  std::cout << "All policy tests passed.\n";
  return 0;
} catch (const std::exception &ex) {
  std::cerr << "Unhandled exception: " << ex.what() << "\n";
  return 1;
} catch (...) {
  std::cerr << "Unhandled unknown exception\n";
  return 1;
}
