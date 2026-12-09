/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include <sodium.h>

#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "core/Command.h"
#include "core/ItemData.h"
#include "core/PWScore.h"
#include "core/PWSfileV3.h"
#include "core/Report.h"
#include "os/file.h"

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
             ("lumimaja_notes_test_" + std::to_string(rnd));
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

void TestEntryFlagsAndSerialization()
{
  std::cout << "[1/5] EntryFlags bitfield and SerializePlainText...\n";

  CItemData note;
  note.CreateUUID();
  note.SetGroup(StringX(L"Personal"));
  note.SetTitle(StringX(L"SSH Recovery"));
  note.SetNotes(StringX(L"Line 1\r\nLine 2"));
  note.SetURL(StringX(L"https://example.org"));
  EXPECT(!note.IsNote());
  EXPECT(note.GetEntryFlags() == CItemData::EF_NONE);
  EXPECT(!note.IsEntryFlagsSet());

  note.SetNote(true);
  EXPECT(note.IsNote());
  EXPECT(note.IsEntryFlagsSet());
  EXPECT(note.GetEntryFlags() == CItemData::EF_NOTE);
  EXPECT(note.GetEntryFlagsString() == StringX(L"Note"));

  std::vector<char> serialized;
  note.SerializePlainText(serialized);

  CItemData restored;
  EXPECT(restored.DeSerializePlainText(serialized));
  EXPECT(restored.IsNote());
  EXPECT(restored.GetTitle() == StringX(L"SSH Recovery"));
  EXPECT(restored.GetPassword().empty());
  EXPECT(restored.GetNotes() == StringX(L"Line 1\r\nLine 2"));

  // String parsing for EntryFlags
  CItemData parsed;
  parsed.SetEntryFlags(StringX(L"Note, Pinned"));
  EXPECT(parsed.IsNote());
  EXPECT((parsed.GetEntryFlags() & CItemData::EF_PINNED) != 0);
  EXPECT(parsed.GetEntryFlagsString() == StringX(L"Note,Pinned"));

  parsed.SetNote(false);
  EXPECT(!parsed.IsNote());
  EXPECT((parsed.GetEntryFlags() & CItemData::EF_PINNED) != 0);

  parsed.SetEntryFlags(CItemData::EF_NONE);
  EXPECT(!parsed.IsEntryFlagsSet());
}

