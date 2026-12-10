# Generate version.h with an explicit version override or git-derived version string.
#
# Local build resolution order when VERSION_OVERRIDE is empty:
#   1. Exact tag on HEAD (clean):        v20261210
#   2. Exact tag on HEAD (dirty):        v20261210+dirty
#   3. Commits since latest tag (clean): v20261210-3-gabcdef1
#   4. Commits since latest tag (dirty): v20261210-3-gabcdef1+dirty
#   5. No tags in git repo:              v0.99-gabcdef1[+dirty]
#   6. No git metadata (e.g. tarball):   v0.99

if(NOT DEFINED SOURCE_DIR OR NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
  message(FATAL_ERROR "GenVersionHeader.cmake requires SOURCE_DIR, INPUT, and OUTPUT")
endif()

if(NOT DEFINED FALLBACK_VERSION OR "${FALLBACK_VERSION}" STREQUAL "")
  set(FALLBACK_VERSION "v0.0")
endif()

set(LUMIMAJA_VERSION_STRING "")

if(DEFINED VERSION_OVERRIDE AND NOT "${VERSION_OVERRIDE}" STREQUAL "")
  set(LUMIMAJA_VERSION_STRING "${VERSION_OVERRIDE}")
else()
  find_program(_lumimaja_git git)
  if(_lumimaja_git)
    execute_process(
      COMMAND "${_lumimaja_git}" -C "${SOURCE_DIR}" describe --tags --always --abbrev=7 --dirty=+dirty
      RESULT_VARIABLE _git_rc
      OUTPUT_VARIABLE _git_desc
      ERROR_QUIET
      OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(_git_rc EQUAL 0 AND NOT "${_git_desc}" STREQUAL "")
      if(_git_desc MATCHES "^[0-9a-f]+(\\+dirty)?$")
        set(LUMIMAJA_VERSION_STRING "${FALLBACK_VERSION}-g${_git_desc}")
      else()
        set(LUMIMAJA_VERSION_STRING "${_git_desc}")
      endif()
    endif()
  endif()
endif()

if("${LUMIMAJA_VERSION_STRING}" STREQUAL "")
  set(LUMIMAJA_VERSION_STRING "${FALLBACK_VERSION}")
endif()

string(REPLACE "\\" "\\\\" LUMIMAJA_VERSION_STRING "${LUMIMAJA_VERSION_STRING}")
string(REPLACE "\"" "\\\"" LUMIMAJA_VERSION_STRING "${LUMIMAJA_VERSION_STRING}")

configure_file("${INPUT}" "${OUTPUT}" @ONLY)
