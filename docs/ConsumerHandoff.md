# Consumer integration

CyShaderConverter 1.2.0 provides a C++20 library, the `cyshaderconv` CLI and opaque C ABI v1. The project is MIT licensed, Copyright (c) 2026 MrMybal CyberAlien. Open the bilingual manual at [Documentation/Documentation.html](../Documentation/Documentation.html#/en/overview) with its complete `DocData/` directory.

## Local SDKs and reproducible dependency sources

Use compatible local SDK installations. CMake does not fetch dependencies. `VULKAN_SDK`, `CMAKE_PREFIX_PATH` and `CYSHADERCONVERTER_{SLANG,GLSLANG,SPIRV_CROSS,SPIRV_TOOLS}_ROOT` control discovery. Khronos SDKs must provide their installed CMake packages. A missing optional backend disables its capability; inspect `ShaderConverter::Backends()`.

Reference dependency revisions for preparing local SDKs:

| Component | Revision |
|---|---|
| Slang | 2026.19 |
| glslang | `8a85691a0740d390761a1008b4696f57facd02c4` (`vulkan-sdk-1.4.321.0`) |
| SPIRV-Tools | `33e02568181e3312f49a3cf33df470bf96ef293a` |
| SPIRV-Headers | `2a611a970fdbc41ac2e3e328802aed9985352dca` |
| SPIRV-Cross | `c8eacd0f807daa80d7c80762eda6343b03f50c9b` |

Source preparation is an explicit operation, separate from the library's CMake configure:

```sh
git clone https://github.com/KhronosGroup/glslang.git .deps/glslang
git -C .deps/glslang checkout --detach 8a85691a0740d390761a1008b4696f57facd02c4
git clone https://github.com/KhronosGroup/SPIRV-Tools.git .deps/SPIRV-Tools
git -C .deps/SPIRV-Tools checkout --detach 33e02568181e3312f49a3cf33df470bf96ef293a
git clone https://github.com/KhronosGroup/SPIRV-Headers.git .deps/SPIRV-Headers
git -C .deps/SPIRV-Headers checkout --detach 2a611a970fdbc41ac2e3e328802aed9985352dca
git clone https://github.com/KhronosGroup/SPIRV-Cross.git .deps/SPIRV-Cross
git -C .deps/SPIRV-Cross checkout --detach c8eacd0f807daa80d7c80762eda6343b03f50c9b
```

Then use `tools/BuildLocalDependencies.ps1` on Windows with the supplied Visual Studio Community helper, or `bash tools/BuildLocalDependencies.sh` on Linux. Both build sources already present in `.deps`. Alternatively, use your own compatible SDK prefixes. Slang is supplied separately.

## Configure, build and install

Use CMake 3.24+, Ninja and a C++20 compiler. The `verify` preset enables tests and benchmarks and installs into `build/install` by default. From a Windows developer environment:

```powershell
cmake --preset verify `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link `
  -DCMAKE_PREFIX_PATH="SDK_PREFIX" -DCYSHADERCONVERTER_SLANG_ROOT="SLANG_PREFIX"
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
cmake --install build
```

Replace `SDK_PREFIX` and `SLANG_PREFIX` with your installations. For MSVC, use a separate build directory and `cl`. On Linux select `clang`/`clang++` or `gcc`/`g++`; Clang/lld uses `-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld`. macOS rules are supplied without target validation.

Each `CYSHADERCONVERTER_ENABLE_*` backend option can be disabled. Tests and benchmarks are opt-in. `BUILD_SHARED_LIBS=OFF` builds a static CyShaderConverter library; it does not imply a static Slang SDK.

## Consume the package

```cmake
find_package(CyShaderConverter CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE CyShaderConverter::CyShaderConverter)
```

Pass the installed prefix in `CMAKE_PREFIX_PATH`. Shared consumers need no compiler SDK headers or CMake packages. Static consumers also provide the enabled SDK roots/prefixes for private link dependencies. Public headers use only the standard library. The exported target requests C++20; the C header can be compiled as C.

Deploy the full prefix, including Slang DLL/runtime companions. Linux installs them beside the shared library and uses relative runtime paths. The manual is installed under `share/CyShaderConverter/Documentation`; the complete tree is required for offline reading. Compiler and documentation notices are under `share/CyShaderConverter/ThirdPartyLicenses`.

## API contracts

Keep a `ShaderConverter` alive to reuse compiler sessions, result caches and batch workers. `Convert` and `ConvertBatch` accept simultaneous calls. Synchronize movement/destruction externally. Include resolvers must outlive the call, support concurrent callbacks and return stable canonical names. They are not retained by persistent sessions.

A successful SPIR-V result is validated. With `verifyOutput=true`, generated text is independently compiled/validated and its active interface compared. OpenGL explicitly remaps sets/push constants: its verified result reflects the target layout. Without verification the text's interface is not certified and reflection remains the source canonical interface.

Use returned reflection after sampler splitting/combining or OpenGL remapping. Reflection describes the selected active entry, including buffer layouts, images, IO and execution modes. It does not reflect physical DXIL/DXBC registers or prove GPU numerical behavior.

Default C++ limits are 16 MiB of consumed source/includes and include depth 64. Includes calculated by macros participate in quotas and content-cache invalidation. Inactive branches are not charged. `ClearCache()` clears memory results/counters without deleting disk files; disk format is build-local, not an interchange format. Cache memory sizes are estimates and do not bound compiler internals.

Thread-local Slang objects are pooled per converter/thread with bounded retention: four converter identities, eight session configurations and rotation after 128 programs per session. External-thread objects may remain until thread exit; internal workers join on destruction.

## ABI and compatibility

Recompile C++ consumers for 1.2.0's extended `ConverterConfig` and use a compatible STL/CRT. Unix shared libraries use SOVERSION 3. For untrusted shaders, set `ConverterConfig::confineIncludes` (C: `confine_includes`). C ABI v1 remains opaque: initialize structures with `cysc_options_init`/`cysc_config_init`; free only owned result/converter handles. Getter strings/buffers are borrowed until result destruction. SPIR-V lengths are in uint32 words; source lengths are bytes. A null result is an invocation/ABI/allocation error; shader errors return a result with success false.

Profiles must represent the shader. HLSL promotion beyond a requested model is rejected; Mesh/Task and ray stages require the exposed SM6.6 choice. Some integer texture sampling needs SM6.7 and cannot target this API's maximum SM6.6. Source-preserving rewriting and unresolved sampler/array provenance remain conservative explicit failures. Advanced stage combinations and legacy GLSL dialects are not universally covered.

The [English manual](../Documentation/Documentation.html#/en/compatibility) and [French manual](../Documentation/Documentation.html#/fr/compatibility) explain options, ownership, runtime deployment and compatibility limits. Keep complete third-party notices when redistributing enabled components.
