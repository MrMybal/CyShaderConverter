---
id: cli
title: Convert files with cyshaderconv
description: Run single-file or directory conversions, reflection and disassembly.
section: Guides
parent: overview
order: 70
revision: 2
---

## First commands {#commands}

Run from the source checkout after building; add the executable's directory to PATH or use its complete path. The examples use the included corpus.

```sh
cyshaderconv tests/Corpus/pbr.frag --to slang -o material.slang --reflect-json material.json
cyshaderconv tests/Corpus/particles.comp --to spirv --opt performance -o particles.spv --disasm particles.spvasm
cyshaderconv shader-folder --to hlsl --hlsl sm6.6 -o converted --jobs 8
cyshaderconv --version
cyshaderconv --help
```

A directory input requires an output directory. Relative input paths are retained with a target extension appended. Only supported shader extensions are processed, case-insensitively: vertex/fragment/compute/geometry, tessellation, Mesh/Task, GLSL ray-tracing extensions, `.glsl`, `.hlsl`, `.fx`, `.slang` and `.spv`. Header files (`.hlsli`, `.fxh`) are only consumed through includes.

## Select a profile {#profiles}

| Option | Accepted values |
|---|---|
| `--from` | auto, glsl, hlsl, slang, spirv |
| `--to` | glsl, hlsl, slang, spirv |
| `--glsl` | vulkan460, vulkan450, opengl460, opengl450, opengl330 |
| `--hlsl` | sm5.0, sm6.0, sm6.2, sm6.6 |
| `--vulkan` | 1.2, 1.3, 1.4 |
| `--slang-mode` | idiomatic, preserve, compat |
| `--opt` | none, size, performance |
| `--matrix` | auto, row, column |
| `--samplers` | auto, combined, separate |

Use `--stage vertex|fragment|compute|geometry` for the common stages; tessellation (`hull`/`domain`), `mesh`, `task`/`amplification`, ray stages (`raygen`, `intersection`, `anyhit`, `closesthit`, `miss`, `callable`) and `auto` are also accepted, as are `pixel`, the GLSL extension names (`vert`, `frag`, `rgen`, `rchit`…) and the short HLSL names (`vs`, `ps`, `cs`, `gs`, `hs`, `ds`, `ms`, `as`). `--entry NAME` selects the entry. `-I PATH` adds an include directory and `-D NAME[=VALUE]` defines a macro. Both take a separate argument. `--confine-includes` restricts file-system includes to the include directories and the source directory.

## Output and diagnostics {#output}

Verification is enabled by default; `--no-verify` removes generated-source checks. `--invert-y` and `--half-z` apply vertex transforms. `--cache PATH` enables disk caching and `--cache-limit MIB` bounds its size (512 MiB by default, 0 for unlimited). `--jobs N` accepts 0 (automatic) to 1024.

`--reflect-json PATH` writes reflection and `--disasm PATH` writes disassembly. For a directory conversion, these enable sidecar files next to each output. Text can go to stdout; binary SPIR-V requires `-o`.

Diagnostics go to stderr with file, line, column and stage tag. Exit codes: **0** success, **1** shader/conversion failure, **2** argument or I/O error. Preserve diagnostics when invoking the CLI from a build system.
