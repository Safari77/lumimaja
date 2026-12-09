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
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "core/Command.h"
#include "core/ItemData.h"
#include "core/PWScore.h"
#include "core/PWSprefs.h"
#include "core/Report.h"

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
             ("lumimaja_pinned_test_" + std::to_string(rnd));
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

void TestPinFlagIndependenceAndConversion()
{
  std::cout << "[1/4] Pin flag independence, serialization, and Note conversion...\n";

  CItemData entry;
  entry.CreateUUID();
  entry.SetGroup(StringX(L"2FA"));
  entry.SetTitle(StringX(L"GitHub"));
  entry.SetUser(StringX(L"octocat"));
  entry.SetPassword(StringX(L"secret-pw"));
  entry.SetTwoFactorKey(StringX(L"ODAVH3CHB2ZBAVON"));
  EXPECT(!entry.IsPinned());
  EXPECT(!entry.IsNote());

  entry.SetPinned(true);
  EXPECT(entry.IsPinned());
  EXPECT(!entry.IsNote());
  EXPECT(entry.GetEntryFlags() == CItemData::EF_PINNED);
  EXPECT(entry.GetEntryFlagsString() == StringX(L"Pinned"));

  // Converting a pinned Entry to Note preserves IsPinned()
  CItemData noteCopy(entry);
  EXPECT(noteCopy.ConvertToNote(false));
  EXPECT(noteCopy.IsNote());
  EXPECT(noteCopy.IsPinned());
  EXPECT(noteCopy.GetEntryFlagsString() == StringX(L"Note,Pinned"));

  // Unpinning leaves Note flag intact
  noteCopy.SetPinned(false);
  EXPECT(noteCopy.IsNote());
  EXPECT(!noteCopy.IsPinned());
  EXPECT(noteCopy.GetEntryFlagsString() == StringX(L"Note"));

  // SerializePlainText / DeSerializePlainText round-trip
  entry.SetNote(true);
  std::vector<char> buf;
  entry.SerializePlainText(buf);
  CItemData restored;
  EXPECT(restored.DeSerializePlainText(buf));
  EXPECT(restored.IsPinned());
  EXPECT(restored.IsNote());
}

void TestV3RoundTripAndUndo()
{
  std::cout << "[2/4] LuM3 V3 (0x030F) pinned round-trip and Undo/Redo...\n";

  TempDir tmp;
  const fs::path dbPath = tmp.path() / "pinned_roundtrip.lumi3";
  const StringX masterPass(L"MasterPass!789");

  {
    PWScore core;
    core.NewFile(masterPass);
    core.SetCurFile(PathToStringX(dbPath));
    core.SetHashPasses(1);
    core.SetHashMemKiB(1024);

    CItemData totpEntry;
    totpEntry.CreateUUID();
    totpEntry.SetGroup(StringX(L"Work"));
    totpEntry.SetTitle(StringX(L"VPN"));
    totpEntry.SetUser(StringX(L"alice"));
    totpEntry.SetPassword(StringX(L"vpn-pass"));
    totpEntry.SetTwoFactorKey(StringX(L"ODAVH3CHB2ZBAVON"));
    totpEntry.SetPinned(true);
    core.Execute(AddEntryCommand::Create(&core, totpEntry));

    CItemData pinnedNote;
    pinnedNote.CreateUUID();
    pinnedNote.SetGroup(StringX(L"Notes"));
    pinnedNote.SetTitle(StringX(L"Recovery"));
    pinnedNote.SetNotes(StringX(L"Emergency instructions"));
    pinnedNote.SetNote(true);
    pinnedNote.SetPinned(true);
    core.Execute(AddEntryCommand::Create(&core, pinnedNote));

    CItemData normalEntry;
    normalEntry.CreateUUID();
    normalEntry.SetTitle(StringX(L"Unpinned"));
    normalEntry.SetPassword(StringX(L"pw123"));
    core.Execute(AddEntryCommand::Create(&core, normalEntry));

    // Toggle pin via EditEntryCommand, verify Undo/Redo
    CItemData unpinnedVpn(totpEntry);
    unpinnedVpn.SetPinned(false);
    core.Execute(EditEntryCommand::Create(&core, totpEntry, unpinnedVpn));
    EXPECT(!core.Find(totpEntry.GetUUID())->second.IsPinned());
    core.Undo();
    EXPECT(core.Find(totpEntry.GetUUID())->second.IsPinned());

    EXPECT(core.WriteCurFile() == PWScore::SUCCESS);
  }

  {
    PWScore loaded;
    CReport rpt;
    EXPECT(loaded.ReadFile(PathToStringX(dbPath), masterPass, true, 0, &rpt) ==
           PWScore::SUCCESS);
    EXPECT(loaded.GetNumEntries() == 3);

    int pinnedCount = 0;
    for (auto it = loaded.GetEntryIter(); it != loaded.GetEntryEndIter(); ++it) {
      if (it->second.GetTitle() == StringX(L"VPN")) {
        EXPECT(it->second.IsPinned());
        EXPECT(!it->second.IsNote());
        EXPECT(it->second.GetTwoFactorKey() == StringX(L"ODAVH3CHB2ZBAVON"));
        ++pinnedCount;
      } else if (it->second.GetTitle() == StringX(L"Recovery")) {
        EXPECT(it->second.IsPinned());
        EXPECT(it->second.IsNote());
        EXPECT(it->second.GetPassword().empty());
        ++pinnedCount;
      } else if (it->second.GetTitle() == StringX(L"Unpinned")) {
        EXPECT(!it->second.IsPinned());
      }
    }
    EXPECT(pinnedCount == 2);
  }
}

