## Overview

**Lumimaja** is a Linux desktop password manager hardened with modern authenticated cryptography. All vault entries, notes, TOTP secrets, and metadata are encrypted in a single authenticated payload on disk (`LuM3` V3 format).

### Key Capabilities

- **Modern Cryptography:** Argon2id v1.3 key derivation with `libsodium` ChaCha20-Poly1305-IETF authenticated encryption and Unicode NFC passkey normalization.
- **TOTP 2FA & QR Codes:** RFC 6238 time-based one-time passwords with `otpauth://` URI import/export and QR code display.
- **Diceware Passphrases:** Cryptographically random passphrase generator with embedded English (EFF), German, and Latin wordlists.
- **Clipboard Safety:** Automatic clipboard clearing and `x-kde-passwordManagerHint` MIME hint to keep secrets out of clipboard managers.
- **Hardware & Desktop Integration:** Optional YubiKey HMAC-SHA1 challenge-response, X11 Autotype, system tray locking, and automatic Light/Dark mode with HiDPI vector icons.

## Security & Encryption

### Vault Cryptography

- **Key Derivation (KDF):** Argon2id v1.3 by default for new databases (Argon2d and Argon2i v1.3 are also supported when opening existing databases). Configure memory cost and pass count under **Options → Security**.
- **Authenticated Encryption (AEAD):** `libsodium` `crypto_aead_chacha20poly1305_ietf` encrypts and authenticates the entire vault payload so tampering is detected before decryption.
- **Passkey Handling:** Master passkeys are NFC-normalized via `utf8proc`. Sensitive buffers use secure memory allocation and are zeroized with `sodium_memzero` on exit.
- **Atomic Saves & Locks:** Vault saves write to a temporary file and atomically replace the target only after verification. A `.plk` lock file prevents concurrent writes from another instance.

### YubiKey Challenge-Response

When built with `ykpers-1` support, Lumimaja can combine your master passkey with a YubiKey HMAC-SHA1 challenge-response slot. Configure YubiKey slots under **Manage → YubiKey** and click the YubiKey button on the unlock or passphrase-change dialogs.

### Clipboard & Idle Locking

- Enable **Options → Security → Clear clipboard after timeout** to automatically wipe copied passwords and TOTP codes.
- Enable **Lock password database on idle** or **Lock on minimize** to protect an open vault when stepping away.

## Entries, TOTP & Passphrases

### Organizing Entries & Secure Notes

- Entries can be viewed as a **Nested Tree** (grouped by dot-separated group paths such as `Work.Email`) or a **Flattened List** (**View** menu).
- Use **Edit → Add Note** (`Ctrl+Shift+N`) to store passwordless **Secure Notes** (Group, Title, optional URL, Notes) with a dedicated note icon. Double-clicking a Note opens it directly for viewing/editing.
- Right-click any standard entry or note to convert between **Entry** and **Note** (converting an entry to a note warns which fields will be cleared and optionally appends non-secret fields to Notes).
- Use **Edit → Pin Entry** (`Ctrl+Shift+P`) or the entry context menu to pin frequently used entries (such as TOTP accounts). Pinned items appear in a virtual **Pinned** folder at the top of the tree, sorted first in List view, inside a collapsible **Pinned** quick-access strip with live TOTP countdowns and one-click copy buttons, and in the **System Tray → Pinned Entries** submenu. You can mask live TOTP codes in the strip under **Options → Display → Mask live TOTP codes in Pinned strip**.
- **Aliases** share the password of a base entry; **Shortcuts** mirror a base entry in another group.
- Tree icons highlight entries nearing password expiration (amber badge) and expired passwords (red badge).

### TOTP Two-Factor Authentication

- Open an entry and add a Base32 TOTP secret or paste an `otpauth://totp/...` URI.
- Copy the current 6/8-digit code from **Edit → Copy TOTP Auth Code to Clipboard** (`Ctrl+Shift+T`) or display a scannable QR code from the entry menu.

### Diceware Passphrases & Password Policies

- Generate high-entropy Diceware passphrases with selectable wordlist (English EFF, German, Latin), word count, separator, and capitalization.
- Define reusable character-set policies under **Manage → Password Policies** and assign them per entry or as the database default.

### Encrypted Attachments

- Attach one or more files to any **Entry** or **Secure Note** under the **Attachments** tab in the Edit dialog. Filenames and original absolute source paths are NFC-normalized via `utf8proc`, payloads are encrypted inside the `LuM3` vault, and UTF-8 text attachments precalculate line and word counts for display without opening the file. Entries and Notes containing attachments display dedicated Text and/or Binary attachment icons next to their icon in the Nested Tree view.
- Use **Refresh from Disk** next to **Add File...** to reload an attachment from its stored original path; Lumimaja compares the current attachment against the file on disk (showing byte-size differences for binary files, and size, line, and word count deltas for UTF-8 text files) before replacing it.
- Configure the maximum attachment file size (default `10 MiB`) and optional searchable hash recording (**SHA-256**, **BLAKE2b**, and **BLAKE3** when built with `libblake3`) under **Options → Security**. Recorded hashes and attachment filenames are matched directly by `Ctrl+F` search without re-hashing (including previously recorded BLAKE3 hashes even if Lumimaja is later built without `libblake3`).
- Small UTF-8 text attachments (up to `1 MiB`) can be previewed and copied safely in memory without writing temporary files to disk; Lumimaja remembers both the **Preview Text** window size and the **Attachments** list column widths across sessions.
- **Save As...** enforces strict destination checks: symlinks, special files, non-user-owned directories, world-writable directories, and `/tmp`, `/var/tmp`, `/dev/shm` are hard-blocked; paths outside `$HOME` or on network/FUSE mounts require explicit confirmation; files are written atomically with `0600` permissions, verified against their BLAKE2b integrity digest, `fsync`ed, and atomically renamed into place.

## Autotype

Autotype types credentials directly into the previously focused X11 window using `Xtst` (**Edit → Perform Autotype**, `Ctrl+T`).

### Common Autotype Tokens

- `\u` — Username
- `\p` — Password
- `\t` — Tab key
- `\n` or `\r` — Enter / Return key
- `\dNNN` — Set inter-key delay to `NNN` milliseconds
- `\wNNN` — Pause for `NNN` milliseconds (`\WNNN` pauses for `NNN` seconds)
- `\b` — Backspace
- `\\` — Literal backslash

The default Autotype sequence is `\u\t\p\n` and can be customized globally under **Options → Misc.** or per entry in the **Additional** tab.

## Import, Export & Backups

### Backups & Sync

- Configure automatic timestamped or numbered backups before saving under **Options → Backups**.
- Use **File → Merge**, **File → Compare**, and **File → Synchronize** to reconcile changes between two vault files safely.

### XML & Text Import / Export

- **XML Import / Export** validates against `lumimaja.xsd` via Xerces-C, preserving groups, policies, TOTP settings, and metadata.
- **Plain Text Import / Export** supports delimited fields for migration. Delete any exported plaintext or unencrypted XML files immediately after use.

## Appearance & Display

### Theme & HiDPI Icon Scaling

- Open **Options → Display → Appearance** to choose **Theme** (**Automatic (System)**, **Light**, or **Dark**). Automatic mode follows GTK3 and the XDG Desktop Portal color-scheme preference live.
- Use **Icon scale** (`75%`–`300%`) to resize toolbar, search bar, dragbar, tree view, system tray, and button vector icons immediately without restarting.
- Customize tree/list, password, and notes fonts via **View → Change Font** and **Options → Display → Notes Fonts**.