void TestV3RoundTripAndValidation()
{
  std::cout << "[2/5] LuM3 V3 (0x030F) round-trip and Validate()...\n";

  TempDir tmp;
  const fs::path dbPath = tmp.path() / "notes_roundtrip.lumi3";
  const StringX masterPass(L"MasterPass!456");

  {
    PWScore core;
    core.NewFile(masterPass);
    core.SetCurFile(PathToStringX(dbPath));
    core.SetHashPasses(1);
    core.SetHashMemKiB(1024);

    CItemData note;
    note.CreateUUID();
    note.SetGroup(StringX(L"Notes.Home"));
    note.SetTitle(StringX(L"WiFi Router Config"));
    note.SetURL(StringX(L"http://192.168.1.1"));
    note.SetNotes(StringX(L"Admin notes without password"));
    note.SetNote(true);
    core.Execute(AddEntryCommand::Create(&core, note));

    CItemData entry;
    entry.CreateUUID();
    entry.SetGroup(StringX(L"Work"));
    entry.SetTitle(StringX(L"Mail"));
    entry.SetUser(StringX(L"alice"));
    entry.SetPassword(StringX(L"secret-pw"));
    core.Execute(AddEntryCommand::Create(&core, entry));

    EXPECT(core.WriteCurFile() == PWScore::SUCCESS);
  }

  {
    PWScore loaded;
    CReport rpt;
    EXPECT(loaded.ReadFile(PathToStringX(dbPath), masterPass, true, 0, &rpt) ==
           PWScore::SUCCESS);
    EXPECT(loaded.GetHeader().m_nCurrentMajorVersion == 0x03);
    EXPECT(loaded.GetHeader().m_nCurrentMinorVersion == 0x0F);
    EXPECT(loaded.GetNumEntries() == 2);

    bool foundNote = false;
    bool foundEntry = false;
    for (auto it = loaded.GetEntryIter(); it != loaded.GetEntryEndIter(); ++it) {
      if (it->second.GetTitle() == StringX(L"WiFi Router Config")) {
        foundNote = true;
        EXPECT(it->second.IsNote());
        EXPECT(it->second.GetPassword().empty());
        EXPECT(it->second.GetUser().empty());
        EXPECT(it->second.GetURL() == StringX(L"http://192.168.1.1"));
        EXPECT(it->second.GetNotes() == StringX(L"Admin notes without password"));
      } else if (it->second.GetTitle() == StringX(L"Mail")) {
        foundEntry = true;
        EXPECT(!it->second.IsNote());
        EXPECT(it->second.GetPassword() == StringX(L"secret-pw"));
      }
    }
    EXPECT(foundNote);
    EXPECT(foundEntry);

    // Non-note entry with empty password MUST still be caught by Validate() on ReadFile
    const fs::path brokenPath = tmp.path() / "broken_entry.lumi3";
    loaded.SetCurFile(PathToStringX(brokenPath));
    loaded.SetHashPasses(1);
    loaded.SetHashMemKiB(1024);
    CItemData broken;
    broken.CreateUUID();
    broken.SetTitle(StringX(L"BrokenEntry"));
    loaded.Execute(AddEntryCommand::Create(&loaded, broken));
    EXPECT(loaded.WriteCurFile() == PWScore::SUCCESS);

    PWScore validated;
    CReport rpt2;
    EXPECT(validated.ReadFile(PathToStringX(brokenPath), masterPass, true, 0,
                              &rpt2) == PWScore::OK_WITH_VALIDATION_ERRORS);
  }
}

