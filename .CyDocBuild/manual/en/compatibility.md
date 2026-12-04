---
id: compatibility
title: Profiles and compatibility limits
description: Understand target feature limits, layouts and what verification guarantees.
section: Reference
parent: conversion
order: 90
revision: 1
---

## Choose a sufficient shader model {#profiles}

HLSL targets cover SM5.0, 6.0, 6.2 and 6.6. A target that needs capabilities beyond the requested model fails rather than silently accepting Slang's profile promotion. Mesh/Task and ray-tracing stages require the exposed SM6.6 choice. Some integer texture sampling operations need HLSL 6.7 and cannot be expressed with this API's maximum 6.6 target. Unsupported builtins also produce diagnostics.

SM5.0 has no register spaces. Output allocates disjoint physical ranges per D3D register class while Vulkan attributes retain canonical set/binding metadata. Use the appropriate interface for your renderer; SPIR-V reflection is not DXIL/DXBC reflection.

Support depends on stage, shader features and backend versions. The common vertex/fragment/compute/geometry paths and additional Mesh/Task/RayQuery paths do not imply every advanced tessellation or ray-tracing combination is available. Device extension enablement remains your responsibility.

## Preserve the intended memory layout {#layout}

Matrix qualifiers and `#pragma pack_matrix` determine storage conventions. Generated code may introduce typed wrappers to represent mixed array-of-matrix layouts. Whole-array or shadowed-member rewrites that cannot be resolved conservatively fail. Source-preserving HLSL modes keep structure and comments but are not general replacements for the HLSL frontend.

Combined sampler conversion resolves global origins, descriptor arrays and helpers that can be inlined. An unresolved image/sampler provenance remains an explicit failure. Descriptor splitting, pairing and OpenGL flattening can change bindings: read [reflection mapping](doc:reflection#mapping).

## Scope of verification {#guarantees}

The default round-trip verifies compilation, SPIR-V validity and the active interface. It does not execute the shader on a GPU, reproduce a renderer's pipeline/sampler state or prove numerical equivalence. With `verifyOutput=false`, the generated text is not certified by these checks.

Legacy OpenGL lifting handles naked uniforms and common old spellings. It is not a full emulator of GLSL ES, Shadertoy or fixed-function OpenGL pipelines.

Windows and Linux x64 are the supported build environments described here. macOS rules are present without target validation. C++ consumers must rebuild for ABI layout changes; the opaque C ABI remains versioned separately.
