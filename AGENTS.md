# AGENTS.md

Guidance for coding agents working in the **Lumimaja** repository.

## Project Overview

Lumimaja is a Linux desktop password manager written in C++17 using wxWidgets 3.2, derived from PasswordSafe and hardened with modern cryptography:

- **KDF:** Vendored Argon2 (`src/core/argon2/`, default Argon2id v1.3 for new databases; supports Argon2d/i/id v1.3).
- **Encryption:** `libsodium` AEAD `crypto_aead_chacha20poly1305_ietf` encrypting database records in a single authenticated payload (`LuM3` V3 format, documented in `docs/formatV3.txt`).
- **Unicode normalization:** Vendored `utf8proc` (`src/core/utf8proc.{c,h}`) for NFC normalization and master passkey validation.
- **Additional features:** TOTP (RFC 6238, `otpauth://` URI + QR code via `libqrencode`), Diceware passphrase generation (English EFF, German, and Latin wordlists embedded at build time), YubiKey HMAC-SHA1 challenge-response (`ykpers-1`), X11 autotype (`Xtst`/`X11`), clipboard auto-clear + `x-kde-passwordManagerHint` MIME hint, and XML import/export validated by Xerces-C.
- **License:** Artistic License 2.0 (`LICENSE`).

## Repository Layout

- `CMakeLists.txt` — Root build configuration; generates `build/version.h` (from `src/ui/wxWidgets/version.h.in`), `build/generated/*_wordlist.inc` (via `cmake/GenEffWordlist.cmake`), and `build/compile_commands.json`.
- `cmake/GenEffWordlist.cmake` — Build-time generator converting `src/core/{eff.v2,de-1296-v1,diceware_latin}.txt` into `constexpr std::array` tables for `PassphraseGen.cpp`.
- `src/core/` — Core vault logic, crypto, records (`ItemData`, `ItemField`), preferences (`PWSprefs`, `XMLprefs`), import/export (`CoreImpExp`), TOTP (`TotpCore`), passphrase generation (`PassphraseGen`), and file I/O (`PWSfile`, `PWSfileV3`).
  - `src/core/XML/` & `src/core/XML/Xerces/` — Xerces-C SAX2 XML import/validation handlers and secure memory manager (`XSecMemMgr`).
  - `src/core/core_st.{h,cpp}` — Core string resource table (originally generated from `src/core/core.rc2` via `src/core/rc2cpp.pl`).
  - **Vendored third-party code (do not lint or casually modify):**
    - `src/core/argon2/`
    - `src/core/pugixml/`
    - `src/core/utf8proc.c`, `src/core/utf8proc_data.c`, `src/core/utf8proc.h`
- `src/os/` & `src/os/linux/` — Platform abstraction layer (files, `.plk` lock files, RNG via `libsodium`, X11 autotype `xsendstring.*`/`KeySend.*`, YubiKey `PWYubi.*`, locale/UTF-8/time utilities).
- `src/ui/wxWidgets/` — wxWidgets 3.2 GUI (`PwsafeApp`, `PasswordSafeFrame`, `PWSTreeCtrl`, `PWSGrid`, `AddEditPropSheet`, `COptions`, `PassphraseGenDlg`, `PWSQRCodeDlg`, `SystemTray`, `PWSDragBar`, `PWSclipboard`).
- `src/test/` — CTest executables (`argon2_tests.cpp`, `totp_tests.cpp`, `passphrase_tests.cpp`) plus legacy unhooked test files.
- `xml/` — XSD schemas (`lumimaja.xsd`, `lumimaja_filter.xsd`) and XSLT stylesheets.
- `docs/` — Format specifications (`docs/formatV3.txt`), man page (`docs/lumimaja.1`), and design notes.
- `help/` — HTML help sources.
- `install/` — Desktop entry (`install/desktop/lumimaja.desktop`), packaging scripts (`deb/`, `rpm/`, `slackware/`, `macosx/`, `windows/`), and desktop PNG icon (`install/graphics/lumimaja.png`).