void TestEntryToNoteConversion()
{
  std::cout << "[3/5] Entry -> Note conversion, append option, and guards...\n";

  CItemData entry;
  entry.CreateUUID();
  entry.SetGroup(StringX(L"Accounts"));
  entry.SetTitle(StringX(L"Server"));
  entry.SetUser(StringX(L"root"));
  entry.SetPassword(StringX(L"TopSecretPassword!"));
  entry.SetTwoFactorKey(StringX(L"ODAVH3CHB2ZBAVON"));
  entry.SetEmail(StringX(L"admin@example.com"));
  entry.SetURL(StringX(L"https://server.example.com"));
  entry.SetAutoType(StringX(L"\\u\\t\\p\\n"));
  entry.SetRunCommand(StringX(L"ssh root@server"));
  entry.SetNotes(StringX(L"Original note body"));
  entry.SetProtected(true);
  entry.SetXTime(std::time(nullptr) + 86400);
  int32 xint = 30;
  entry.SetXTimeInt(xint);
  entry.SetSymbols(StringX(L"!@#$"));

  const auto lost = entry.GetNonNoteFieldsSet();
  EXPECT(!lost.empty());
  EXPECT(lost.size() >= 9);

  // Convert WITHOUT appending non-secret fields
  CItemData convertedDrop(entry);
  EXPECT(convertedDrop.ConvertToNote(false));
  EXPECT(convertedDrop.IsNote());
  EXPECT(convertedDrop.GetGroup() == StringX(L"Accounts"));
  EXPECT(convertedDrop.GetTitle() == StringX(L"Server"));
  EXPECT(convertedDrop.GetURL() == StringX(L"https://server.example.com"));
  EXPECT(convertedDrop.GetNotes() == StringX(L"Original note body"));
  EXPECT(convertedDrop.IsProtected());
  EXPECT(convertedDrop.GetUser().empty());
  EXPECT(convertedDrop.GetPassword().empty());
  EXPECT(convertedDrop.GetTwoFactorKey().empty());
  EXPECT(convertedDrop.GetEmail().empty());
  EXPECT(convertedDrop.GetAutoType().empty());
  EXPECT(convertedDrop.GetRunCommand().empty());
  EXPECT(convertedDrop.GetNonNoteFieldsSet().empty());

  // Convert WITH appending non-secret fields (secrets must NEVER be appended!)
  CItemData convertedAppend(entry);
  EXPECT(convertedAppend.ConvertToNote(true));
  EXPECT(convertedAppend.IsNote());
  const StringX appendedNotes = convertedAppend.GetNotes();
  EXPECT(appendedNotes.find(L"Original note body") != StringX::npos);
  EXPECT(appendedNotes.find(L"Username: root") != StringX::npos);
  EXPECT(appendedNotes.find(L"Email: admin@example.com") != StringX::npos);
  EXPECT(appendedNotes.find(L"AutoType: \\u\\t\\p\\n") != StringX::npos);
  EXPECT(appendedNotes.find(L"Run Command: ssh root@server") != StringX::npos);
  EXPECT(appendedNotes.find(L"TopSecretPassword!") == StringX::npos);
  EXPECT(appendedNotes.find(L"ODAVH3CHB2ZBAVON") == StringX::npos);

  // Aliases, shortcuts, and their bases cannot be converted
  for (const CItemData::EntryType et : {CItemData::ET_ALIAS,
                                        CItemData::ET_SHORTCUT,
                                        CItemData::ET_ALIASBASE,
                                        CItemData::ET_SHORTCUTBASE}) {
    CItemData dep(entry);
    dep.SetEntryType(et);
    EXPECT(!dep.ConvertToNote(false));
    EXPECT(!dep.IsNote());
    EXPECT(!dep.GetPassword().empty());
  }

  // Undo restores original entry via EditEntryCommand
  PWScore core;
  core.NewFile(StringX(L"MasterPass!456"));
  core.Execute(AddEntryCommand::Create(&core, entry));
  core.Execute(EditEntryCommand::Create(&core, entry, convertedDrop));
  auto it = core.Find(entry.GetUUID());
  EXPECT(it != core.GetEntryEndIter() && it->second.IsNote());
  core.Undo();
  it = core.Find(entry.GetUUID());
  EXPECT(it != core.GetEntryEndIter() && !it->second.IsNote());
  EXPECT(it->second.GetPassword() == StringX(L"TopSecretPassword!"));
}

void TestPlaintextRoundTrip()
{
  std::cout << "[4/5] Plain Text export/import round-trip for Secure Notes...\n";

  TempDir tmp;
  const fs::path txtPath = tmp.path() / "notes_export.txt";

  PWScore srcCore;
  srcCore.NewFile(StringX(L"MasterPass!456"));
  {
    CItemData note;
    note.CreateUUID();
    note.SetGroup(StringX(L"Docs"));
    note.SetTitle(StringX(L"License Key"));
    note.SetURL(StringX(L"https://vendor.example"));
    note.SetNotes(StringX(L"KEY-1234-5678"));
    note.SetNote(true);
    srcCore.Execute(AddEntryCommand::Create(&srcCore, note));
  }

  CItemData::FieldBits allFields;
  allFields.set();
  int numExported = 0;
  EXPECT(srcCore.WritePlaintextFile(PathToStringX(txtPath), allFields,
                                    stringT(), 0, 0, L'\u00bb', numExported) ==
         PWScore::SUCCESS);
  EXPECT(numExported == 1);

  PWScore dstCore;
  dstCore.NewFile(StringX(L"MasterPass!456"));
  stringT strErrors;
  int numImported = 0, numSkipped = 0, numPWHErrors = 0, numRenamed = 0,
      numNoPolicy = 0;
  CReport rpt;
  Command *pcmd = nullptr;
  const int irc = dstCore.ImportPlaintextFile(
      StringX(), PathToStringX(txtPath), L'\t', L'\u00bb', false, strErrors,
      numImported, numSkipped, numPWHErrors, numRenamed, numNoPolicy, rpt, pcmd);
  EXPECT(irc == PWScore::SUCCESS);
  EXPECT(numImported == 1);
  if (pcmd != nullptr) {
    dstCore.Execute(pcmd);
  }
  EXPECT(dstCore.GetNumEntries() == 1);
  auto it = dstCore.GetEntryIter();
  if (it != dstCore.GetEntryEndIter()) {
    EXPECT(it->second.IsNote());
    EXPECT(it->second.GetTitle() == StringX(L"License Key"));
    EXPECT(it->second.GetPassword().empty());
    EXPECT(it->second.GetNotes() == StringX(L"KEY-1234-5678"));
  }
}

