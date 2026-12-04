# CMake probes MSVC before target /utf-8 options are known. With localized MSVC
# resources that flag can change the /showIncludes prefix encoding. Probe with
# the actual project flag so Ninja records header dependencies correctly.
if(CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  set(_probe_dir "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/cysc-includes")
  file(MAKE_DIRECTORY "${_probe_dir}")
  set(_probe_header "${_probe_dir}/cysc_dep_probe.h")
  file(WRITE "${_probe_header}" "// dependency scanner probe\n")
  file(WRITE "${_probe_dir}/probe.cpp" "#include \"${_probe_header}\"\n")
  execute_process(COMMAND "${CMAKE_CXX_COMPILER}" /nologo /utf-8 /showIncludes /Zs "${_probe_dir}/probe.cpp"
    OUTPUT_VARIABLE _probe_out ERROR_VARIABLE _probe_err RESULT_VARIABLE _probe_rc ENCODING UTF-8)
  string(REPLACE "\\" "/" _probe_text "${_probe_out}${_probe_err}")
  string(FIND "${_probe_text}" "${_probe_header}" _probe_at)
  if(_probe_rc EQUAL 0 AND _probe_at GREATER_EQUAL 0)
    string(SUBSTRING "${_probe_text}" 0 ${_probe_at} _probe_prefix)
    string(REGEX REPLACE "^.*[\r\n]" "" _probe_prefix "${_probe_prefix}")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${_probe_prefix}")
  else()
    message(FATAL_ERROR "Unable to determine MSVC /utf-8 dependency prefix: ${_probe_out}${_probe_err}")
  endif()
endif()
