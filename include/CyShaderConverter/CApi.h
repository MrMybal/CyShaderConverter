#pragma once
#include "Export.h"
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CYSC_ABI_VERSION 1u
typedef struct cysc_converter cysc_converter;
typedef struct cysc_result cysc_result;
typedef enum cysc_language {
    CYSC_AUTO = 0,
    CYSC_SLANG = 1,
    CYSC_GLSL = 2,
    CYSC_HLSL = 3,
    CYSC_SPIRV = 4
} cysc_language;
typedef enum cysc_stage {
    CYSC_STAGE_AUTO = 0,
    CYSC_VERTEX = 1,
    CYSC_FRAGMENT = 2,
    CYSC_COMPUTE = 3,
    CYSC_GEOMETRY = 4,
    CYSC_TESS_CONTROL = 5,
    CYSC_TESS_EVALUATION = 6,
    CYSC_MESH = 7,
    CYSC_TASK = 8,
    CYSC_RAYGEN = 9,
    CYSC_INTERSECTION = 10,
    CYSC_ANY_HIT = 11,
    CYSC_CLOSEST_HIT = 12,
    CYSC_MISS = 13,
    CYSC_CALLABLE = 14
} cysc_stage;
typedef struct cysc_define {
    const char* name;
    const char* value;
} cysc_define;
/* Return 1 on success. Returned strings are copied before the next callback invocation.
   A converter can call this callback concurrently during batch conversion. */
typedef int (*cysc_include_callback)(void* user, const char* requested, const char* parent, int system,
                                     const char** canonical, const char** contents, size_t* length);
typedef struct cysc_options {
    size_t struct_size;
    uint32_t abi_version;
    cysc_language source_language, target_language;
    cysc_stage stage;
    const char* entry_point;
    const char* source_name;
    uint32_t glsl_flavor, hlsl_model, slang_mode, optimization, matrix_layout, sampler_policy, vulkan_version;
    int verify_output, emit_reflection, emit_spirv, emit_disassembly, invert_y, half_z, auto_map_uniforms,
        preserve_debug_names;
    const cysc_define* defines;
    size_t define_count;
    const char* const* include_paths;
    size_t include_path_count;
    cysc_include_callback include_callback;
    void* include_user;
} cysc_options;
typedef struct cysc_config {
    size_t struct_size;
    uint32_t abi_version;
    size_t cache_entries, cache_bytes;
    const char* disk_cache_path;
    /* Fields below were appended in 1.2; callers built against 1.1 pass a smaller struct_size
       and keep the defaults. */
    size_t disk_cache_bytes; /* 0 = unlimited */
    size_t max_source_bytes;
    uint32_t max_include_depth;
    int confine_includes;
} cysc_config;
typedef enum cysc_emission_backend {
    CYSC_EMISSION_NONE = 0,
    CYSC_EMISSION_SLANG = 1,
    CYSC_EMISSION_SPIRV_CROSS = 2,
    CYSC_EMISSION_SOURCE_MODERNIZER = 3
} cysc_emission_backend;
typedef struct cysc_batch_item {
    const void* source;
    size_t length;
    const cysc_options* options; /* NULL selects the defaults of cysc_options_init */
} cysc_batch_item;
typedef struct cysc_diagnostic {
    uint32_t severity;
    const char* message;
    const char* file;
    uint32_t line, column;
    const char* stage_tag;
} cysc_diagnostic;
CYSHADERCONVERTER_API void cysc_options_init(cysc_options*);
CYSHADERCONVERTER_API void cysc_config_init(cysc_config*);
CYSHADERCONVERTER_API cysc_converter* cysc_create(const cysc_config*);
CYSHADERCONVERTER_API void cysc_destroy(cysc_converter*);
CYSHADERCONVERTER_API cysc_result* cysc_convert(cysc_converter*, const void* source, size_t length,
                                                const cysc_options*);
CYSHADERCONVERTER_API void cysc_result_free(cysc_result*);
CYSHADERCONVERTER_API int cysc_result_success(const cysc_result*);
CYSHADERCONVERTER_API const char* cysc_result_source(const cysc_result*, size_t* length);
CYSHADERCONVERTER_API const uint32_t* cysc_result_spirv(const cysc_result*, size_t* word_count);
CYSHADERCONVERTER_API const char* cysc_result_reflection_json(const cysc_result*);
CYSHADERCONVERTER_API const char* cysc_result_disassembly(const cysc_result*);
CYSHADERCONVERTER_API size_t cysc_result_diagnostic_count(const cysc_result*);
CYSHADERCONVERTER_API int cysc_result_diagnostic(const cysc_result*, size_t index, cysc_diagnostic*);
CYSHADERCONVERTER_API double cysc_result_duration_us(const cysc_result*);
CYSHADERCONVERTER_API int cysc_result_cache_hit(const cysc_result*);
CYSHADERCONVERTER_API int cysc_result_disk_cache_hit(const cysc_result*);
CYSHADERCONVERTER_API cysc_emission_backend cysc_result_emission_backend(const cysc_result*);
/* Converts count items with up to max_threads workers (0 = hardware concurrency). On success
   returns 1 and stores one result per item in results, each released with cysc_result_free.
   On an invalid argument returns 0, stores NULL everywhere and sets cysc_last_error. Include
   callbacks may be invoked concurrently. */
CYSHADERCONVERTER_API int cysc_convert_batch(cysc_converter*, const cysc_batch_item* items, size_t count,
                                             uint32_t max_threads, cysc_result** results);
/* Library version, e.g. "1.2.0". */
CYSHADERCONVERTER_API const char* cysc_version(void);
CYSHADERCONVERTER_API uint32_t cysc_backend_mask(void);
/* Thread-local error, valid until the next C ABI operation on this thread. */
CYSHADERCONVERTER_API const char* cysc_last_error(void);
#ifdef __cplusplus
}
#endif
