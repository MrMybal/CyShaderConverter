---
id: includes
title: Resolve includes and imports
description: Provide virtual files, macros and shared source limits.
section: Guides
parent: conversion
order: 50
revision: 2
---

## Supply files in memory {#memory}

```cpp
#include <CyShaderConverter/Converter.h>

namespace cysc = CyShaderConverter;
cysc::MemoryIncludeResolver files;
files.Add("common/color.h", "float4 shade(){return float4(1,0,0,1);}");
cysc::ConvertOptions options;
options.sourceLanguage = cysc::ShaderLanguage::Slang;
options.targetLanguage = cysc::ShaderLanguage::Spirv;
options.stage = cysc::ShaderStage::Fragment;
options.includeResolver = &files;
cysc::ShaderConverter converter;
auto result = converter.Convert(
    "#include \"common/color.h\"\n"
    "[shader(\"fragment\")]float4 main():SV_Target0{return shade();}", options);
```

Keep the resolver alive until conversion/batch completion. `MemoryIncludeResolver` synchronizes Add, Remove and Resolve. A custom resolver implements `Resolve(requested, includingFile, systemInclude) const`, returning an optional owning `IncludeResult` with canonical name and contents. It must support simultaneous calls when the converter is shared. Persistent compiler sessions retain no resolver pointer.

## Filesystem and preprocessing {#filesystem}

Without a virtual resolver, include paths and the source filename guide filesystem resolution. `FileSystemIncludeResolver` also exposes this behavior explicitly. `defines` contains name/value macro pairs and `includePaths` contains search paths. Macro names must be identifiers and values a single line; anything else is rejected before compilation.

By default the file-system resolver follows any relative or absolute path. When shaders are not trusted, set `ConverterConfig::confineIncludes = true`: files must then lie under an include path or the directory of `sourceName`, and any other include fails with a diagnostic. A custom resolver remains responsible for its own policy.

The native preprocessors handle conditional includes and Slang imports. Compiler-observed contents and unsuccessful search probes contribute to cache invalidation, including computed includes. GLSL keeps glslang's accepted include syntax; it does not acquire every C-preprocessor extension.

## Quotas and cycles {#limits}

`ConverterConfig::maxSourceBytes` defaults to 16 MiB and `maxIncludeDepth` to 64. The byte budget counts the root source plus each canonical file actually consumed once. Inactive branches do not consume it. Limits apply to the three frontends, computed includes and cache hits. A frontend fallback cannot clear an exceeded quota.

Cycles are diagnosed; include guards may permit protected recursion. Use stable canonical names so repeated resolutions identify the same file. Resolver failures and missing files are reported through conversion diagnostics.
