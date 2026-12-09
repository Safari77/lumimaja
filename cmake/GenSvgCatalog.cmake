if(NOT DEFINED SVG_DIR OR NOT DEFINED OUTPUT OR NOT DEFINED SVG_NAMES)
  message(FATAL_ERROR "GenSvgCatalog.cmake requires -DSVG_DIR=..., -DOUTPUT=..., and -DSVG_NAMES=...")
endif()

set(_out "// Auto-generated from src/ui/wxWidgets/graphics/svg/*.svg - do not edit directly.\n")
string(APPEND _out "#include <string_view>\n\n")

foreach(_name IN LISTS SVG_NAMES)
  set(_path "${SVG_DIR}/${_name}.svg")
  if(NOT EXISTS "${_path}")
    message(FATAL_ERROR "Missing SVG icon asset: ${_path}")
  endif()

  file(READ "${_path}" _content)
  string(STRIP "${_content}" _content)
  if(_content STREQUAL "")
    message(FATAL_ERROR "Empty SVG icon asset: ${_path}")
  endif()

  string(FIND "${_content}" ")SVG\"" _bad_delim)
  if(NOT _bad_delim EQUAL -1)
    message(FATAL_ERROR "SVG asset ${_path} contains raw string delimiter )SVG\"")
  endif()

  string(REPLACE "-" "_" _ident "${_name}")
  string(APPEND _out "static constexpr std::string_view kSvg_${_ident} = R\"SVG(${_content})SVG\";\n")
endforeach()

get_filename_component(_outdir "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_outdir}")
file(WRITE "${OUTPUT}" "${_out}")
