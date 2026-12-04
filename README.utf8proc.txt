** User-visible changes from miniutf to utf8proc

No visible change for almost all users: Printable ASCII, standard
European/Cyrillic/Greek/Arabic/Hebrew/CJK/Hangul characters, and emojis work
identically, and existing vaults using them unlock without issue.

Accidental pasted control characters are blocked: Users can no longer include
C0/C1 control characters such as Tab (U+0009), Line Feed (U+000A), Carriage
Return (U+000D), NUL (U+0000), DEL (U+007F), or U+0080–U+009F (including NEL
U+0085), preventing hard-to-diagnose copy-paste login failures.

Consistent cross-platform handling of newer Unicode scripts: Passwords using
scripts or combining marks introduced after 2013 now normalize consistently
across macOS (NFD) and Windows/Linux (NFC).

Reduced secret exposure in RAM: Moving off miniutf eliminates unwiped internal
std::string/std::u32string heap allocations during normalization.

** Codepoints Where Verification or Output Changes

Control characters (U+0000–U+001F, U+007F–U+009F): Previously accepted and
hashed as-is by miniutf; now rejected when creating or changing a master
passphrase (kept accepted in ConvertStringNFC so existing vaults remain
decryptable).

Non-ASCII space separators (category Zs, e.g., U+00A0 NBSP, U+2000–U+200A,
U+202F, U+205F, U+3000 Ideographic Space): Mapped to ASCII space (U+0020) in
ConvertStringNFC prior to NFC normalization.

Combining marks added after Unicode 6.3.0 (Unicode 7.0 through 18.0): Dropbox's
miniutf uses Unicode 6.3.0 tables, while utf8proc 2.12.0 supports Unicode 18.0.

miniutf treated post-2013 combining marks as canonical combining class 0
(starters) and did not reorder them; utf8proc reorders stacked marks involving
them into canonical order, which changes the resulting UTF-8 bytes and breaks
verification for any existing password containing those marks in non-canonical
order.

Decomposable characters added after Unicode 6.3.0: Characters newly encoded in
Unicode 7.0–18.0 that have canonical decompositions (including post-2013
composition exclusions) were passed through untouched by miniutf, whereas
utf8proc normalizes them to their canonical NFC sequence, changing the hashed
bytes.

** New Master Passphrase Rules and UAX #15 Stability (UTF8PROC_REJECTNA)

To keep vault decryption strictly backward-compatible while preventing fragile
or future-unstable passphrases, ValidateNewPasskey() is enforced only during
master passphrase creation and change (CSafeCombinationSetup and
CSafeCombinationChange), not inside ConvertStringNFC():

- UTF8PROC_CATEGORY_CC: C0/C1 control characters (NUL, \t, \r, \n, DEL, U+0080–U+009F)
- UTF8PROC_CATEGORY_CO: Private Use Area (U+E000–U+F8FF, U+F0000–U+FFFFD, U+100000–U+10FFFD)
- UTF8PROC_CATEGORY_ZL / UTF8PROC_CATEGORY_ZP: Line/Paragraph Separators (U+2028, U+2029)
- Permanent Unicode noncharacters: (cp >= 0xFDD0 && cp <= 0xFDEF) || ((cp & 0xFFFE) == 0xFFFE)
- UTF8PROC_CATEGORY_CN: Unassigned code points (UTF8PROC_REJECTNA policy)

Why UTF8PROC_REJECTNA is enforced on creation/change:
Unicode Standard Annex #15 (UAX #15) guarantees that the NFC normalization of
any string containing only assigned Unicode code points will never change in
future Unicode versions. Unassigned code points (category Cn) have no such
guarantee—a future Unicode version could assign a code point with a canonical
decomposition/composition rule, altering Argon2 input after an utf8proc upgrade.

ValidateNewPasskey() rejects UTF8PROC_CATEGORY_CN (the exact condition checked
by utf8proc_decompose_char() under UTF8PROC_REJECTNA) for airtight UAX #15
stability on new and changed passphrases, while ConvertStringNFC() omits
UTF8PROC_REJECTNA so existing vaults (and vaults using code points assigned in
a newer Unicode version than the reader) remain decryptable.
