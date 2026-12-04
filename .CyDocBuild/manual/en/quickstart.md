---
id: quickstart
title: Integrate the C++ library
description: Link the installed package and perform a first conversion.
section: Guides
parent: overview
order: 10
revision: 1
---

## Link the installed package {#cmake}

After [building and installing](doc:build), point `CMAKE_PREFIX_PATH` at the installation prefix. Shared consumers need only this package; static consumers also need the enabled compiler SDKs at link time.

```cmake
cmake_minimum_required(VERSION 3.24)
project(ShaderExample LANGUAGES CXX)
find_package(CyShaderConverter CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE CyShaderConverter::CyShaderConverter)
```

The target requests C++20. Public headers include only the standard library and other CyShaderConverter headers.

## Convert a fragment shader {#convert}

```cpp
#include <CyShaderConverter/Converter.h>
#include <iostream>

int main() {
    namespace cysc = CyShaderConverter;
    cysc::ShaderConverter converter;
    cysc::ConvertOptions options;
    options.sourceLanguage = cysc::ShaderLanguage::Glsl;
    options.targetLanguage = cysc::ShaderLanguage::Slang;
    options.stage = cysc::ShaderStage::Fragment;
    options.emitSpirv = true;
    const auto result = converter.Convert(
        "#version 460\nlayout(location=0)out vec4 color;"
        "void main(){color=vec4(0.5);}", options);
    for (const auto& diagnostic : result.diagnostics)
        std::cerr << diagnostic.file << ':' << diagnostic.line << ':'
                  << diagnostic.column << ' ' << diagnostic.message << '\n';
    if (!result.success) return 1;
    std::cout << result.targetSource;
    return 0;
}
```

`targetSource` contains the text, `spirv` contains 32-bit words when requested, and `reflection` describes the selected active interface. Results own their data. `stats` reports elapsed microseconds, cache hits, SPIR-V byte size and the emission backend.

## Inspect availability {#availability}

Call `ShaderConverter::Backends()` to inspect `slang`, `glslang`, `spirvCross` and `spirvTools`. A missing optional backend can make a requested conversion unavailable. A failed result includes diagnostics rather than unchecked shader text presented as success.

`Reflect(source, options)` performs compilation, validation and reflection without text emission. `DetectLanguage(source, filename)` detects language; specify the stage when its inference is ambiguous.
