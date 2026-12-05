---
id: c-api
title: C ABI reference
description: Create a converter, inspect borrowed results and release opaque handles.
section: Reference
parent: overview
order: 80
kind: api
revision: 2
---

## Ownership and initialization {#ownership}

Include `CyShaderConverter/CApi.h`. Initialize option/config structures through `cysc_options_init` and `cysc_config_init`; do not recreate defaults manually. Their `struct_size` and `abi_version` are checked. The current opaque C ABI is version 1. Since 1.2, `cysc_config` ends with `disk_cache_bytes`, `max_source_bytes`, `max_include_depth` and `confine_includes`; a caller compiled against 1.1 passes a smaller `struct_size` and keeps their defaults.

`cysc_create` returns a converter handle and `cysc_convert` returns an owning result handle. A shader error normally returns a non-null result with success false. A null handle indicates an argument, ABI or allocation error: inspect the thread-local `cysc_last_error()` string, bounded to 2047 bytes.

## Complete C example {#example}

```c
#include <CyShaderConverter/CApi.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    cysc_options options;
    cysc_options_init(&options);
    options.source_language = CYSC_GLSL;
    options.target_language = CYSC_SLANG;
    options.stage = CYSC_FRAGMENT;
    cysc_converter* converter = cysc_create(NULL);
    if (!converter) return 1;
    const char* text = "#version 460\nlayout(location=0)out vec4 c;"
                       "void main(){c=vec4(1);}";
    cysc_result* result = cysc_convert(converter, text, strlen(text), &options);
    int ok = result && cysc_result_success(result);
    if (ok) {
        size_t length = 0;
        const char* output = cysc_result_source(result, &length);
        fwrite(output, 1, length, stdout);
    }
    cysc_result_free(result);
    cysc_destroy(converter);
    return ok ? 0 : 1;
}
```

## Inspect a result {#getters}

| Function | Result |
|---|---|
| `cysc_result_success` | Nonzero on shader success |
| `cysc_result_source` | Borrowed target text; length in bytes |
| `cysc_result_spirv` | Borrowed uint32 words; count in words |
| `cysc_result_reflection_json` | Borrowed reflection JSON |
| `cysc_result_disassembly` | Borrowed disassembly text |
| `cysc_result_diagnostic_count`, `cysc_result_diagnostic` | Structured diagnostic enumeration |
| `cysc_result_duration_us`, `cysc_result_cache_hit`, `cysc_result_disk_cache_hit` | Conversion statistics |
| `cysc_result_emission_backend` | Backend that emitted the text (`CYSC_EMISSION_*`) |

Borrowed pointers remain valid until `cysc_result_free`. Do not free individual strings using another allocator. A result can outlive its converter. Call `cysc_result_free` and `cysc_destroy` exactly once per owned handle.

`cysc_backend_mask()` uses Slang=1, glslang=2, SPIRV-Cross=4 and SPIRV-Tools=8. `cysc_version()` returns the library version string. Numeric profile options follow the C++ enum order in `Types.h`.

## Batch conversion {#batch}

`cysc_convert_batch(converter, items, count, max_threads, results)` converts an array of `cysc_batch_item` (source, byte length, options or NULL for the defaults) and stores one owning result per item, in input order. It returns 1 on success. On an invalid argument it returns 0, stores NULL in every slot and sets `cysc_last_error()`. Free each result with `cysc_result_free`.

## Includes and linking {#integration}

`cysc_include_callback` supplies canonical name, contents and byte length. Returned strings are copied before the next callback. Keep callback state alive and thread-safe for concurrent conversions.

Shared C consumers do not require a C++ source file. Static linking needs a C++ linker/runtime and the private SDK libraries. The C++ API uses STL layouts and requires compatible runtimes and recompilation across layout-changing upgrades.