void TestPlaintextAndXmlRoundTrip()
{
  std::cout << "[3/4] Plain Text and XML (XSD) round-trip for Pinned entries...\n";

  TempDir tmp;
  const fs::path txtPath = tmp.path() / "pinned_export.txt";
  const fs::path xmlPath = tmp.path() / "pinned_export.xml";

  PWScore srcCore;
  srcCore.NewFile(StringX(L"MasterPass!789"));
  {
    CItemData e1;
    e1.CreateUUID();
    e1.SetGroup(StringX(L"Work"));
    e1.SetTitle(StringX(L"SSO"));
    e1.SetUser(StringX(L"bob"));
    e1.SetPassword(StringX(L"sso-pass"));
    e1.SetTwoFactorKey(StringX(L"ODAVH3CHB2ZBAVON"));
    e1.SetPinned(true);
    srcCore.Execute(AddEntryCommand::Create(&srcCore, e1));

    CItemData e2;
    e2.CreateUUID();
    e2.SetGroup(StringX(L"Notes"));
    e2.SetTitle(StringX(L"Checklist"));
    e2.SetNotes(StringX(L"Daily items"));
    e2.SetNote(true);
    e2.SetPinned(true);
    srcCore.Execute(AddEntryCommand::Create(&srcCore, e2));
  }

  CItemData::FieldBits allFields;
  allFields.set();

  // Plain Text round-trip
  {
    int numExported = 0;
    EXPECT(srcCore.WritePlaintextFile(PathToStringX(txtPath), allFields,
                                      stringT(), 0, 0, L'\u00bb', numExported) ==
           PWScore::SUCCESS);
    EXPECT(numExported == 2);

    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!789"));
    stringT strErrors;
    int numImported = 0, numSkipped = 0, numPWHErrors = 0, numRenamed = 0,
        numNoPolicy = 0;
    CReport rpt;
    Command *pcmd = nullptr;
    EXPECT(dstCore.ImportPlaintextFile(
               StringX(), PathToStringX(txtPath), L'\t', L'\u00bb', false,
               strErrors, numImported, numSkipped, numPWHErrors, numRenamed,
               numNoPolicy, rpt, pcmd) == PWScore::SUCCESS);
    EXPECT(numImported == 2);
    if (pcmd != nullptr) {
      dstCore.Execute(pcmd);
    }
    EXPECT(dstCore.GetNumEntries() == 2);
    for (auto it = dstCore.GetEntryIter(); it != dstCore.GetEntryEndIter(); ++it) {
      EXPECT(it->second.IsPinned());
      if (it->second.GetTitle() == StringX(L"Checklist")) {
        EXPECT(it->second.IsNote());
      } else {
        EXPECT(!it->second.IsNote());
      }
    }
  }

  // XML round-trip with full XSD validation
  {
    int numExported = 0;
    CReport exportRpt;
    EXPECT(srcCore.WriteXMLFile(PathToStringX(xmlPath), allFields, stringT(), 0,
                                0, L'\u00bb', numExported, nullptr, false,
                                &exportRpt) == PWScore::SUCCESS);
    EXPECT(numExported == 2);

    {
      std::ifstream in(xmlPath);
      const std::string xmlContent((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
      EXPECT(xmlContent.find("<pinned>1</pinned>") != std::string::npos);
      EXPECT(xmlContent.find("<note>1</note>") != std::string::npos);
    }

    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!789"));
    stringT strXMLErrors, strSkippedList, strPWHErrorList, strRenameList;
    int numValidated = 0, numImported = 0, numSkipped = 0;
    int numPWHErrors = 0, numRenamed = 0, numNoPolicy = 0;
    int numRenamedPolicies = 0, numShortcutsRemoved = 0;
    CReport rpt;
    Command *pcmd = nullptr;
    const fs::path xsdPath(LUMIMAJA_XSD_PATH);
    const int irc = dstCore.ImportXMLFile(
        stringT(), xmlPath.wstring(), xsdPath.wstring(), false, strXMLErrors,
        strSkippedList, strPWHErrorList, strRenameList, numValidated, numImported,
        numSkipped, numPWHErrors, numRenamed, numNoPolicy, numRenamedPolicies,
        numShortcutsRemoved, rpt, pcmd);
    if (irc != PWScore::SUCCESS) {
      std::wcerr << L"XML import error: " << strXMLErrors << L"\n";
    }
    EXPECT(irc == PWScore::SUCCESS);
    EXPECT(numValidated == 2);
    EXPECT(numImported == 2);
    if (pcmd != nullptr) {
      dstCore.Execute(pcmd);
    }
    EXPECT(dstCore.GetNumEntries() == 2);
    for (auto it = dstCore.GetEntryIter(); it != dstCore.GetEntryEndIter(); ++it) {
      EXPECT(it->second.IsPinned());
      if (it->second.GetTitle() == StringX(L"Checklist")) {
        EXPECT(it->second.IsNote());
        EXPECT(it->second.GetPassword().empty());
      } else {
        EXPECT(!it->second.IsNote());
        EXPECT(it->second.GetTitle() == StringX(L"SSO"));
      }
    }
  }
}

void TestMaskPinnedTotpPreference()
{
  std::cout << "[4/4] MaskPinnedTotp preference default and toggle...\n";

  PWSprefs *prefs = PWSprefs::GetInstance();
  EXPECT(!prefs->GetPref(PWSprefs::MaskPinnedTotp));
  prefs->SetPref(PWSprefs::MaskPinnedTotp, true);
  EXPECT(prefs->GetPref(PWSprefs::MaskPinnedTotp));
  prefs->SetPref(PWSprefs::MaskPinnedTotp, false);
  EXPECT(!prefs->GetPref(PWSprefs::MaskPinnedTotp));
}

} // namespace

int main()
{
  try {
    if (sodium_init() < 0) {
      std::cerr << "sodium_init() failed\n";
      return EXIT_FAILURE;
    }

    TestPinFlagIndependenceAndConversion();
    TestV3RoundTripAndUndo();
    TestPlaintextAndXmlRoundTrip();
    TestMaskPinnedTotpPreference();

    if (g_failures > 0) {
      std::cerr << g_failures << " test assertion(s) failed.\n";
      return EXIT_FAILURE;
    }
    std::cout << "All Pinned Entries tests passed!\n";
    return EXIT_SUCCESS;
  } catch (const std::exception &e) {
    std::cerr << "Unhandled exception: " << e.what() << "\n";
    return EXIT_FAILURE;
  } catch (...) {
    std::cerr << "Unhandled non-standard exception\n";
    return EXIT_FAILURE;
  }
}
