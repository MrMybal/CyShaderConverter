---
id: overview
title: CyShaderConverter
description: Convert shaders and consume their validated SPIR-V interface.
section: Guides
order: 0
revision: 1
---

## Choose your workflow {#getting-started}

CyShaderConverter is a standalone C++20 shader library with a command-line tool and a C ABI. Convert GLSL, HLSL and Slang in either direction, normalize a source language, or compile to SPIR-V. GLSL targets include Vulkan and desktop OpenGL.

- [Integrate the C++ library](doc:quickstart).
- [Build with local SDKs](doc:build).
- [Convert files or directories](doc:cli).
- [Call the C ABI](doc:c-api).

## What a successful conversion means {#results}

SPIR-V is validated in process. By default, generated source is independently recompiled, validated and checked against its reflected interface. OpenGL uses the remapped target interface. Inspect `success` and `diagnostics` before consuming a result.

```diagram
{"type":"flow","title":"Conversion workflow","description":"A source and its options produce validated shader code and a reflected interface.","nodes":[{"id":"source","label":"Source + options","x":0,"y":0},{"id":"converter","label":"ShaderConverter","x":240,"y":0},{"id":"result","label":"Code + reflection","x":480,"y":0}],"edges":[{"from":"source","to":"converter"},{"from":"converter","to":"result"}]}
```

Compilation and interface checks do not prove numerical rendering equivalence. Your application still selects device features, pipeline state and sampler state. Read [profiles and limits](doc:compatibility) before converting a shader family.

## Keep the converter alive {#reuse}

Reuse one converter across your service or build job to retain compiler sessions, result caches and batch workers. The [batch and cache guide](doc:batch-cache) explains concurrency and resource limits.