## GUI Icons & Graphics Locations

All in-application GUI icons are **compiled-in XPM C arrays** under `src/ui/wxWidgets/graphics/`:

- **Application & window icons:**
  - `src/ui/wxWidgets/graphics/pwsafe16.xpm`, `pwsafe32.xpm`, `pwsafe48.xpm` — Included in `src/ui/wxWidgets/pwsafeapp.cpp` to populate `PwsafeApp::m_appIcons` (`GetAppIcons()`), applied to top-level windows via `SetIcons(wxGetApp().GetAppIcons())` (`src/ui/wxWidgets/passwordsafeframe.cpp`, `src/ui/wxWidgets/safecombinationentry.cpp`). `PwsafeApp::OnInit()` also calls `SetClassName(wxT("lumimaja"))` to match `StartupWMClass=lumimaja` / Wayland `app_id` for Linux Alt-Tab and taskbar icons.
  - `src/ui/wxWidgets/graphics/cpane.xpm` — Dialog logo bitmap in `about.cpp`, `safecombinationentry.cpp`, and `safecombinationprompt.cpp` (and legacy fallback in `passwordsafeframe.cpp`).
  - `src/ui/wxWidgets/graphics/psafetxt.xpm` — Banner bitmap in `src/ui/wxWidgets/safecombinationentry.cpp`.
- **Main toolbar icons (`new/` modern and `classic/`):**
  - `src/ui/wxWidgets/graphics/toolbar/{new,classic}/*.xpm` — Mapped in `src/ui/wxWidgets/PwsToolbarButtons.h` (also referenced by `ManagePwdPolicies.cpp` and `SystemTray.cpp`).
- **Dragbar icons (`new/` and `classic/`):**
  - `src/ui/wxWidgets/graphics/dragbar/{new,classic}/*.xpm` — Mapped in `src/ui/wxWidgets/PWSDragBar.cpp`.
- **Find toolbar icons (`new/` and `classic/`):**
  - `src/ui/wxWidgets/graphics/findtoolbar/{new,classic}/*.xpm` — Mapped in `src/ui/wxWidgets/PasswordSafeSearch.cpp`.
- **Tree view item/status icons:**
  - `src/ui/wxWidgets/graphics/{node,normal,normal_warn,normal_exp,alias,abase,abase_warn,abase_exp,shortcut,sbase,sbase_warn,sbase_exp}.xpm` — Loaded into the tree `wxImageList` in `src/ui/wxWidgets/PWStree.cpp`.
- **System tray & tray menu icons:**
  - `src/ui/wxWidgets/graphics/{tray,tray_blue,tray_white,tray_yellow,locked_tray,unlocked_tray,about,exit,lock,unlock}.xpm` — Loaded in `src/ui/wxWidgets/SystemTray.cpp`.
- **Control-specific buttons:**
  - `src/ui/wxWidgets/graphics/Yubikey-button.xpm` (`safecombinationentry.cpp`, `safecombinationsetup.cpp`, `safecombinationchange.cpp`, `safecombinationprompt.cpp`) and `vkbd.xpm` (`ExternalKeyboardButton.cpp`).
- **Linux desktop / packaging icon & desktop entry:**
  - `install/graphics/lumimaja.png` (256x256 PNG) and `install/desktop/lumimaja.desktop` (`Icon=lumimaja`, `StartupWMClass=lumimaja`) — Installed by `cmake --install` to `<prefix>/share/icons/hicolor/256x256/apps/lumimaja.png` and `<prefix>/share/applications/lumimaja.desktop` (and referenced by `install/deb/`, `install/rpm/`, and `install/slackware/`).

## Dependencies

- CMake, C++17 compiler (GCC or Clang)
- wxWidgets 3.2 (`wx-config-3.2`, components `adv`, `base`, `core`, `html`)
- `gtk+-3.0` (GTK3 + GIO/GDBus, used for automatic dark/light mode and XDG Desktop Portal color-scheme integration)
- `libsodium` (required)
- `XercesC` (required)
- `libuuid`, `libXtst`, `libX11`, `Threads` (required on Linux)
- `libqrencode` (enabled by default; disable with `-DNO_QR=ON`)
- `ykpers-1` (auto-detected; disable with `-DNO_YUBI=1`)

