---
id: troubleshooting
title: Diagnose a conversion problem
description: Resolve missing backends, include errors, profile failures and deployment issues.
section: Guides
parent: overview
order: 100
revision: 1
---

## Start with diagnostics {#diagnostics}

Check `success` and preserve all diagnostics. Each has a severity, message, file, line, column and `stageTag`. Zero location values mean the compiler did not provide a source location. Warnings do not imply failure; do not classify errors by searching shader text for the word “error”.

| Symptom | Check and remedy |
|---|---|
| Backend unavailable | Inspect `Backends()` or `--version`; provide the missing SDK root/CMake prefix and reconfigure. |
| Stage cannot be inferred | Set `stage`/`--stage` and the correct `entryPoint`/`--entry`. |
| Include/import not found | Check sourceName, include paths and canonical names; verify the resolver returns the requested file. |
| maxIncludeDepth/maxSourceBytes | Fix an unintended cycle or size, or explicitly increase the C++ configuration limit for trusted inputs. |
| HLSL profile upgraded/unsupported feature | Select a sufficient supported model, or adapt the shader to the target's capabilities. |
| Generated output fails verification | Keep verification enabled and retain the generated source/diagnostics to inspect the unsupported construct. |
| Reflection/interface mismatch | Compare resource types/bindings, buffer layout, IO qualifiers and execution modes; account for explicit target remapping. |
| Shared library cannot load Slang | Deploy the complete install tree and runtime companions, not only the CyShaderConverter binary. |
| Static package cannot find a dependency | Provide the compiler SDK prefixes to the consuming CMake configure as well. |

## Isolate the input {#isolate}

Reduce the shader while preserving the failure, specify source/target/stage explicitly, and keep macros/includes reproducible. Compare `OptLevel::None` with the requested optimization level. Use SPIR-V disassembly and [reflection](doc:reflection) to inspect interface changes; they do not prove GPU behavior.

If reporting a problem, include the library/backend versions, options, a minimal shader and the relevant diagnostics in the repository's issue tracker. Remove proprietary shader contents and local-only include paths from shared examples.
