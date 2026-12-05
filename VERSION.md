# CyShaderConverter 1.2.0

Source distribution of the C++20 library, CLI and C ABI. No Alpha/Beta/Stable classification or prebuilt binary release is assigned by these notes.

## Available behavior

- Bidirectional GLSL/HLSL/Slang conversion, normalization and validated/optimized SPIR-V.
- Default round-trip compilation and active-interface checking, including explicit OpenGL remapping.
- Compiler-observed include/import dependencies, common quotas and persistent caches.
- Combined/separate and shared samplers; matrix-array layouts; native Slang emission and SPIRV-Cross fallback.
- Active resource layouts, image metadata, structured IO and execution modes in reflection.
- Parallel batches, structured diagnostics, CLI profiles and a relocatable CMake package.
- Optional include confinement, bounded disk cache with memory promotion, validated macro definitions.
- More reliable language/stage detection (DXR HLSL, `pixel` alias, mesh/task markers, case-insensitive extensions) and GLSL ES / legacy GLSL lifting.
- OpenGL reflection consistent with or without verification; self-describing reflection JSON names.
- C ABI additions: batch conversion, version string, disk-hit and emission-backend statistics, extended configuration.
- English/French offline manual using CyDoc Reader 0.2.0.

## Compatibility notes

Rebuild C++ consumers: `ConverterConfig` gained fields. Unix shared libraries use SOVERSION 3. The opaque C ABI remains version 1 and is source and binary compatible with 1.1 callers.

Windows and Linux x64 are supported build environments. macOS is not target-validated. HLSL output is source code, not DXIL/DXBC. Some features cannot be represented in the requested shader model, including certain integer sampling operations beyond SM6.6. Source-preserving rewriting is conservative; advanced tessellation/ray-tracing combinations depend on the backend. Compilation/interface checks do not prove numerical GPU equivalence.

Read the [manual compatibility page](Documentation/Documentation.html#/en/compatibility) and [integration guide](docs/ConsumerHandoff.md). Report reproducible problems in the [repository](https://github.com/MrMybal/CyShaderConverter); these notes do not maintain a separate bug-by-bug inventory.
