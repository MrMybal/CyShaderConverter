#include <CyShaderConverter/CApi.h>
#include <CyShaderConverter/Version.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
static int include_file(void* user, const char* requested, const char* parent, int system,
                        const char** canonical, const char** contents, size_t* length) {
    (void)user;
    (void)parent;
    (void)system;
    if (strcmp(requested, "virtual.h"))
        return 0;
    *canonical = "virtual.h";
    *contents = "vec4 shade(){return vec4(1);}\n";
    *length = strlen(*contents);
    return 1;
}
int main(void) {
    cysc_options o;
    cysc_config c;
    cysc_options_init(&o);
    cysc_config_init(&c);
    cysc_converter* converter = cysc_create(&c);
    if (!converter)
        return 1;
    if (cysc_backend_mask() != 15u) {
        cysc_result* invalid = cysc_convert(converter, NULL, 0, &o);
        if (!invalid || cysc_result_success(invalid)) {
            cysc_result_free(invalid);
            cysc_destroy(converter);
            return 1;
        }
        cysc_result_free(invalid);
        if (cysc_convert(NULL, NULL, 0, &o) != NULL || !strlen(cysc_last_error())) {
            cysc_destroy(converter);
            return 1;
        }
        cysc_destroy(converter);
        puts("C ABI backend discovery OK");
        return 0;
    }
    o.source_language = CYSC_GLSL;
    o.target_language = CYSC_SLANG;
    o.stage = CYSC_FRAGMENT;
    o.emit_spirv = 1;
    const char* text = "#version 460\nlayout(location=0)out vec4 color;void main(){color=vec4(1);}";
    cysc_result* r = cysc_convert(converter, text, strlen(text), &o);
    int ok = r && cysc_result_success(r);
    size_t words = 0, length = 0;
    if (ok)
        ok = cysc_result_spirv(r, &words) && words > 5 && cysc_result_source(r, &length) && length > 0 &&
             strstr(cysc_result_reflection_json(r), "fragment");
    if (!ok) {
        for (size_t i = 0; i < cysc_result_diagnostic_count(r); ++i) {
            cysc_diagnostic d;
            if (cysc_result_diagnostic(r, i, &d))
                puts(d.message);
        }
    }
    cysc_result_free(r);
    o.include_callback = include_file;
    text =
        "#version 460\n#include \"virtual.h\"\nlayout(location=0)out vec4 color;void main(){color=shade();}";
    r = cysc_convert(converter, text, strlen(text), &o);
    if (!r || !cysc_result_success(r))
        ok = 0;
    cysc_result_free(r);
    if (cysc_convert(NULL, text, strlen(text), &o) != NULL || !strlen(cysc_last_error()))
        ok = 0;
    o.abi_version = 999;
    if (cysc_convert(converter, text, strlen(text), &o) != NULL)
        ok = 0;
    o.abi_version = CYSC_ABI_VERSION;
    o.include_callback = NULL;
    /* 1.2 additions: version, batch conversion, statistics. */
    if (strcmp(cysc_version(), CYSHADERCONVERTER_VERSION_STRING) != 0)
        ok = 0;
    {
        const char* fragment = "#version 460\nlayout(location=0)out vec4 color;void main(){color=vec4(0.5);}";
        cysc_batch_item items[3];
        cysc_result* results[3];
        size_t i;
        for (i = 0; i < 3; ++i) {
            items[i].source = fragment;
            items[i].length = strlen(fragment);
            items[i].options = &o;
        }
        if (!cysc_convert_batch(converter, items, 3, 2, results))
            ok = 0;
        else
            for (i = 0; i < 3; ++i) {
                if (!cysc_result_success(results[i]) ||
                    cysc_result_emission_backend(results[i]) != CYSC_EMISSION_SPIRV_CROSS ||
                    cysc_result_disk_cache_hit(results[i]))
                    ok = 0;
                cysc_result_free(results[i]);
            }
        if (cysc_convert_batch(NULL, items, 3, 2, results) || results[0] != NULL ||
            !strlen(cysc_last_error()))
            ok = 0;
    }
    cysc_destroy(converter);
    /* A configuration struct from a 1.1 caller (without the appended fields) is still accepted. */
    {
        cysc_config legacy;
        cysc_converter* old;
        cysc_config_init(&legacy);
        legacy.struct_size = offsetof(cysc_config, disk_cache_bytes);
        old = cysc_create(&legacy);
        if (!old)
            ok = 0;
        cysc_destroy(old);
        legacy.struct_size = offsetof(cysc_config, disk_cache_bytes) - 1;
        if (cysc_create(&legacy) != NULL)
            ok = 0;
    }
    return ok ? 0 : 1;
}
