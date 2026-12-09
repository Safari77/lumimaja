/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#include <sodium.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "core/Attachment.h"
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

// Create temp dirs inside build dir (owned by current user, inside $HOME, not /tmp)
class HomeTempDir {
public:
  HomeTempDir()
  {
    uint32_t rnd = randombytes_random();
    m_path = fs::path(LUMIMAJA_TEST_BUILD_DIR) /
             ("lumimaja_att_test_" + std::to_string(rnd));
    fs::create_directories(m_path);
    ::chmod(m_path.c_str(), 0700);
  }
  ~HomeTempDir()
  {
    std::error_code ec;
    // Restore permissions in case a test made a subdir 0777 or 0500
    for (auto &entry : fs::recursive_directory_iterator(m_path, ec)) {
      if (entry.is_directory(ec)) {
        ::chmod(entry.path().c_str(), 0700);
      }
    }
    fs::remove_all(m_path, ec);
  }
  const fs::path &path() const { return m_path; }

private:
  fs::path m_path;
};

void TestFilenameNfcAndSanitization()
{
  std::cout << "[1/6] NFC filename normalization and sanitization...\n";

  std::wstring out;
  // NFD "cafe" + combining acute accent U+0301 -> NFC U+00E9
  EXPECT(PWSAttachment::NormalizeAndSanitizeFilename(L"cafe\u0301.txt", out));
  EXPECT(out == L"caf\u00e9.txt");

  // Strip Unix and Windows path traversals
  EXPECT(PWSAttachment::NormalizeAndSanitizeFilename(L"../../etc/shadow", out));
  EXPECT(out == L"shadow");

  EXPECT(PWSAttachment::NormalizeAndSanitizeFilename(L"C:\\Users\\secret\\id_ed25519.pub", out));
  EXPECT(out == L"id_ed25519.pub");

  // Reject unsafe or empty basenames
  EXPECT(!PWSAttachment::NormalizeAndSanitizeFilename(L"", out));
  EXPECT(!PWSAttachment::NormalizeAndSanitizeFilename(L".", out));
  EXPECT(!PWSAttachment::NormalizeAndSanitizeFilename(L"..", out));
  EXPECT(!PWSAttachment::NormalizeAndSanitizeFilename(L"///", out));
}