## Build, Test & Verification Commands

Build directory convention: `build/` (ignored in `.gitignore`). Never inspect or commit contents of `build/` or `.cache/`.

### Configure & Build

```bash
# Release build (LTO, hardening flags, PR_SET_DUMPABLE=0, RELRO/NOW/PIE)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# Debug build (-Og -gdwarf-5 -fsanitize=address; ptrace/core dumps allowed)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j

# Optional build flags
cmake -S . -B build -DNO_YUBI=1 -DNO_QR=ON
cmake -S . -B build -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
```

### Tests

```bash
ctest --test-dir build --output-on-failure
```

Current CTest targets: `argon2_tests`, `totp_tests`, `passphrase_tests`.

### Static Analysis (`clang-tidy`)

`CMakeLists.txt` sets `CMAKE_EXPORT_COMPILE_COMMANDS=ON`, producing `build/compile_commands.json` on configure. `.clang-tidy` enables all `clang-analyzer-*` checks, high-signal `bugprone-*` and `performance-*` checks, `modernize-use-scoped-lock`, and bug/hygiene `readability-*` checks, while excluding vendored headers (`argon2`, `pugixml`, `utf8proc.h`).

```bash
# Check specific edited file(s)
clang-tidy -p build src/core/PWSfileV3.cpp

# Full first-party scan (excludes vendored argon2, pugixml, utf8proc)
run-clang-tidy -p build -quiet '(^|/)src/(core/(?!(argon2|pugixml)/|utf8proc\.c$)|os/|ui/|test/)'
```

### Structural Code Search (`ast-grep`)

`sgconfig.yml` maps `.h` and other C++ header extensions to C++, so `ast-grep` scans both `.cpp` and `.h` files cleanly:

```bash
ast-grep outline src/core/TotpCore.h
ast-grep run -l cpp -p '<pattern>' --heading never --color never src/
```

### Binary Hardening Check

```bash
checksec --file=build/lumimaja
```

## Coding & Security Guidelines

- **Secret handling & zeroization:**
  - Store sensitive values (passkeys, passwords, TOTP keys, raw plaintext buffers) in `StringX` (backed by `S_Alloc::SecureAlloc`) or explicitly wiped buffers.
  - Zeroize secret buffers with `sodium_memzero` or `trashMemory` on every exit path (including errors/exceptions) and avoid unnecessary copies of `StringX` or `CItemData`.
  - Release builds disable ptrace/core dumps (`PR_SET_DUMPABLE`); keep sensitive material out of logs and error messages.
- **Database format & XML compatibility:**
  - `PWSfileV3` writes atomically to a temporary file and calls `AbortClose()` on error/destruction to discard uncommitted writes.
  - Keep changes to V3 fields, preferences, or XML import/export synchronized with `docs/formatV3.txt`, `xml/lumimaja.xsd`, and `src/test/{argon2,totp,passphrase}_tests.cpp`.
- **C++ safety:**
  - Prefer RAII (`std::vector`, `std::unique_ptr`, `std::scoped_lock`) over raw `new`/`delete`.
  - Pair `wxASSERT`/`ASSERT` with runtime bounds/null checks so Release builds (where asserts compile out) remain memory-safe.
  - Keep all edited first-party files warning-free under `clang-tidy -p build <file>`.
- **wxWidgets UI notes:**
  - Several dialogs contain legacy DialogBlocks markers (`////@begin ...` / `////@end ...`); keep localized edits consistent with surrounding sizer and event-table conventions.
- **Git commits:**
  - Use Conventional Commits (`feat(scope): ...`, `fix(scope): ...`, `refactor(scope): ...`, `chore(scope): ...`, `docs(scope): ...`).
