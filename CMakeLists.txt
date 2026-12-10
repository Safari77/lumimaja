cmake_minimum_required(VERSION 3.21)

project(lumimaja
  VERSION 0.99
  DESCRIPTION "Password manager with Argon2 KDF and libsodium AEAD encryption"
  LANGUAGES CXX C
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

include(GNUInstallDirs)
include(CTest)
include(CheckCXXCompilerFlag)
include(CheckCXXSourceCompiles)
include(CheckIPOSupported)

option(NO_YUBI "Disable YubiKey support" OFF)
option(NO_QR "Disable QR code support" OFF)
option(NO_BLAKE3 "Disable BLAKE3 attachment hashing support" OFF)
option(LUMIMAJA_NATIVE_ARCH "Optimize Release builds for the host CPU (-march=native)" ON)
set(LUMIMAJA_VERSION_STRING "" CACHE STRING "Override displayed application version string (defaults to git describe)")

check_ipo_supported(RESULT LUMIMAJA_IPO_SUPPORTED OUTPUT _lumimaja_ipo_error)
if(NOT LUMIMAJA_IPO_SUPPORTED)
  message(STATUS "IPO/LTO not supported: ${_lumimaja_ipo_error}")
endif()

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
find_package(XercesC REQUIRED)

pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
pkg_check_modules(UUID REQUIRED IMPORTED_TARGET uuid)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
pkg_check_modules(XTST REQUIRED IMPORTED_TARGET xtst)
pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)

if(NOT NO_YUBI)
  pkg_check_modules(YKPERS IMPORTED_TARGET ykpers-1)
  if(NOT YKPERS_FOUND)
    message(STATUS "YubiKey support disabled (ykpers-1 not found)")
  endif()
else()
  set(YKPERS_FOUND FALSE)
  message(STATUS "YubiKey support disabled (-DNO_YUBI=ON)")
endif()

if(NOT NO_QR)
  pkg_check_modules(QRENCODE REQUIRED IMPORTED_TARGET libqrencode)
else()
  message(STATUS "QR code support disabled (-DNO_QR=ON)")
endif()

set(LUMIMAJA_HAVE_BLAKE3 FALSE)
if(NOT NO_BLAKE3)
  pkg_check_modules(BLAKE3 IMPORTED_TARGET libblake3)
  if(BLAKE3_FOUND)
    set(LUMIMAJA_HAVE_BLAKE3 TRUE)
    message(STATUS "BLAKE3 support enabled (libblake3 via pkg-config)")
  else()
    find_path(BLAKE3_INCLUDE_DIR NAMES blake3.h)
    find_library(BLAKE3_LIBRARY NAMES blake3)
    if(BLAKE3_INCLUDE_DIR AND BLAKE3_LIBRARY)
      set(LUMIMAJA_HAVE_BLAKE3 TRUE)
      message(STATUS "BLAKE3 support enabled (${BLAKE3_LIBRARY})")
    else()
      message(STATUS "BLAKE3 hashing disabled (libblake3 not found; recorded BLAKE3 hashes remain searchable)")
    endif()
  endif()
else()
  message(STATUS "BLAKE3 hashing disabled (-DNO_BLAKE3=ON; recorded BLAKE3 hashes remain searchable)")
endif()

if(NOT DEFINED wxWidgets_CONFIG_EXECUTABLE)
  find_program(wxWidgets_CONFIG_EXECUTABLE NAMES wx-config-3.2 wx-config)
endif()
find_package(wxWidgets 3.2 COMPONENTS adv base core html REQUIRED)

add_library(lumimaja_wxwidgets INTERFACE)
target_include_directories(lumimaja_wxwidgets SYSTEM INTERFACE ${wxWidgets_INCLUDE_DIRS})
target_compile_definitions(lumimaja_wxwidgets INTERFACE
  ${wxWidgets_DEFINITIONS}
  $<$<CONFIG:Debug>:${wxWidgets_DEFINITIONS_DEBUG}>
)
if(wxWidgets_CXX_FLAGS)
  separate_arguments(_lumimaja_wx_cxx_flags UNIX_COMMAND "${wxWidgets_CXX_FLAGS}")
  target_compile_options(lumimaja_wxwidgets INTERFACE
    $<$<COMPILE_LANGUAGE:CXX>:${_lumimaja_wx_cxx_flags}>
  )
endif()
target_link_libraries(lumimaja_wxwidgets INTERFACE ${wxWidgets_LIBRARIES})

