<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual (local HTML)</a><br>
      <a href="https://github.com/MrMybal/CyShaderConverter">Repository</a><br><br>
      <sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>CyShaderConverter</strong><br><code>GLSL ↔ HLSL ↔ Slang</code><br><sub>C++20 · SPIR-V</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>1.2.0</strong></a><br><strong>Source distribution</strong></p>
      <p><sub>Build from source<br>Windows x64 · Linux x64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyShaderConverter</h1>
<p align="center">By <a href="https://github.com/MrMybal">CyberAlien</a></p>

A standalone C++20 library for shader conversion, validation, optimization and reflection. Integrate it into a renderer, editor or build pipeline, or use `cyshaderconv` and the versioned C ABI.

> **Source distribution · 1.2.0**
>
> Build with local shader SDKs. No prebuilt binary release or stability classification is assigned here. Read the [version notes and compatibility limits](VERSION.md).

## Convert and inspect shaders

Convert GLSL, HLSL and Slang in either direction, normalize source in its own language, or produce validated SPIR-V. GLSL targets include Vulkan 450/460 and OpenGL 330/450/460; HLSL targets cover SM5.0, 6.0, 6.2 and 6.6.

Slang, glslang, SPIRV-Cross and SPIRV-Tools run **in process**. Generated source is independently recompiled and its active interface checked by default. Reflection exposes bindings, buffer offsets/strides, matrix layouts, image metadata, stage IO and execution modes. These checks do not prove numerical GPU equivalence.

- **Source styles:** idiomatic Slang, HLSL source-preserving and compatibility modes.
- **Layout controls:** row/column-major matrices, combined/separate samplers, legacy OpenGL uniform lifting and vertex coordinate transforms.
- **Integration:** virtual includes/imports, structured diagnostics, parallel batches and persistent compiler sessions.
- **Caching:** sharded XXH64 result cache and optional disk persistence with include invalidation.
- **Interfaces:** STL-only public C++20 headers, opaque C ABI v1, CLI with JSON reflection and disassembly.

---

## Installation

Use CMake 3.24+, Ninja and a C++20 compiler. Windows supports clang-cl/lld-link or MSVC; Linux supports clang++/lld or GCC. macOS build rules are supplied without target validation.

Install compatible **local** Slang, glslang, SPIRV-Cross and SPIRV-Tools SDKs. CMake never downloads them. Discovery uses `VULKAN_SDK`, `CMAKE_PREFIX_PATH` and `CYSHADERCONVERTER_{SLANG,GLSLANG,SPIRV_CROSS,SPIRV_TOOLS}_ROOT`. Missing optional backends are reported by `ShaderConverter::Backends()`.

Deploy the complete installation, including Slang runtime companions. Shared consumers need only the installed package; static consumers also provide the enabled SDKs at link time.

## Source, build and use

```sh
git clone https://github.com/MrMybal/CyShaderConverter.git
cd CyShaderConverter
```

<details>
<summary>Configure and install</summary>

From a Windows developer environment, replace the example SDK paths with your installed prefixes:

```powershell
cmake --preset verify `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link `
  -DCMAKE_PREFIX_PATH="SDK_PREFIX" -DCYSHADERCONVERTER_SLANG_ROOT="SLANG_PREFIX"
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
cmake --install build
```

On Linux, use `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release`, select `clang`/`clang++` or `gcc`/`g++`, and provide the same SDK prefixes. For Clang/lld add `-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld`.

Each backend has an `ENABLE_*` option with the `CYSHADERCONVERTER_` prefix. Tests and benchmarks are opt-in through `CYSHADERCONVERTER_BUILD_TESTS` and `CYSHADERCONVERTER_BUILD_BENCHMARKS`. `BUILD_SHARED_LIBS=OFF` selects a static library. The [integration guide](docs/ConsumerHandoff.md) provides dependency revisions and further commands.

</details>

```cmake
find_package(CyShaderConverter CONFIG REQUIRED)
target_link_libraries(my_renderer PRIVATE CyShaderConverter::CyShaderConverter)
```

```sh
cyshaderconv tests/Corpus/pbr.frag --to slang -o material.slang --reflect-json material.json
cyshaderconv tests/Corpus/particles.comp --to spirv --opt performance -o particles.spv
```

The complete bilingual manual is included in `Documentation/`. Open `Documentation/Documentation.html` locally with its `DocData/` folder beside it. GitHub displays HTML as a repository file; it does not run the reader. Reading needs no Node.js or web server. The reader uses **CyDoc 0.2.0**.

---

## License

CyShaderConverter uses the [MIT license](LICENSE), **Copyright (c) 2026 MrMybal CyberAlien**.

| Library · source | License · terms | Use / scope |
|---|---|---|
| [Slang](https://github.com/shader-slang/slang) | [Apache-2.0 + LLVM exception](docs/ThirdPartyLicenses/Slang.txt) | Native compiler/emitter; optional runtime |
| [glslang](https://github.com/KhronosGroup/glslang) | [BSD-3/BSD-2 + notices](docs/ThirdPartyLicenses/glslang.txt) | GLSL/HLSL frontend |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | [Apache-2.0](docs/ThirdPartyLicenses/SPIRV-Cross.txt) | Reflection and source emission |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | [Apache-2.0](docs/ThirdPartyLicenses/SPIRV-Tools.txt) | Validation and optimization |
| [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) | [MIT + notices](docs/ThirdPartyLicenses/SPIRV-Headers.txt) | Build-time SPIR-V definitions |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](docs/ThirdPartyLicenses/CyDoc.txt) | Manual reader and generation |
| [marked](https://github.com/markedjs/marked) | [MIT](docs/ThirdPartyLicenses/marked.txt) | Manual Markdown compilation |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](docs/ThirdPartyLicenses/PrismJS.txt) | Manual syntax highlighting |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](docs/ThirdPartyLicenses/esbuild.txt) | Manual bundling |

Retain complete third-party notices when redistributing their components. This table is an index of their terms.

## References

- [Local HTML manual](Documentation/Documentation.html#/en/overview)
- [CMake and consumer integration](docs/ConsumerHandoff.md)
- [Version notes and limits](VERSION.md)
- [GitHub](https://github.com/MrMybal/CyShaderConverter)
