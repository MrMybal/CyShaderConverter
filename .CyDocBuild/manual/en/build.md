---
id: build
title: Build and install
description: Configure CMake without network downloads and select local shader SDKs.
section: Guides
parent: quickstart
order: 20
revision: 1
---

## Prepare the toolchains {#requirements}

Use CMake 3.24+, Ninja and a C++20 compiler: clang-cl/lld-link or MSVC on Windows, clang++/lld or GCC on Linux. Keep compiler, C++ runtime and SDK builds compatible. macOS build rules are supplied, but macOS is not a validated platform for this version.

The shader backends use local Slang, glslang, SPIRV-Cross and SPIRV-Tools installations. Khronos SDKs must provide their installed CMake packages; Slang needs its headers, library and runtime companions. CMake does not download them.

Discovery uses `VULKAN_SDK`, `CMAKE_PREFIX_PATH` and explicit roots:

| Root | SDK |
|---|---|
| `CYSHADERCONVERTER_SLANG_ROOT` | Slang |
| `CYSHADERCONVERTER_GLSLANG_ROOT` | glslang |
| `CYSHADERCONVERTER_SPIRV_CROSS_ROOT` | SPIRV-Cross |
| `CYSHADERCONVERTER_SPIRV_TOOLS_ROOT` | SPIRV-Tools |

Replace the example SDK paths below with your installed prefixes.

## Windows {#windows}

Run inside a Visual Studio developer environment, or use `tools/DevShell.ps1` for the supplied Community-installation helper.

```powershell
. ./tools/DevShell.ps1
cmake --preset verify `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  -DCMAKE_LINKER=lld-link `
  -DCMAKE_PREFIX_PATH="SDK_PREFIX" `
  -DCYSHADERCONVERTER_SLANG_ROOT="SLANG_PREFIX"
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
cmake --install build
```

For MSVC use a separate build directory and `cl` as both compilers. The project detects the localized MSVC include-prefix used by Ninja.

## Linux {#linux}

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld \
  -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld \
  -DCMAKE_PREFIX_PATH="$SDK_PREFIX" \
  -DCYSHADERCONVERTER_SLANG_ROOT="$SLANG_PREFIX" \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/install"
cmake --build build --parallel 8
cmake --install build
```

For GCC select `gcc`/`g++` and omit the lld flags. Define `SDK_PREFIX` and `SLANG_PREFIX` before running these commands.

## Optional builds and deployment {#options}

`CYSHADERCONVERTER_ENABLE_SLANG`, `ENABLE_GLSLANG`, `ENABLE_SPIRV_CROSS` and `ENABLE_SPIRV_TOOLS` share the full `CYSHADERCONVERTER_` prefix. Each defaults to ON and may be disabled. Tests and benchmarks are opt-in through `CYSHADERCONVERTER_BUILD_TESTS` and `CYSHADERCONVERTER_BUILD_BENCHMARKS`. `BUILD_SHARED_LIBS=OFF` creates a static CyShaderConverter library.

`tools/BuildLocalDependencies.ps1` and `.sh` build sources already placed in `.deps`; they do not fetch repositories. See the [portable integration guide](https://github.com/MrMybal/CyShaderConverter/blob/main/docs/ConsumerHandoff.md) for pinned revisions.

Deploy the complete install tree. Slang runtime files are copied into `bin` on Windows and `lib` on Linux. Linux loading uses paths relative to the installed library/CLI. Static consumers need private SDK link dependencies; the Slang SDK itself may still be shared. Rebuild C++ consumers when changing the library version or STL/CRT ABI.
