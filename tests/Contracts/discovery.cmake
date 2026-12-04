file(MAKE_DIRECTORY "${WORK}/source")
file(WRITE "${WORK}/source/CMakeLists.txt" "cmake_minimum_required(VERSION 3.24)\nproject(Discovery NONE)\nset(CYSHADERCONVERTER_ENABLE_SLANG ON)\nset(CYSHADERCONVERTER_ENABLE_GLSLANG OFF)\nset(CYSHADERCONVERTER_ENABLE_SPIRV_CROSS OFF)\nset(CYSHADERCONVERTER_ENABLE_SPIRV_TOOLS OFF)\ninclude(\"${FINDER}\")\n")
function(probe root expected)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=VULKAN_SDK
    "${CMAKE_COMMAND}" -S "${WORK}/source" -B "${WORK}/build" -G Ninja
    "-DCMAKE_MAKE_PROGRAM=${NINJA}" "-DCYSHADERCONVERTER_SLANG_ROOT=${root}"
    -DCMAKE_PREFIX_PATH= -DCMAKE_FIND_USE_CMAKE_ENVIRONMENT_PATH=OFF
    -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF -DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0 OR NOT out MATCHES "Slang=${expected},")
    message(FATAL_ERROR "SDK discovery/root change failed: ${root}\n${out}\n${err}")
  endif()
endfunction()
probe("${SDK}" 1)
probe("${WORK}/missing-sdk" 0)
probe("${SDK}" 1)
