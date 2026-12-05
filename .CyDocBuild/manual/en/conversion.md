---
id: conversion
title: Select a conversion
description: Choose language, stage, target profile and verification options.
section: Guides
parent: overview
order: 30
revision: 2
---

## Languages and stages {#languages}

`ConvertOptions::sourceLanguage` accepts `Auto`, `Glsl`, `Hlsl`, `Slang` and binary `Spirv`. Set an explicit `targetLanguage`. The three source languages can target each other, themselves or SPIR-V, subject to backend and profile capabilities.

Set `sourceName` for include resolution and diagnostic locations. `entryPoint` defaults to `main`. Stage inference uses file extensions (case-insensitive), `[shader("...")]` attributes including the `pixel` alias, and source markers such as mesh/task intrinsics; set `stage` explicitly for ambiguous input. Language detection uses the extension, the SPIR-V magic number, a `#version` directive (GLSL) or Slang-only declarations such as `import`/`module`; anything else is HLSL. Legacy GLSL (`attribute`, `varying`, `gl_FragColor`) and GLSL ES inputs are lifted to desktop GLSL 450. Binary SPIR-V is supplied as a byte view whose size is a multiple of four; select an unambiguous entry point.

## Target profiles {#profiles}

| Field | Values | Default |
|---|---|---|
| `glslTarget` | Vulkan460, Vulkan450, OpenGL460, OpenGL450, OpenGL330 | Vulkan460 |
| `hlslTarget` | SM5_0, SM6_0, SM6_2, SM6_6 | SM6_0 |
| `vulkanVersion` | V1_2, V1_3, V1_4 | V1_2 |

Profiles must represent the shader's features. HLSL output is source code, not DXIL/DXBC. See [compatibility](doc:compatibility#profiles) for advanced stages and register mapping.

## Source style and layout {#style}

`slangMode` offers `Idiomatic`, `PreserveSource` and `CompatHlsl`. Idiomatic conversion produces normalized Slang with typed buffers and native attributes. The other modes start from the original HLSL and keep its comments/organization with the required changes. They may reject constructs the conservative modernizer cannot safely rewrite.

`matrixLayout` is `Auto`, `RowMajor` or `ColumnMajor`. Auto respects explicit conventions and uses Slang's row-major/HLSL's column-major default. `samplerPolicy` is `Auto`, `Combined` or `Separate`; descriptor splitting/combining may change bindings. Use the [returned reflection](doc:reflection).

## Validation and output {#verification}

`verifyOutput=true` recompiles generated text, validates it and compares its interface. Turning it off removes those checks on generated text; canonical SPIR-V remains validated. `optimization` selects `None`, `Size` or `Performance`.

`emitReflection` defaults to true. Enable `emitSpirv` to retain SPIR-V alongside text and `emitSpirvDisassembly` for readable IR. SPIR-V targets return their words directly. `preserveDebugNames=false` strips debug names after synthesis/reflection.

`invertY` and `halfZ` apply only to vertex shaders. The latter computes `(z+w)/2`. No inverse coordinate mapping is inferred automatically from the target profile. `autoMapOpenGLUniforms=true` lifts naked legacy uniforms into a canonical block.
