if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT)
  message(FATAL_ERROR "GenBinaryResource.cmake requires -DINPUT=... and -DOUTPUT=...")
endif()

if(NOT DEFINED ARRAY_NAME)
  message(FATAL_ERROR "GenBinaryResource.cmake requires -DARRAY_NAME=...")
endif()

file(READ "${INPUT}" _hex HEX)
string(LENGTH "${_hex}" _hex_len)
if(_hex_len EQUAL 0)
  message(FATAL_ERROR "Binary resource ${INPUT} is empty")
endif()

math(EXPR _rem "${_hex_len} % 2")
if(NOT _rem EQUAL 0)
  message(FATAL_ERROR "Unexpected hex length ${_hex_len} for ${INPUT}")
endif()

math(EXPR _byte_count "${_hex_len} / 2")

string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){16})" "  \\1\n" _formatted "${_bytes}")

get_filename_component(_inname "${INPUT}" NAME)
set(_out "// Auto-generated from ${_inname} - do not edit directly.\n")
string(APPEND _out "static constexpr std::array<unsigned char, ${_byte_count}> ${ARRAY_NAME} = {{\n")
string(APPEND _out "${_formatted}\n")
string(APPEND _out "}};\n")

get_filename_component(_outdir "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_outdir}")
file(WRITE "${OUTPUT}" "${_out}")