# ---------------------------------------------------------------------------
# Platform & compiler capability checks
# ---------------------------------------------------------------------------

check_cxx_source_compiles("
#include <sys/prctl.h>
int main() { prctl(PR_SET_DUMPABLE, 0); return 0; }
" HAVE_PR_SET_DUMPABLE)

if(APPLE)
  check_cxx_source_compiles("
#include <sys/types.h>
#include <sys/ptrace.h>
int main() { ptrace(PT_DENY_ATTACH, 0, 0, 0); return 0; }
" HAVE_PT_DENY_ATTACH)
endif()

check_cxx_compiler_flag("-fcf-protection=full" HAVE_FCF_PROTECTION_FULL)
check_cxx_compiler_flag("-fstack-clash-protection" HAVE_FSTACK_CLASH_PROTECTION)

# ---------------------------------------------------------------------------
# Shared build settings (target-based; no global flag mutation)
# ---------------------------------------------------------------------------

add_library(lumimaja_build_settings INTERFACE)
target_compile_features(lumimaja_build_settings INTERFACE cxx_std_17)

target_compile_definitions(lumimaja_build_settings INTERFACE
  A2_VISCTL=1
  USE_XML_LIBRARY=XERCES
  WCHAR_INCOMPATIBLE_XMLCH
  $<$<CONFIG:Debug>:_DEBUG>
  $<$<CONFIG:Debug>:DEBUG>
  $<$<CONFIG:Release>:_FORTIFY_SOURCE=3>
)

if(HAVE_PR_SET_DUMPABLE)
  target_compile_definitions(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:HAVE_PR_SET_DUMPABLE>
  )
endif()
if(HAVE_PT_DENY_ATTACH)
  target_compile_definitions(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:HAVE_PT_DENY_ATTACH>
  )
endif()
if(NOT YKPERS_FOUND)
  target_compile_definitions(lumimaja_build_settings INTERFACE NO_YUBI)
endif()
if(NO_QR)
  target_compile_definitions(lumimaja_build_settings INTERFACE NO_QR)
endif()
if(LUMIMAJA_HAVE_BLAKE3)
  target_compile_definitions(lumimaja_build_settings INTERFACE HAVE_BLAKE3)
endif()

target_compile_options(lumimaja_build_settings INTERFACE
  $<$<CONFIG:Debug>:-gdwarf-5>
  $<$<CONFIG:Debug>:-Og>
  $<$<CONFIG:Debug>:-fno-omit-frame-pointer>
  $<$<CONFIG:Debug>:-fsanitize=address>
  $<$<CONFIG:Release>:-gdwarf-5>
  $<$<CONFIG:Release>:-fstack-protector-strong>
  $<$<CONFIG:Release>:--param=ssp-buffer-size=4>
)
if(LUMIMAJA_NATIVE_ARCH)
  target_compile_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-march=native>
  )
endif()
if(HAVE_FCF_PROTECTION_FULL)
  target_compile_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-fcf-protection=full>
  )
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  target_compile_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-fsanitize=safe-stack>
  )
  target_link_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-fsanitize=safe-stack>
  )
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND HAVE_FSTACK_CLASH_PROTECTION)
  target_compile_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-fstack-clash-protection>
  )
endif()