void TestXmlRoundTrip()
{
  std::cout << "[5/5] XML export/import with Xerces XSD validation...\n";

  TempDir tmp;
  const fs::path xmlPath = tmp.path() / "notes_export.xml";

  PWScore srcCore;
  srcCore.NewFile(StringX(L"MasterPass!456"));
  {
    CItemData note;
    note.CreateUUID();
    note.SetGroup(StringX(L"Docs"));
    note.SetTitle(StringX(L"Backup Seed Info"));
    note.SetURL(StringX(L"https://docs.example"));
    note.SetNotes(StringX(L"Safe box #4"));
    note.SetNote(true);
    srcCore.Execute(AddEntryCommand::Create(&srcCore, note));
  }

  CItemData::FieldBits allFields;
  allFields.set();
  int numExported = 0;
  CReport exportRpt;
  EXPECT(srcCore.WriteXMLFile(PathToStringX(xmlPath), allFields, stringT(), 0, 0,
                              L'\u00bb', numExported, nullptr, false,
                              &exportRpt) == PWScore::SUCCESS);
  EXPECT(numExported == 1);

  {
    std::ifstream in(xmlPath);
    const std::string xmlContent((std::istreambuf_iterator<char>(in)),
                                 std::istreambuf_iterator<char>());
    EXPECT(xmlContent.find("<note>1</note>") != std::string::npos);
    EXPECT(xmlContent.find("<password>") == std::string::npos);
  }

  PWScore dstCore;
  dstCore.NewFile(StringX(L"MasterPass!456"));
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
  EXPECT(numValidated == 1);
  EXPECT(numImported == 1);
  if (pcmd != nullptr) {
    dstCore.Execute(pcmd);
  }
  EXPECT(dstCore.GetNumEntries() == 1);
  auto it = dstCore.GetEntryIter();
  if (it != dstCore.GetEntryEndIter()) {
    EXPECT(it->second.IsNote());
    EXPECT(it->second.GetTitle() == StringX(L"Backup Seed Info"));
    EXPECT(it->second.GetPassword().empty());
    EXPECT(it->second.GetURL() == StringX(L"https://docs.example"));
    EXPECT(it->second.GetNotes() == StringX(L"Safe box #4"));
  }
}

} // namespace

int main()
{
  try {
    if (sodium_init() < 0) {
      std::cerr << "sodium_init() failed\n";
      return EXIT_FAILURE;
    }

    TestEntryFlagsAndSerialization();
    TestV3RoundTripAndValidation();
    TestEntryToNoteConversion();
    TestPlaintextRoundTrip();
    TestXmlRoundTrip();

    if (g_failures > 0) {
      std::cerr << g_failures << " test assertion(s) failed.\n";
      return EXIT_FAILURE;
    }
    std::cout << "All Secure Notes tests passed!\n";
    return EXIT_SUCCESS;
  } catch (const std::exception &e) {
    std::cerr << "Unhandled exception: " << e.what() << "\n";
    return EXIT_FAILURE;
  } catch (...) {
    std::cerr << "Unhandled non-standard exception\n";
    return EXIT_FAILURE;
  }
}
