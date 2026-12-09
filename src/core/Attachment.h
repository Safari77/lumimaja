/*
 * Copyright (c) 2026 Lumimaja contributors.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

#ifndef LUMIMAJA_ATTACHMENT_H
#define LUMIMAJA_ATTACHMENT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "StringX.h"

namespace PWSAttachment {

constexpr uint8_t kBlobFormatVersionV1 = 1;
constexpr uint8_t kBlobFormatVersion   = 2;
constexpr uint8_t kFlagIsUtf8Text      = 0x01;
constexpr uint8_t kFlagHasSha256       = 0x02;
constexpr uint8_t kFlagHasBlake2b      = 0x04;
constexpr uint8_t kFlagHasBlake3       = 0x08;
constexpr uint8_t kFlagHasSourcePath   = 0x10;

constexpr size_t kDigestBytes = 32;
constexpr size_t kMaxPreviewTextBytes = size_t{1024} * size_t{1024}; // 1 MiB safe in-memory text preview limit
constexpr uint32_t kMaxAttachmentsPerEntry = 256;
constexpr uint64_t kMaxHardAttachmentBytes = 100ULL * 1024ULL * 1024ULL; // 100 MiB ceiling

struct HashOptions {
  bool recordSha256{true};
  bool recordBlake2b{false};
  bool recordBlake3{false};
};

struct AttachmentMetadata {
  std::wstring filename;   // NFC-normalized, sanitized basename
  std::wstring sourcePath; // NFC-normalized original absolute file path (optional)
  uint64_t size{0};
  bool isUtf8Text{false};
  uint64_t lineCount{0};
  uint64_t wordCount{0};
  std::array<uint8_t, kDigestBytes> integrityBlake2b{};
  bool hasSha256{false};
  std::array<uint8_t, kDigestBytes> sha256{};
  bool hasBlake2b{false};
  std::array<uint8_t, kDigestBytes> blake2b{};
  bool hasBlake3{false};
  std::array<uint8_t, kDigestBytes> blake3{};

  std::string Sha256Hex() const;
  std::string Blake2bHex() const;
  std::string Blake3Hex() const;
  std::string IntegrityHex() const;
  StringX FormatSearchText() const;
  StringX FormatPlaintextSummary() const;
};

struct AttachmentItem {
  AttachmentMetadata meta;
  std::vector<uint8_t> data;

  AttachmentItem() = default;
  ~AttachmentItem();
  AttachmentItem(const AttachmentItem &) = default;
  AttachmentItem &operator=(const AttachmentItem &) = default;
  AttachmentItem(AttachmentItem &&other) noexcept;
  AttachmentItem &operator=(AttachmentItem &&other) noexcept;

  void Clear() noexcept;
  bool VerifyIntegrity() const noexcept;
};

using AttachmentList = std::vector<AttachmentItem>;

bool IsBlake3Available() noexcept;

// NFC-normalizes via utf8proc and strips directory components and unsafe characters.
bool NormalizeAndSanitizeFilename(const std::wstring &input, std::wstring &outName);

// NFC-normalizes an absolute source path via utf8proc (rejecting NUL/control chars).
bool NormalizeSourcePath(const std::wstring &input, std::wstring &outPath);

struct AttachmentDiff {
  bool identical{false};
  uint64_t oldSize{0};
  uint64_t newSize{0};
  int64_t sizeDelta{0};
  bool oldIsText{false};
  bool newIsText{false};
  uint64_t oldLines{0};
  uint64_t newLines{0};
  int64_t lineDelta{0};
  uint64_t oldWords{0};
  uint64_t newWords{0};
  int64_t wordDelta{0};
};

AttachmentDiff CompareAttachments(const AttachmentItem &oldItem,
                                  const AttachmentItem &newItem) noexcept;

// Validates strict UTF-8 text and counts lines and words.
bool AnalyzeUtf8Text(const uint8_t *data, size_t len,
                     uint64_t &lineCount, uint64_t &wordCount) noexcept;

// Computes mandatory BLAKE2b integrity hash, optional search hashes, and text metrics.
bool BuildAttachment(const std::wstring &rawFilename,
                     const uint8_t *data, size_t len,
                     const HashOptions &hashOpts,
                     AttachmentItem &outItem,
                     std::wstring &errorOut);

// Loads a regular local file into an AttachmentItem, enforcing maxBytes.
bool LoadAttachmentFromFile(const std::filesystem::path &path,
                            uint64_t maxBytes,
                            const HashOptions &hashOpts,
                            AttachmentItem &outItem,
                            std::wstring &errorOut);

// Binary TLV serialization/deserialization for CItemData::ATTACHMENTS (0x1d).
bool SerializeAttachments(const AttachmentList &items, std::vector<uint8_t> &blobOut);
bool DeserializeAttachments(const uint8_t *blob, size_t blobLen, AttachmentList &itemsOut);

// Metadata-only deserialization (skips copying payload bytes and never re-hashes).
bool DeserializeAttachmentsMetadata(const uint8_t *blob, size_t blobLen,
                                    std::vector<AttachmentMetadata> &metaOut);

// Hex / Base64 utilities backed by libsodium.
std::string BytesToHex(const uint8_t *data, size_t len);
bool HexToDigest32(const std::string &hex, std::array<uint8_t, kDigestBytes> &out);
std::string EncodeBase64(const uint8_t *data, size_t len);
bool DecodeBase64(const std::string &b64, std::vector<uint8_t> &out);

// Strict Save-to-Disk Verification API
enum class SavePolicyDecision {
  Allowed,
  NeedsConfirmation, // outside $HOME or on network/FUSE filesystem
  Blocked            // symlink, /tmp, /var/tmp, /dev/shm, world-writable, non-user-owned, special file
};

struct SaveCheckResult {
  SavePolicyDecision decision{SavePolicyDecision::Blocked};
  bool targetExists{false};
  bool isOutsideHome{false};
  bool isRemoteOrFuse{false};
  std::wstring reason;
};

SaveCheckResult InspectSaveDestination(const std::filesystem::path &destPath);

bool SaveAttachmentVerified(const AttachmentItem &item,
                            const std::filesystem::path &destPath,
                            bool allowOutsideOrRemote,
                            bool allowOverwrite,
                            std::wstring &errorOut);

} // namespace PWSAttachment

#endif // LUMIMAJA_ATTACHMENT_H