target_link_options(lumimaja_build_settings INTERFACE
  $<$<CONFIG:Debug>:-fsanitize=address>
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(lumimaja_build_settings INTERFACE
    $<$<CONFIG:Release>:-Wl,-z,relro>
    $<$<CONFIG:Release>:-Wl,-z,now>
    $<$<CONFIG:Release>:-pie>
  )
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Release")
  message(STATUS "Release hardening enabled (RELRO/NOW/PIE, fortify, ptrace disabled if supported)")
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
  message(STATUS "Debug build enabled (AddressSanitizer; ptrace and core dumps allowed)")
endif()

# ---------------------------------------------------------------------------
# Generated files
# ---------------------------------------------------------------------------

set(_lumimaja_version_cmd
  "${CMAKE_COMMAND}"
  "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
  "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/ui/wxWidgets/version.h.in"
  "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/version.h"
  "-DFALLBACK_VERSION=v${PROJECT_VERSION}"
  "-Dlumimaja_VERSION_MAJOR=${lumimaja_VERSION_MAJOR}"
  "-Dlumimaja_VERSION_MINOR=${lumimaja_VERSION_MINOR}"
  "-DVERSION_OVERRIDE=${LUMIMAJA_VERSION_STRING}"
  -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenVersionHeader.cmake"
)

# Generate version.h immediately at configure time (for tooling/IDEs) and refresh on each build
# (configure_file only rewrites version.h when its contents change).
execute_process(COMMAND ${_lumimaja_version_cmd} RESULT_VARIABLE _lumimaja_version_rc)
if(NOT _lumimaja_version_rc EQUAL 0)
  message(FATAL_ERROR "Failed to generate version.h")
endif()

add_custom_target(lumimaja_version ALL
  COMMAND ${_lumimaja_version_cmd}
  BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/version.h"
  COMMENT "Updating version.h"
  VERBATIM
)

function(lumimaja_add_wordlist OUT_LIST INPUT_REL OUTPUT_NAME ARRAY_NAME COMMENT_TEXT)
  set(_input "${CMAKE_CURRENT_SOURCE_DIR}/${INPUT_REL}")
  set(_output "${CMAKE_CURRENT_BINARY_DIR}/generated/${OUTPUT_NAME}")
  add_custom_command(
    OUTPUT "${_output}"
    COMMAND "${CMAKE_COMMAND}"
            "-DINPUT=${_input}"
            "-DOUTPUT=${_output}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenEffWordlist.cmake"
    DEPENDS "${_input}"
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenEffWordlist.cmake"
    COMMENT "${COMMENT_TEXT}"
    VERBATIM
  )
  set(_list "${${OUT_LIST}}")
  list(APPEND _list "${_output}")
  set(${OUT_LIST} "${_list}" PARENT_SCOPE)
endfunction()

set(LUMIMAJA_GENERATED_WORDLISTS)
lumimaja_add_wordlist(LUMIMAJA_GENERATED_WORDLISTS
  src/core/eff.v2.txt eff_wordlist.inc kEffWordlist
  "Generating English EFF wordlist table from src/core/eff.v2.txt"
)
lumimaja_add_wordlist(LUMIMAJA_GENERATED_WORDLISTS
  src/core/de-1296-v1.txt de_wordlist.inc kDeWordlist
  "Generating German wordlist table from src/core/de-1296-v1.txt"
)
lumimaja_add_wordlist(LUMIMAJA_GENERATED_WORDLISTS
  src/core/diceware_latin.txt latin_wordlist.inc kLatinWordlist
  "Generating Latin Diceware wordlist table from src/core/diceware_latin.txt"
)

function(lumimaja_add_binary_resource OUT_LIST INPUT_REL OUTPUT_NAME ARRAY_NAME COMMENT_TEXT)
  set(_input "${CMAKE_CURRENT_SOURCE_DIR}/${INPUT_REL}")
  set(_output "${CMAKE_CURRENT_BINARY_DIR}/generated/${OUTPUT_NAME}")
  add_custom_command(
    OUTPUT "${_output}"
    COMMAND "${CMAKE_COMMAND}"
            "-DINPUT=${_input}"
            "-DOUTPUT=${_output}"
            "-DARRAY_NAME=${ARRAY_NAME}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenBinaryResource.cmake"
    DEPENDS "${_input}"
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenBinaryResource.cmake"
    COMMENT "${COMMENT_TEXT}"
    VERBATIM
  )
  set(_list "${${OUT_LIST}}")
  list(APPEND _list "${_output}")
  set(${OUT_LIST} "${_list}" PARENT_SCOPE)
endfunction()

set(LUMIMAJA_GENERATED_UI_ASSETS)
lumimaja_add_binary_resource(LUMIMAJA_GENERATED_UI_ASSETS
  install/graphics/lumimaja.png lumimaja_logo_png.inc kLumimajaLogoPng
  "Embedding application logo from install/graphics/lumimaja.png"
)

set(LUMIMAJA_SVG_ICON_NAMES
  case-sensitive
  chevrons-down
  chevrons-up
  clipboard-x
  eraser
  file-plus
  file-text
  folder
  folder-open
  folder-x
  globe
  globe-play
  help-circle
  info
  key-round
  keyboard
  lock
  log-out
  mail
  note-plus
  pencil
  pin
  plus-circle
  save
  search
  settings
  sliders-horizontal
  sticky-note
  trash
  tray-closed
  tray-locked
  tray-unlocked
  tree-abase
  tree-abase-exp
  tree-abase-warn
  tree-alias
  tree-att-binary
  tree-att-text
  tree-entry
  tree-entry-exp
  tree-entry-warn
  tree-folder
  tree-note
  tree-pinned
  tree-sbase
  tree-sbase-exp
  tree-sbase-warn
  tree-shortcut
  type
  unlock
  user
  x
  yubikey
)

set(_lumimaja_svg_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/wxWidgets/graphics/svg")
set(_lumimaja_svg_deps "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenSvgCatalog.cmake")
foreach(_svg_name IN LISTS LUMIMAJA_SVG_ICON_NAMES)
  list(APPEND _lumimaja_svg_deps "${_lumimaja_svg_dir}/${_svg_name}.svg")
endforeach()

set(_lumimaja_svg_catalog "${CMAKE_CURRENT_BINARY_DIR}/generated/icon_svg_catalog.inc")
add_custom_command(
  OUTPUT "${_lumimaja_svg_catalog}"
  COMMAND "${CMAKE_COMMAND}"
          "-DSVG_DIR=${_lumimaja_svg_dir}"
          "-DOUTPUT=${_lumimaja_svg_catalog}"
          "-DSVG_NAMES=${LUMIMAJA_SVG_ICON_NAMES}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenSvgCatalog.cmake"
  DEPENDS ${_lumimaja_svg_deps}
  COMMENT "Embedding vector SVG icon catalog from src/ui/wxWidgets/graphics/svg/"
  VERBATIM
)
list(APPEND LUMIMAJA_GENERATED_UI_ASSETS "${_lumimaja_svg_catalog}")

set(_lumimaja_help_content "${CMAKE_CURRENT_BINARY_DIR}/generated/help_content.inc")
add_custom_command(
  OUTPUT "${_lumimaja_help_content}"
  COMMAND "${CMAKE_COMMAND}"
          "-DINPUT_MD=${CMAKE_CURRENT_SOURCE_DIR}/docs/user-guide.md"
          "-DOUTPUT=${_lumimaja_help_content}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenHelpContent.cmake"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/docs/user-guide.md"
          "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenHelpContent.cmake"
  COMMENT "Generating embedded HTML help guide from docs/user-guide.md"
  VERBATIM
)
list(APPEND LUMIMAJA_GENERATED_UI_ASSETS "${_lumimaja_help_content}")

# ---------------------------------------------------------------------------
# Core OBJECT library (avoids gcc-ar LTO segfault on static archives)
# ---------------------------------------------------------------------------

set(LUMIMAJA_CORE_SRCS
  src/core/Attachment.cpp
  src/core/CheckVersion.cpp
  src/core/Command.cpp
  src/core/CoreImpExp.cpp
  src/core/CoreOtherDB.cpp
  src/core/ExpiredList.cpp
  src/core/ItemData.cpp
  src/core/ItemField.cpp
  src/core/Match.cpp
  src/core/PWCharPool.cpp
  src/core/PWHistory.cpp
  src/core/PWPolicy.cpp
  src/core/PWSAuxParse.cpp
  src/core/PWSFilters.cpp
  src/core/PWSLog.cpp
  src/core/PWScore.cpp
  src/core/PWSdirs.cpp
  src/core/PWSfile.cpp
  src/core/PWSfileV3.cpp
  src/core/PWSprefs.cpp
  src/core/PWSrand.cpp
  src/core/PWStime.cpp
  src/core/PassphraseGen.cpp
  src/core/Report.cpp
  src/core/StringX.cpp
  src/core/SysInfo.cpp
  src/core/TotpCore.cpp
  src/core/UTF8Conv.cpp
  src/core/UnknownField.cpp
  src/core/Util.cpp
  src/core/VerifyFormat.cpp
  src/core/XML/XMLFileHandlers.cpp
  src/core/XML/XMLFileValidation.cpp
  src/core/XML/Xerces/XFileSAX2Handlers.cpp
  src/core/XML/Xerces/XFileValidator.cpp
  src/core/XML/Xerces/XFileXMLProcessor.cpp
  src/core/XML/Xerces/XFilterSAX2Handlers.cpp
  src/core/XML/Xerces/XFilterXMLProcessor.cpp
  src/core/XML/Xerces/XSecMemMgr.cpp
  src/core/XMLprefs.cpp
  src/core/argon2/argon2.c
  src/core/argon2/blake2/blake2b.c
  src/core/argon2/core.c
  src/core/argon2/encoding.c
  src/core/argon2/opt.c
  src/core/argon2/thread.c
  src/core/core_st.cpp
  src/core/pugixml/pugixml.cpp
  src/core/utf8proc.c
  src/os/linux/KeySend.cpp
  src/os/linux/UUID.cpp
  src/os/linux/debug.cpp
  src/os/linux/dir.cpp
  src/os/linux/env.cpp
  src/os/linux/file.cpp
  src/os/linux/logit.cpp
  src/os/linux/mem.cpp
  src/os/linux/pws_str.cpp
  src/os/linux/pws_time.cpp
  src/os/linux/rand.cpp
  src/os/linux/registry.cpp
  src/os/linux/run.cpp
  src/os/linux/sleep.cpp
  src/os/linux/unicode2keysym.cpp
  src/os/linux/utf8conv.cpp
  src/os/linux/xsendstring.cpp
)

add_library(lumimaja_core OBJECT
  ${LUMIMAJA_CORE_SRCS}
  ${LUMIMAJA_GENERATED_WORDLISTS}
)
target_compile_definitions(lumimaja_core PRIVATE UTF8PROC_STATIC)
target_include_directories(lumimaja_core
  PUBLIC
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/wxWidgets"
  PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_link_libraries(lumimaja_core
  PUBLIC
    lumimaja_build_settings
    lumimaja_wxwidgets
    XercesC::XercesC
    PkgConfig::SODIUM
    PkgConfig::UUID
    PkgConfig::X11
    PkgConfig::XTST
    Threads::Threads
)
if(LUMIMAJA_HAVE_BLAKE3)
  if(BLAKE3_FOUND)
    target_link_libraries(lumimaja_core PUBLIC PkgConfig::BLAKE3)
  else()
    target_include_directories(lumimaja_core PRIVATE "${BLAKE3_INCLUDE_DIR}")
    target_link_libraries(lumimaja_core PUBLIC "${BLAKE3_LIBRARY}")
  endif()
endif()
if(LUMIMAJA_IPO_SUPPORTED)
  set_target_properties(lumimaja_core PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

# ---------------------------------------------------------------------------
# Main GUI executable
# ---------------------------------------------------------------------------

set(LUMIMAJA_UI_SRCS
  src/ui/wxWidgets/AdvancedSelectionDlg.cpp
  src/ui/wxWidgets/CompareDlg.cpp
  src/ui/wxWidgets/ComparisonGridTable.cpp
  src/ui/wxWidgets/DbSelectionPanel.cpp
  src/ui/wxWidgets/ExportTextWarningDlg.cpp
  src/ui/wxWidgets/ExternalKeyboardButton.cpp
  src/ui/wxWidgets/HelpDialog.cpp
  src/ui/wxWidgets/IconProvider.cpp
  src/ui/wxWidgets/ImportTextDlg.cpp
  src/ui/wxWidgets/ImportXmlDlg.cpp
  src/ui/wxWidgets/ManagePwdPolicies.cpp
  src/ui/wxWidgets/MergeDlg.cpp
  src/ui/wxWidgets/OpenFilePickerValidator.cpp
  src/ui/wxWidgets/PWSDragBar.cpp
  src/ui/wxWidgets/PWSgrid.cpp
  src/ui/wxWidgets/PWSgridtable.cpp
  src/ui/wxWidgets/PWStree.cpp
  src/ui/wxWidgets/PassphraseGenDlg.cpp
  src/ui/wxWidgets/PasswordPolicy.cpp
  src/ui/wxWidgets/PasswordSafeSearch.cpp
  src/ui/wxWidgets/PinnedStripPanel.cpp
  src/ui/wxWidgets/PwsSync.cpp
  src/ui/wxWidgets/RUEList.cpp
  src/ui/wxWidgets/SafeCombinationCtrl.cpp
  src/ui/wxWidgets/SelectionCriteria.cpp
  src/ui/wxWidgets/SizeRestrictedPanel.cpp
  src/ui/wxWidgets/SystemTray.cpp
  src/ui/wxWidgets/ThemeManager.cpp
  src/ui/wxWidgets/TimedTaskChain.cpp
  src/ui/wxWidgets/ViewReport.cpp
  src/ui/wxWidgets/about.cpp
  src/ui/wxWidgets/addeditpropsheet.cpp
  src/ui/wxWidgets/createshortcutdlg.cpp
  src/ui/wxWidgets/deleteconfirmation.cpp
  src/ui/wxWidgets/dragbar.cpp
  src/ui/wxWidgets/editshortcut.cpp
  src/ui/wxWidgets/fieldselectiondlg.cpp
  src/ui/wxWidgets/fieldselectionpanel.cpp
  src/ui/wxWidgets/guiinfo.cpp
  src/ui/wxWidgets/mainEdit.cpp
  src/ui/wxWidgets/mainManage.cpp
  src/ui/wxWidgets/optionspropsheet.cpp
  src/ui/wxWidgets/passwordsafeframe.cpp
  src/ui/wxWidgets/properties.cpp
  src/ui/wxWidgets/pwsafeapp.cpp
  src/ui/wxWidgets/pwsclip.cpp
  src/ui/wxWidgets/pwsmenushortcuts.cpp
  src/ui/wxWidgets/safecombinationchange.cpp
  src/ui/wxWidgets/safecombinationentry.cpp
  src/ui/wxWidgets/safecombinationprompt.cpp
  src/ui/wxWidgets/safecombinationsetup.cpp
  src/ui/wxWidgets/version.cpp
  src/ui/wxWidgets/wxutils.cpp
)

if(YKPERS_FOUND)
  list(APPEND LUMIMAJA_UI_SRCS
    src/os/linux/PWYubi.cpp
    src/ui/wxWidgets/YubiMixin.cpp
    src/ui/wxWidgets/yubicfg.cpp
  )
endif()

if(NOT NO_QR)
  list(APPEND LUMIMAJA_UI_SRCS
    src/ui/wxWidgets/pwsqrcodedlg.cpp
    src/ui/wxWidgets/pwsqrencode.cpp
  )
endif()

add_executable(lumimaja ${LUMIMAJA_UI_SRCS} ${LUMIMAJA_GENERATED_UI_ASSETS})
add_dependencies(lumimaja lumimaja_version)
target_include_directories(lumimaja PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(lumimaja PRIVATE lumimaja_core PkgConfig::GTK3)
if(YKPERS_FOUND)
  target_link_libraries(lumimaja PRIVATE PkgConfig::YKPERS)
endif()
if(NOT NO_QR)
  target_link_libraries(lumimaja PRIVATE PkgConfig::QRENCODE)
endif()
if(LUMIMAJA_IPO_SUPPORTED)
  set_target_properties(lumimaja PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

install(TARGETS lumimaja RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/install/graphics/lumimaja.png"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps"
)
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/install/desktop/lumimaja.desktop"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
)
install(CODE "
  if(NOT DEFINED ENV{DESTDIR} OR \"\$ENV{DESTDIR}\" STREQUAL \"\")
    find_program(_gtk_update_icon_cache gtk-update-icon-cache)
    if(_gtk_update_icon_cache)
      execute_process(
        COMMAND \"\${_gtk_update_icon_cache}\" -q -t -f \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/icons/hicolor\"
        RESULT_VARIABLE _icon_cache_rc
      )
    endif()
  endif()
")

# ---------------------------------------------------------------------------
# Unit tests
# ---------------------------------------------------------------------------

function(lumimaja_add_test TEST_NAME TEST_SRC)
  add_executable(${TEST_NAME} "${TEST_SRC}")
  target_link_libraries(${TEST_NAME} PRIVATE lumimaja_core)
  if(LUMIMAJA_IPO_SUPPORTED)
    set_target_properties(${TEST_NAME} PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
  add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
endfunction()

if(BUILD_TESTING)
  lumimaja_add_test(argon2_tests src/test/argon2_tests.cpp)
  lumimaja_add_test(totp_tests src/test/totp_tests.cpp)
  target_compile_definitions(totp_tests PRIVATE
    LUMIMAJA_XSD_PATH="${CMAKE_CURRENT_SOURCE_DIR}/xml/lumimaja.xsd"
  )
  lumimaja_add_test(notes_tests src/test/notes_tests.cpp)
  target_compile_definitions(notes_tests PRIVATE
    LUMIMAJA_XSD_PATH="${CMAKE_CURRENT_SOURCE_DIR}/xml/lumimaja.xsd"
  )
  lumimaja_add_test(pinned_tests src/test/pinned_tests.cpp)
  target_compile_definitions(pinned_tests PRIVATE
    LUMIMAJA_XSD_PATH="${CMAKE_CURRENT_SOURCE_DIR}/xml/lumimaja.xsd"
  )
  lumimaja_add_test(attachment_tests src/test/attachment_tests.cpp)
  target_compile_definitions(attachment_tests PRIVATE
    LUMIMAJA_XSD_PATH="${CMAKE_CURRENT_SOURCE_DIR}/xml/lumimaja.xsd"
    LUMIMAJA_TEST_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}"
  )
  lumimaja_add_test(passphrase_tests src/test/passphrase_tests.cpp)
  lumimaja_add_test(policy_tests src/test/policy_tests.cpp)
endif()
