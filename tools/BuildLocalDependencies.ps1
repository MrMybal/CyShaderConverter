# Run explicitly after placing the pinned source checkouts in .deps.
# This script performs no download; the main project never downloads dependencies.
param([int]$Jobs = 8)
. "$PSScriptRoot/DevShell.ps1"
$projectRoot = Split-Path $PSScriptRoot -Parent
$deps = (Join-Path $projectRoot '.deps').Replace('\', '/')
$prefix = "$deps/install"
function Invoke-Checked([string[]]$Arguments) {
    & cmake @Arguments
    if ($LASTEXITCODE -ne 0) { throw "cmake failed: $Arguments" }
}
Invoke-Checked @('-S', "$deps/SPIRV-Tools", '-B', "$deps/tools-build", '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_C_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_CXX_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_LINKER=$vsRoot/VC/Tools/Llvm/x64/bin/lld-link.exe", "-DCMAKE_INSTALL_PREFIX=$prefix", "-DSPIRV-Headers_SOURCE_DIR=$deps/SPIRV-Headers", '-DSPIRV_SKIP_TESTS=ON', '-DSPIRV_SKIP_EXECUTABLES=OFF', '-DSPIRV_TOOLS_BUILD_STATIC=ON')
Invoke-Checked @('--build', "$deps/tools-build", '--parallel', "$Jobs")
Invoke-Checked @('--install', "$deps/tools-build")
Invoke-Checked @('-S', "$deps/glslang", '-B', "$deps/glslang-build", '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_C_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_CXX_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_LINKER=$vsRoot/VC/Tools/Llvm/x64/bin/lld-link.exe", "-DCMAKE_INSTALL_PREFIX=$prefix", '-DENABLE_OPT=OFF', '-DBUILD_TESTING=OFF', '-DENABLE_GLSLANG_BINARIES=ON', '-DENABLE_HLSL=ON', '-DGLSLANG_TESTS=OFF')
Invoke-Checked @('--build', "$deps/glslang-build", '--parallel', "$Jobs")
Invoke-Checked @('--install', "$deps/glslang-build")
Invoke-Checked @('-S', "$deps/SPIRV-Cross", '-B', "$deps/cross-build", '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_C_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_CXX_COMPILER=$vsRoot/VC/Tools/Llvm/x64/bin/clang-cl.exe", "-DCMAKE_LINKER=$vsRoot/VC/Tools/Llvm/x64/bin/lld-link.exe", "-DCMAKE_INSTALL_PREFIX=$prefix", '-DSPIRV_CROSS_ENABLE_TESTS=OFF', '-DSPIRV_CROSS_CLI=OFF', '-DSPIRV_CROSS_ENABLE_MSL=OFF', '-DSPIRV_CROSS_ENABLE_CPP=OFF', '-DSPIRV_CROSS_ENABLE_C_API=OFF')
Invoke-Checked @('--build', "$deps/cross-build", '--parallel', "$Jobs")
Invoke-Checked @('--install', "$deps/cross-build")
