# CyShaderConverter 1.1.0

Source distribution of the C++20 library, CLI and C ABI. No Alpha/Beta/Stable classification or prebuilt binary release is assigned by these notes.

## Available behavior

- Bidirectional GLSL/HLSL/Slang conversion, normalization and validated/optimized SPIR-V.
- Default round-trip compilation and active-interface checking, including explicit OpenGL remapping.
- Compiler-observed include/import dependencies, common quotas and persistent caches.
- Combined/separate and shared samplers; matrix-array layouts; native Slang emission and SPIRV-Cross fallback.
- Active resource layouts, image metadata, structured IO and execution modes in reflection.
- Parallel batches, structured diagnostics, CLI profiles and a relocatable CMake package.
- English/French offline manual using CyDoc Reader 0.2.0.

## Compatibility notes

Rebuild C++ consumers for the expanded reflection structures. Unix shared libraries use SOVERSION 2. The opaque C ABI remains version 1.

Windows and Linux x64 are supported build environments. macOS is not target-validated. HLSL output is source code, not DXIL/DXBC. Some features cannot be represented in the requested shader model, including certain integer sampling operations beyond SM6.6. Source-preserving rewriting is conservative; advanced tessellation/ray-tracing combinations depend on the backend. Compilation/interface checks do not prove numerical GPU equivalence.

Read the [manual compatibility page](Documentation/Documentation.html#/en/compatibility) and [integration guide](docs/ConsumerHandoff.md). Report reproducible problems in the [repository](https://github.com/MrMybal/CyShaderConverter); these notes do not maintain a separate bug-by-bug inventory.