void TestTextMetricsAndHashing()
{
  std::cout << "[2/6] Precalculated UTF-8 line/word metrics and SHA-256/BLAKE2b/BLAKE3...\n";

  const std::string abc = "abc";
  PWSAttachment::HashOptions hopt;
  hopt.recordSha256 = true;
  hopt.recordBlake2b = true;
  hopt.recordBlake3 = true;

  PWSAttachment::AttachmentItem item;
  std::wstring err;
  EXPECT(PWSAttachment::BuildAttachment(
      L"abc.txt", reinterpret_cast<const uint8_t *>(abc.data()), abc.size(),
      hopt, item, err));
  EXPECT(item.VerifyIntegrity());
  EXPECT(item.meta.isUtf8Text);
  EXPECT(item.meta.lineCount == 1);
  EXPECT(item.meta.wordCount == 1);
  EXPECT(item.meta.hasSha256);
  EXPECT(item.meta.Sha256Hex() ==
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT(item.meta.hasBlake2b);
  EXPECT(item.meta.Blake2bHex() ==
         "bddd813c634239723171ef3fee98579b94964e3bb1cb3e427262c8c068d52319");
  if (PWSAttachment::IsBlake3Available()) {
    EXPECT(item.meta.hasBlake3);
    EXPECT(item.meta.Blake3Hex() ==
           "6437b3ac38465133ffb63b75273a8db548c558465d79db03fd359c6cd5bd9d85");
  }

  // Multi-line text with trailing newline
  const std::string multi = "first line here\nsecond line\nthird\n";
  uint64_t lines = 0, words = 0;
  EXPECT(PWSAttachment::AnalyzeUtf8Text(
      reinterpret_cast<const uint8_t *>(multi.data()), multi.size(), lines, words));
  EXPECT(lines == 3);
  EXPECT(words == 6);

  // Binary payload (NUL byte) -> not UTF-8 text
  const std::vector<uint8_t> bin = {0x89, 0x50, 0x4E, 0x47, 0x00, 0x01, 0xFF};
  PWSAttachment::AttachmentItem binItem;
  EXPECT(PWSAttachment::BuildAttachment(L"image.png", bin.data(), bin.size(),
                                        hopt, binItem, err));
  EXPECT(!binItem.meta.isUtf8Text);
  EXPECT(binItem.meta.lineCount == 0);
  EXPECT(binItem.meta.wordCount == 0);
  EXPECT(binItem.VerifyIntegrity());

  // Tamper check
  binItem.data[0] ^= 0x01;
  EXPECT(!binItem.VerifyIntegrity());
}

void TestBlake3PreservedWithoutLibAndSearchText()
{
  std::cout << "[3/6] Recorded BLAKE3 hash persistence and Ctrl+F search text...\n";

  const std::string payload = "recovery codes:\nalpha-1111\nbeta-2222\n";
  PWSAttachment::HashOptions hopt;
  hopt.recordSha256 = true;
  hopt.recordBlake2b = true;
  hopt.recordBlake3 = false;

  PWSAttachment::AttachmentItem att;
  std::wstring err;
  EXPECT(PWSAttachment::BuildAttachment(
      L"re\u0301covery.txt",
      reinterpret_cast<const uint8_t *>(payload.data()), payload.size(),
      hopt, att, err));

  // Simulate a database previously saved by a BLAKE3-enabled build
  const std::string recordedB3 =
      "6437b3ac38465133ffb63b75273a8db548c558465d79db03fd359c6cd5bd9d85";
  EXPECT(PWSAttachment::HexToDigest32(recordedB3, att.meta.blake3));
  att.meta.hasBlake3 = true;

  CItemData entry;
  entry.CreateUUID();
  entry.SetTitle(StringX(L"CloudAccount"));
  entry.SetPassword(StringX(L"pw"));
  PWSAttachment::AttachmentList list;
  list.push_back(att);
  EXPECT(entry.SetAttachments(list));

  // Metadata-only deserialization preserves precalculated lines/words + BLAKE3
  std::vector<PWSAttachment::AttachmentMetadata> metas;
  EXPECT(entry.GetAttachmentsMetadata(metas));
  EXPECT(metas.size() == 1);
  if (metas.size() == 1) {
    EXPECT(metas[0].filename == L"r\u00e9covery.txt");
    EXPECT(metas[0].isUtf8Text);
    EXPECT(metas[0].lineCount == 3);
    EXPECT(metas[0].wordCount == 4);
    EXPECT(metas[0].hasBlake3);
    EXPECT(metas[0].Blake3Hex() == recordedB3);
  }

  // Ctrl+F search text includes NFC filename, SHA-256, BLAKE2b, and BLAKE3
  const StringX searchText = entry.GetAttachmentsSearchText();
  EXPECT(searchText.find(L"r\u00e9covery.txt") != StringX::npos);
  EXPECT(searchText.find(L"6437b3ac38465133ffb63b75273a8db548c558465d79db03fd359c6cd5bd9d85") !=
         StringX::npos);
  const std::string shaHex = att.meta.Sha256Hex();
  const std::string b2Hex = att.meta.Blake2bHex();
  const std::wstring shaW(shaHex.begin(), shaHex.end());
  const std::wstring b2W(b2Hex.begin(), b2Hex.end());
  EXPECT(searchText.find(shaW.c_str()) != StringX::npos);
  EXPECT(searchText.find(b2W.c_str()) != StringX::npos);
}

void TestV3RoundTripAndConvertToNote()
{
  std::cout << "[4/6] LuM3 V3 (0x0310) round-trip and Note conversion preservation...\n";

  HomeTempDir tmp;
  const fs::path dbPath = tmp.path() / "attachments_roundtrip.lumi3";
  const StringX masterPass(L"MasterPass!Attach1");

  const std::string textPayload = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAITest user@host\n";
  const std::vector<uint8_t> binPayload = {0x00, 0x01, 0x02, 0xFE, 0xFF, 0x42};
  const std::string recordedB3 =
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

  PWSAttachment::HashOptions hopt{true, true, false};
  PWSAttachment::AttachmentItem textAtt, binAtt;
  std::wstring err;
  EXPECT(PWSAttachment::BuildAttachment(
      L"id_ed25519.pub",
      reinterpret_cast<const uint8_t *>(textPayload.data()), textPayload.size(),
      hopt, textAtt, err));
  EXPECT(PWSAttachment::HexToDigest32(recordedB3, textAtt.meta.blake3));
  textAtt.meta.hasBlake3 = true;

  EXPECT(PWSAttachment::BuildAttachment(
      L"key.bin", binPayload.data(), binPayload.size(), hopt, binAtt, err));

  {
    PWScore core;
    core.NewFile(masterPass);
    core.SetCurFile(PathToStringX(dbPath));
    core.SetHashPasses(1);
    core.SetHashMemKiB(1024);

    CItemData entry;
    entry.CreateUUID();
    entry.SetGroup(StringX(L"Keys"));
    entry.SetTitle(StringX(L"SSH Host"));
    entry.SetUser(StringX(L"ops"));
    entry.SetPassword(StringX(L"pass"));
    PWSAttachment::AttachmentList atts;
    atts.push_back(textAtt);
    atts.push_back(binAtt);
    EXPECT(entry.SetAttachments(atts));

    // Verify ConvertToNote preserves attachments!
    CItemData noteCopy(entry);
    EXPECT(noteCopy.ConvertToNote(false));
    EXPECT(noteCopy.IsNote());
    EXPECT(noteCopy.IsAttachmentsSet());
    PWSAttachment::AttachmentList noteAtts;
    EXPECT(noteCopy.GetAttachments(noteAtts));
    EXPECT(noteAtts.size() == 2);

    core.Execute(AddEntryCommand::Create(&core, entry));
    EXPECT(core.WriteCurFile() == PWScore::SUCCESS);
  }

  {
    PWScore loaded;
    CReport rpt;
    EXPECT(loaded.ReadFile(PathToStringX(dbPath), masterPass, true, 0, &rpt) ==
           PWScore::SUCCESS);
    EXPECT(loaded.GetHeader().m_nCurrentMajorVersion == 0x03);
    EXPECT(loaded.GetHeader().m_nCurrentMinorVersion == 0x10);
    EXPECT(loaded.GetNumEntries() == 1);

    auto it = loaded.GetEntryIter();
    EXPECT(it != loaded.GetEntryEndIter());
    if (it != loaded.GetEntryEndIter()) {
      PWSAttachment::AttachmentList atts;
      EXPECT(it->second.GetAttachments(atts));
      EXPECT(atts.size() == 2);
      if (atts.size() == 2) {
        EXPECT(atts[0].meta.filename == L"id_ed25519.pub");
        EXPECT(atts[0].meta.isUtf8Text);
        EXPECT(atts[0].meta.lineCount == 1);
        EXPECT(atts[0].meta.wordCount == 3);
        EXPECT(atts[0].meta.hasBlake3);
        EXPECT(atts[0].meta.Blake3Hex() == recordedB3);
        EXPECT(atts[0].VerifyIntegrity());

        EXPECT(atts[1].meta.filename == L"key.bin");
        EXPECT(!atts[1].meta.isUtf8Text);
        EXPECT(atts[1].data == binPayload);
        EXPECT(atts[1].VerifyIntegrity());
      }
    }
  }
}

void TestPlaintextAndXmlRoundTrip()
{
  std::cout << "[5/6] Plain Text summary and Xerces XSD-validated XML round-trip...\n";

  HomeTempDir tmp;
  const fs::path txtPath = tmp.path() / "att_export.txt";
  const fs::path xmlPath = tmp.path() / "att_export.xml";

  const std::string payload = "line one\nline two\n";
  const std::string syntheticB3 =
      "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";

  PWSAttachment::HashOptions hopt{true, true, PWSAttachment::IsBlake3Available()};
  PWSAttachment::AttachmentItem att;
  std::wstring err;
  EXPECT(PWSAttachment::BuildAttachment(
      L"backup.txt", reinterpret_cast<const uint8_t *>(payload.data()),
      payload.size(), hopt, att, err));
  if (!PWSAttachment::IsBlake3Available()) {
    EXPECT(PWSAttachment::HexToDigest32(syntheticB3, att.meta.blake3));
    att.meta.hasBlake3 = true;
  }
  att.meta.sourcePath = L"/home/tester/vault_docs/backup.txt";
  const std::string expectedB3 = att.meta.Blake3Hex();
  EXPECT(expectedB3.size() == 64);

  PWScore srcCore;
  srcCore.NewFile(StringX(L"MasterPass!Attach2"));
  {
    CItemData note;
    note.CreateUUID();
    note.SetGroup(StringX(L"Vault"));
    note.SetTitle(StringX(L"Recovery Note"));
    note.SetNotes(StringX(L"Attached backup"));
    note.SetNote(true);
    PWSAttachment::AttachmentList atts;
    atts.push_back(att);
    EXPECT(note.SetAttachments(atts));
    srcCore.Execute(AddEntryCommand::Create(&srcCore, note));
  }

  CItemData::FieldBits allFields;
  allFields.set();

  // Plain Text export contains filename & hashes (not raw binary payload)
  {
    int numExported = 0;
    EXPECT(srcCore.WritePlaintextFile(PathToStringX(txtPath), allFields,
                                      stringT(), 0, 0, L'\u00bb', numExported) ==
           PWScore::SUCCESS);
    EXPECT(numExported == 1);
    std::ifstream in(txtPath);
    const std::string content((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    EXPECT(content.find("backup.txt") != std::string::npos);
    EXPECT(content.find("sha256:") != std::string::npos);
    EXPECT(content.find("blake2b:") != std::string::npos);
    EXPECT(content.find(expectedB3) != std::string::npos);
  }

  // XML export + Xerces XSD validation + import
  {
    int numExported = 0;
    CReport exportRpt;
    EXPECT(srcCore.WriteXMLFile(PathToStringX(xmlPath), allFields, stringT(), 0,
                                0, L'\u00bb', numExported, nullptr, false,
                                &exportRpt) == PWScore::SUCCESS);
    EXPECT(numExported == 1);

    PWScore dstCore;
    dstCore.NewFile(StringX(L"MasterPass!Attach2"));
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
      PWSAttachment::AttachmentList atts;
      EXPECT(it->second.GetAttachments(atts));
      EXPECT(atts.size() == 1);
      if (atts.size() == 1) {
        EXPECT(atts[0].meta.filename == L"backup.txt");
        EXPECT(atts[0].meta.sourcePath == L"/home/tester/vault_docs/backup.txt");
        EXPECT(atts[0].meta.isUtf8Text);
        EXPECT(atts[0].meta.lineCount == 2);
        EXPECT(atts[0].meta.wordCount == 4);
        EXPECT(atts[0].meta.hasSha256);
        EXPECT(atts[0].meta.hasBlake2b);
        EXPECT(atts[0].meta.hasBlake3);
        EXPECT(atts[0].meta.Blake3Hex() == expectedB3);
        EXPECT(std::string(atts[0].data.begin(), atts[0].data.end()) == payload);
      }
    }
  }
}

void TestStrictSaveVerification()
{
  std::cout << "[6/6] Strict Save-to-Disk verification (symlinks, /tmp, 0777, FIFO, 0600, rename)...\n";

  HomeTempDir tmp;
  const std::string payload = "super-secret-key-material\n";
  PWSAttachment::AttachmentItem att;
  std::wstring err;
  EXPECT(PWSAttachment::BuildAttachment(
      L"secret.key", reinterpret_cast<const uint8_t *>(payload.data()),
      payload.size(), PWSAttachment::HashOptions{true, true, false}, att, err));

  // 1) Block /tmp, /var/tmp, /dev/shm
  for (const char *blockedPath : {"/tmp/att_blocked.key",
                                  "/var/tmp/att_blocked.key",
                                  "/dev/shm/att_blocked.key"}) {
    const auto check = PWSAttachment::InspectSaveDestination(blockedPath);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Blocked);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, blockedPath, true, true, err));
  }

  // 2) Block world-writable directory inside $HOME
  const fs::path worldWritableDir = tmp.path() / "world_writable";
  fs::create_directory(worldWritableDir);
  ::chmod(worldWritableDir.c_str(), 0777);
  {
    const fs::path target = worldWritableDir / "secret.key";
    const auto check = PWSAttachment::InspectSaveDestination(target);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Blocked);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, target, true, true, err));
  }

  // 3) Block symlink in parent directory
  const fs::path realSubDir = tmp.path() / "real_dir";
  fs::create_directory(realSubDir);
  ::chmod(realSubDir.c_str(), 0700);
  const fs::path symDir = tmp.path() / "sym_dir";
  fs::create_directory_symlink(realSubDir, symDir);
  {
    const fs::path target = symDir / "secret.key";
    const auto check = PWSAttachment::InspectSaveDestination(target);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Blocked);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, target, true, true, err));
  }

  // 4) Block symlink at target file
  const fs::path decoyTarget = realSubDir / "decoy.txt";
  {
    std::ofstream out(decoyTarget);
    out << "decoy";
  }
  const fs::path symFile = realSubDir / "sym_target.key";
  fs::create_symlink(decoyTarget, symFile);
  {
    const auto check = PWSAttachment::InspectSaveDestination(symFile);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Blocked);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, symFile, true, true, err));
  }

  // 5) Block special file (FIFO) at target
  const fs::path fifoPath = realSubDir / "named_pipe";
  if (::mkfifo(fifoPath.c_str(), 0600) == 0) {
    const auto check = PWSAttachment::InspectSaveDestination(fifoPath);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Blocked);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, fifoPath, true, true, err));
  }

  // 6) Valid save in user-owned 0700 dir under $HOME -> atomic 0600 write + rename
  const fs::path goodDest = realSubDir / "secret.key";
  {
    const auto check = PWSAttachment::InspectSaveDestination(goodDest);
    EXPECT(check.decision == PWSAttachment::SavePolicyDecision::Allowed);
    EXPECT(!check.targetExists);
    EXPECT(PWSAttachment::SaveAttachmentVerified(att, goodDest, false, false, err));

    struct stat st {};
    EXPECT(::lstat(goodDest.c_str(), &st) == 0);
    EXPECT(S_ISREG(st.st_mode));
    EXPECT((st.st_mode & 0777) == 0600);

    std::ifstream in(goodDest, std::ios::binary);
    const std::string diskContent((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
    EXPECT(diskContent == payload);

    // Verify no leftover .lumimaja_att_*.tmp files remain
    for (const auto &entry : fs::directory_iterator(realSubDir)) {
      const std::string name = entry.path().filename().string();
      EXPECT(name.find(".lumimaja_att_") == std::string::npos);
    }
  }

  // 7) Overwrite protection: allowOverwrite=false must refuse, allowOverwrite=true succeeds
  {
    const auto check = PWSAttachment::InspectSaveDestination(goodDest);
    EXPECT(check.targetExists);
    EXPECT(!PWSAttachment::SaveAttachmentVerified(att, goodDest, false, false, err));
    EXPECT(PWSAttachment::SaveAttachmentVerified(att, goodDest, false, true, err));
  }
}

void TestFilenameNoOverreadSourcePathAndRefreshDiff()
{
  std::cout << "[7/8] Regression: Makefile filename decoding, v1/v2 sourcePath, and Refresh diff...\n";

  // 1) Regression test: "Makefile" with 118 lines (0x76 == 'v') and flags 0x03
  // Previously CUTF8Conv::FromUTF8 ignored utf8Len and read into flags + lineCount ('v').
  {
    std::string makefileBody;
    for (int i = 1; i <= 118; ++i) {
      makefileBody += "target_" + std::to_string(i) + ":\n";
    }
    PWSAttachment::AttachmentItem item;
    std::wstring err;
    EXPECT(PWSAttachment::BuildAttachment(
        L"Makefile",
        reinterpret_cast<const uint8_t *>(makefileBody.data()),
        makefileBody.size(),
        PWSAttachment::HashOptions{true, false, false}, item, err));
    EXPECT(item.meta.filename == L"Makefile");
    EXPECT(item.meta.isUtf8Text);
    EXPECT(item.meta.lineCount == 118);

    std::vector<uint8_t> blob;
    EXPECT(PWSAttachment::SerializeAttachments({item}, blob));

    PWSAttachment::AttachmentList decoded;
    EXPECT(PWSAttachment::DeserializeAttachments(blob.data(), blob.size(), decoded));
    EXPECT(decoded.size() == 1);
    if (decoded.size() == 1) {
      EXPECT(decoded[0].meta.filename == L"Makefile");
      EXPECT(decoded[0].meta.lineCount == 118);
      EXPECT(decoded[0].meta.sourcePath.empty());
    }

    std::vector<PWSAttachment::AttachmentMetadata> metaOnly;
    EXPECT(PWSAttachment::DeserializeAttachmentsMetadata(blob.data(), blob.size(), metaOnly));
    EXPECT(metaOnly.size() == 1);
    if (metaOnly.size() == 1) {
      EXPECT(metaOnly[0].filename == L"Makefile");
      EXPECT(metaOnly[0].lineCount == 118);
    }

    // Also verify v1 blob format backward compatibility (change version byte from 2 to 1)
    EXPECT(!blob.empty() && blob[0] == PWSAttachment::kBlobFormatVersion);
    blob[0] = PWSAttachment::kBlobFormatVersionV1;
    PWSAttachment::AttachmentList decodedV1;
    EXPECT(PWSAttachment::DeserializeAttachments(blob.data(), blob.size(), decodedV1));
    EXPECT(decodedV1.size() == 1 && decodedV1[0].meta.filename == L"Makefile");
  }

  // 2) NormalizeSourcePath validation & NFC normalization
  {
    std::wstring norm;
    EXPECT(!PWSAttachment::NormalizeSourcePath(L"", norm));
    EXPECT(!PWSAttachment::NormalizeSourcePath(L"relative/path.txt", norm));
    EXPECT(!PWSAttachment::NormalizeSourcePath(L"/bad/\x01/path.txt", norm));
    EXPECT(PWSAttachment::NormalizeSourcePath(L"/home/user/cafe\u0301/Makefile", norm));
    EXPECT(norm == L"/home/user/caf\u00e9/Makefile");
  }

  // 3) LoadAttachmentFromFile records absolute sourcePath & CompareAttachments reports diffs
  {
    HomeTempDir tmp;
    const fs::path mfPath = tmp.path() / "Makefile";
    {
      std::ofstream out(mfPath, std::ios::binary);
      for (int i = 1; i <= 118; ++i) {
        out << "rule" << i << ": dep" << i << "\n";
      }
    }

    PWSAttachment::AttachmentItem orig;
    std::wstring err;
    EXPECT(PWSAttachment::LoadAttachmentFromFile(
        mfPath, 1024ULL * 1024ULL, PWSAttachment::HashOptions{true, false, false}, orig, err));
    EXPECT(orig.meta.filename == L"Makefile");
    EXPECT(orig.meta.sourcePath == fs::absolute(mfPath).lexically_normal().wstring());
    EXPECT(orig.meta.isUtf8Text);
    EXPECT(orig.meta.lineCount == 118);

    // Serialize & deserialize v2 blob with sourcePath
    std::vector<uint8_t> blob;
    EXPECT(PWSAttachment::SerializeAttachments({orig}, blob));
    PWSAttachment::AttachmentList reloaded;
    EXPECT(PWSAttachment::DeserializeAttachments(blob.data(), blob.size(), reloaded));
    EXPECT(reloaded.size() == 1);
    if (reloaded.size() == 1) {
      EXPECT(reloaded[0].meta.filename == L"Makefile");
      EXPECT(reloaded[0].meta.sourcePath == orig.meta.sourcePath);
    }

    // Identical comparison
    PWSAttachment::AttachmentItem same;
    EXPECT(PWSAttachment::LoadAttachmentFromFile(
        mfPath, 1024ULL * 1024ULL, PWSAttachment::HashOptions{true, false, false}, same, err));
    const auto sameDiff = PWSAttachment::CompareAttachments(orig, same);
    EXPECT(sameDiff.identical);
    EXPECT(sameDiff.sizeDelta == 0);
    EXPECT(sameDiff.lineDelta == 0);
    EXPECT(sameDiff.wordDelta == 0);

    // Modify text file on disk (+2 lines, +5 words)
    {
      std::ofstream out(mfPath, std::ios::binary | std::ios::app);
      out << "clean:\n\trm -rf build dist\n";
    }
    PWSAttachment::AttachmentItem updatedText;
    EXPECT(PWSAttachment::LoadAttachmentFromFile(
        mfPath, 1024ULL * 1024ULL, PWSAttachment::HashOptions{true, false, false}, updatedText, err));
    const auto textDiff = PWSAttachment::CompareAttachments(orig, updatedText);
    EXPECT(!textDiff.identical);
    EXPECT(textDiff.oldIsText && textDiff.newIsText);
    EXPECT(textDiff.lineDelta == 2);
    EXPECT(textDiff.wordDelta == 5);
    EXPECT(textDiff.sizeDelta > 0);

    // Binary file comparison
    const fs::path binPath = tmp.path() / "blob.bin";
    {
      std::ofstream out(binPath, std::ios::binary);
      const uint8_t b1[4] = {0x00, 0x01, 0x02, 0xff};
      out.write(reinterpret_cast<const char *>(b1), sizeof(b1));
    }
    PWSAttachment::AttachmentItem binOld;
    EXPECT(PWSAttachment::LoadAttachmentFromFile(
        binPath, 1024ULL * 1024ULL, PWSAttachment::HashOptions{true, false, false}, binOld, err));
    EXPECT(!binOld.meta.isUtf8Text);
    {
      std::ofstream out(binPath, std::ios::binary);
      const uint8_t b2[7] = {0x00, 0x01, 0x02, 0xff, 0x10, 0x20, 0x30};
      out.write(reinterpret_cast<const char *>(b2), sizeof(b2));
    }
    PWSAttachment::AttachmentItem binNew;
    EXPECT(PWSAttachment::LoadAttachmentFromFile(
        binPath, 1024ULL * 1024ULL, PWSAttachment::HashOptions{true, false, false}, binNew, err));
    const auto binDiff = PWSAttachment::CompareAttachments(binOld, binNew);
    EXPECT(!binDiff.identical);
    EXPECT(!binDiff.oldIsText && !binDiff.newIsText);
    EXPECT(binDiff.oldSize == 4 && binDiff.newSize == 7);
    EXPECT(binDiff.sizeDelta == 3);
  }
}

void TestAttachmentUiPrefs()
{
  std::cout << "[8/8] Attachment preview window size & column widths preferences...\n";

  PWSprefs *prefs = PWSprefs::GetInstance();
  prefs->SetPref(PWSprefs::AttPreviewDlgWidth, 840U);
  prefs->SetPref(PWSprefs::AttPreviewDlgHeight, 620U);
  prefs->SetPref(PWSprefs::AttListColWidths, StringX(L"240,100,200,190,300"));
  EXPECT(prefs->GetPref(PWSprefs::AttPreviewDlgWidth) == 840U);
  EXPECT(prefs->GetPref(PWSprefs::AttPreviewDlgHeight) == 620U);
  EXPECT(prefs->GetPref(PWSprefs::AttListColWidths) == StringX(L"240,100,200,190,300"));
}

} // namespace

int main()
{
  try {
    if (sodium_init() < 0) {
      std::cerr << "sodium_init() failed\n";
      return EXIT_FAILURE;
    }

    TestFilenameNfcAndSanitization();
    TestTextMetricsAndHashing();
    TestBlake3PreservedWithoutLibAndSearchText();
    TestV3RoundTripAndConvertToNote();
    TestPlaintextAndXmlRoundTrip();
    TestStrictSaveVerification();
    TestFilenameNoOverreadSourcePathAndRefreshDiff();
    TestAttachmentUiPrefs();

    if (g_failures > 0) {
      std::cerr << g_failures << " test assertion(s) failed.\n";
      return EXIT_FAILURE;
    }
    std::cout << "All Encrypted Attachments tests passed!\n";
    return EXIT_SUCCESS;
  } catch (const std::exception &e) {
    std::cerr << "Unhandled exception: " << e.what() << "\n";
    return EXIT_FAILURE;
  } catch (...) {
    std::cerr << "Unhandled non-standard exception\n";
    return EXIT_FAILURE;
  }
}
