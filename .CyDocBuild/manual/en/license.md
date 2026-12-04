---
id: license
title: License and components
description: Locate the project license and third-party distribution terms.
section: Reference
parent: overview
order: 110
revision: 1
---

## CyShaderConverter {#project}

CyShaderConverter is licensed under MIT: **Copyright (c) 2026 MrMybal CyberAlien**. Keep the project's LICENSE with redistributed copies.

## Compiler components {#compilers}

| Component | Terms | Scope |
|---|---|---|
| Slang | Apache-2.0 with LLVM exception | Optional shader compiler/emitter; shared runtime companions where applicable |
| glslang | BSD-3/BSD-2 and complete component notices | Optional GLSL/HLSL frontend and SPIR-V generation |
| SPIRV-Cross | Apache-2.0 | Optional source emission and reflection |
| SPIRV-Tools | Apache-2.0 | Optional validation/optimization dependency; required for validated conversion |
| SPIRV-Headers | MIT and file-specific notices | Build-time SPIR-V definitions |

The full notices are supplied under `docs/ThirdPartyLicenses` in the sources and `share/CyShaderConverter/ThirdPartyLicenses` in the installed package. The table is an index, not a substitute for these terms.

## Manual reader {#reader}

This manual uses **CyDoc Reader 0.2.0** (MIT). Its documentation toolchain uses marked, PrismJS and esbuild under their MIT terms. Their complete notices are also included with the manual under `DocData/assets/licenses`. These are documentation components, not dependencies of the C++ public headers. Reading the exported manual needs neither Node.js nor a server.
