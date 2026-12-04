#include <CyShaderConverter/CApi.h>
#include <CyShaderConverter/Converter.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>

using namespace CyShaderConverter;
struct cysc_converter {
    ShaderConverter value;
    explicit cysc_converter(const ConverterConfig& c) : value(c) {}
};
struct cysc_result {
    ConvertResult value;
    std::string json;
};
namespace {
thread_local std::array<char, 2048> lastError{};
void setLastError(const char* message) noexcept {
    const auto length = (std::min)(std::strlen(message), lastError.size() - 1);
    std::memcpy(lastError.data(), message, length);
    lastError[length] = 0;
}
class CallbackResolver final : public IIncludeResolver {
  public:
    cysc_include_callback callback = nullptr;
    void* user = nullptr;
    std::optional<IncludeResult> Resolve(std::string_view n, std::string_view p, bool system) const override {
        std::string name(n), parent(p);
        const char* canonical = nullptr;
        const char* contents = nullptr;
        std::size_t length = 0;
        if (!callback(user, name.c_str(), parent.c_str(), system ? 1 : 0, &canonical, &contents, &length))
            return {};
        if (!contents && length)
            throw std::runtime_error("Invalid include callback data");
        return IncludeResult{canonical ? canonical : name, std::string(contents ? contents : "", length)};
    }
};
template <class T> T enumeration(std::uint32_t n, std::uint32_t max) {
    if (n > max)
        throw std::runtime_error("Invalid option enum value");
    return static_cast<T>(n);
}
} // namespace
extern "C" {
void cysc_options_init(cysc_options* o) {
    if (!o)
        return;
    *o = {};
    o->struct_size = sizeof(*o);
    o->abi_version = CYSC_ABI_VERSION;
    o->target_language = CYSC_SLANG;
    o->entry_point = "main";
    o->source_name = "shader";
    o->hlsl_model = 1;
    o->verify_output = 1;
    o->emit_reflection = 1;
    o->auto_map_uniforms = 1;
    o->preserve_debug_names = 1;
}
void cysc_config_init(cysc_config* c) {
    if (!c)
        return;
    *c = {};
    c->struct_size = sizeof(*c);
    c->abi_version = CYSC_ABI_VERSION;
    c->cache_entries = 1024;
    c->cache_bytes = 64 * 1024 * 1024;
}
cysc_converter* cysc_create(const cysc_config* c) {
    try {
        lastError[0] = 0;
        ConverterConfig config;
        if (c) {
            if (c->struct_size < sizeof(*c) || c->abi_version != CYSC_ABI_VERSION)
                throw std::runtime_error("Unsupported config ABI");
            config.memoryCacheEntries = c->cache_entries;
            config.memoryCacheBytes = c->cache_bytes;
            if (c->disk_cache_path)
                config.diskCachePath = c->disk_cache_path;
        }
        return new cysc_converter(config);
    } catch (const std::exception& e) {
        setLastError(e.what());
        return nullptr;
    } catch (...) {
        setLastError("Unknown exception");
        return nullptr;
    }
}
void cysc_destroy(cysc_converter* c) {
    delete c;
}
cysc_result* cysc_convert(cysc_converter* c, const void* source, size_t length, const cysc_options* p) {
    try {
        lastError[0] = 0;
        if (!c || (!source && length))
            throw std::runtime_error("Invalid converter/source pointer");
        ConvertOptions o;
        CallbackResolver resolver;
        if (p) {
            if (p->struct_size < sizeof(*p) || p->abi_version != CYSC_ABI_VERSION)
                throw std::runtime_error("Unsupported options ABI");
            o.sourceLanguage = enumeration<ShaderLanguage>(p->source_language, 4);
            o.targetLanguage = enumeration<ShaderLanguage>(p->target_language, 4);
            o.stage = enumeration<ShaderStage>(p->stage, 14);
            if (p->entry_point)
                o.entryPoint = p->entry_point;
            if (p->source_name)
                o.sourceName = p->source_name;
            o.glslTarget = enumeration<GlslFlavor>(p->glsl_flavor, 4);
            o.hlslTarget = enumeration<HlslShaderModel>(p->hlsl_model, 3);
            o.slangMode = enumeration<SlangEmissionMode>(p->slang_mode, 2);
            o.optimization = enumeration<OptLevel>(p->optimization, 2);
            o.matrixLayout = enumeration<MatrixLayout>(p->matrix_layout, 2);
            o.samplerPolicy = enumeration<SamplerPolicy>(p->sampler_policy, 2);
            o.vulkanVersion = enumeration<VulkanVersion>(p->vulkan_version, 2);
            o.verifyOutput = p->verify_output != 0;
            o.emitReflection = p->emit_reflection != 0;
            o.emitSpirv = p->emit_spirv != 0;
            o.emitSpirvDisassembly = p->emit_disassembly != 0;
            o.invertY = p->invert_y != 0;
            o.halfZ = p->half_z != 0;
            o.autoMapOpenGLUniforms = p->auto_map_uniforms != 0;
            o.preserveDebugNames = p->preserve_debug_names != 0;
            if ((p->define_count && !p->defines) || (p->include_path_count && !p->include_paths))
                throw std::runtime_error("Invalid option arrays");
            for (size_t i = 0; i < p->define_count; ++i) {
                if (!p->defines[i].name)
                    throw std::runtime_error("Null macro name");
                o.defines.push_back({p->defines[i].name, p->defines[i].value ? p->defines[i].value : "1"});
            }
            for (size_t i = 0; i < p->include_path_count; ++i) {
                if (!p->include_paths[i])
                    throw std::runtime_error("Null include path");
                o.includePaths.emplace_back(p->include_paths[i]);
            }
            if (p->include_callback) {
                resolver.callback = p->include_callback;
                resolver.user = p->include_user;
                o.includeResolver = &resolver;
            }
        }
        auto result = std::make_unique<cysc_result>();
        result->value = c->value.Convert({static_cast<const char*>(source ? source : ""), length}, o);
        result->json = result->value.reflection.ToJson();
        return result.release();
    } catch (const std::exception& e) {
        setLastError(e.what());
        return nullptr;
    } catch (...) {
        setLastError("Unknown exception");
        return nullptr;
    }
}
void cysc_result_free(cysc_result* r) {
    delete r;
}
int cysc_result_success(const cysc_result* r) {
    return r && r->value.success;
}
const char* cysc_result_source(const cysc_result* r, size_t* n) {
    if (n)
        *n = r ? r->value.targetSource.size() : 0;
    return r ? r->value.targetSource.c_str() : nullptr;
}
const uint32_t* cysc_result_spirv(const cysc_result* r, size_t* n) {
    if (n)
        *n = r ? r->value.spirv.size() : 0;
    return r ? r->value.spirv.data() : nullptr;
}
const char* cysc_result_reflection_json(const cysc_result* r) {
    return r ? r->json.c_str() : nullptr;
}
const char* cysc_result_disassembly(const cysc_result* r) {
    return r ? r->value.spirvDisassembly.c_str() : nullptr;
}
size_t cysc_result_diagnostic_count(const cysc_result* r) {
    return r ? r->value.diagnostics.size() : 0;
}
int cysc_result_diagnostic(const cysc_result* r, size_t i, cysc_diagnostic* out) {
    if (!r || !out || i >= r->value.diagnostics.size())
        return 0;
    const auto& d = r->value.diagnostics[i];
    *out = {static_cast<uint32_t>(d.severity),
            d.message.c_str(),
            d.file.c_str(),
            d.line,
            d.column,
            d.stageTag.c_str()};
    return 1;
}
double cysc_result_duration_us(const cysc_result* r) {
    return r ? r->value.stats.durationMicroseconds : 0;
}
int cysc_result_cache_hit(const cysc_result* r) {
    return r && r->value.stats.cacheHit;
}
uint32_t cysc_backend_mask(void) {
    auto b = ShaderConverter::Backends();
    return (b.slang ? 1u : 0u) | (b.glslang ? 2u : 0u) | (b.spirvCross ? 4u : 0u) | (b.spirvTools ? 8u : 0u);
}
const char* cysc_last_error(void) {
    return lastError.data();
}
}
