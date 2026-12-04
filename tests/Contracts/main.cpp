#include "../Test.h"
#include <atomic>
#include <thread>
using namespace CyShaderConverter;
namespace {
ConvertOptions opts(ShaderLanguage from = ShaderLanguage::Glsl, ShaderLanguage to = ShaderLanguage::Slang,
                    ShaderStage stage = ShaderStage::Fragment) {
    ConvertOptions o;
    o.sourceLanguage = from;
    o.targetLanguage = to;
    o.stage = stage;
    o.emitSpirv = true;
    return o;
}
void matrix(ShaderConverter& c) {
    const ShaderLanguage languages[] = {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang};
    const std::string files[] = {"basic.frag", "basic.hlsl", "basic.slang"};
    for (std::size_t i = 0; i < 3; ++i)
        for (auto to :
             {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang, ShaderLanguage::Spirv}) {
            auto o = opts(languages[i], to);
            auto r = c.Convert(corpus(files[i]), o);
            success(r, "Matrix " + files[i] + " -> " + std::to_string(int(to)));
            require(!r.spirv.empty(), "Missing SPIR-V");
            require(!r.reflection.entryPoints.empty(), "Missing entry point");
        }
}
void stages(ShaderConverter& c) {
    for (const auto& [file, s] :
         std::vector<std::pair<std::string, ShaderStage>>{{"basic.frag", ShaderStage::Fragment},
                                                          {"skinning.vert", ShaderStage::Vertex},
                                                          {"particles.comp", ShaderStage::Compute},
                                                          {"passthrough.geom", ShaderStage::Geometry}})
        for (auto target :
             {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang, ShaderLanguage::Spirv}) {
            auto r = c.Convert(corpus(file), opts(ShaderLanguage::Glsl, target, s));
            success(r, "Stage " + file + " -> " + std::to_string(int(target)));
            require(r.reflection.entryPoints[0].stage == s, "Wrong reflected stage");
        }
}
void diagnostics(ShaderConverter& c) {
    for (auto language : {ShaderLanguage::Glsl, ShaderLanguage::Slang, ShaderLanguage::Hlsl}) {
        auto o = opts(language, ShaderLanguage::Spirv);
        o.sourceName = "broken.shader";
        std::string text =
            language == ShaderLanguage::Glsl
                ? "#version 460\nlayout(location=0)out vec4 c;\nvoid main(){c=invalid_symbol;}\n"
                : "float4 main():SV_Target0 {\nreturn invalid_symbol;\n}";
        auto r = c.Convert(text, o);
        require(!r.success, "Bad shader accepted");
        bool located = false;
        for (const auto& d : r.diagnostics)
            if (d.severity == DiagnosticSeverity::Error && d.line > 0 && d.column > 0 &&
                d.file == o.sourceName)
                located = true;
        require(located, "Missing structured diagnostic location");
    }
    auto o = opts(ShaderLanguage::Slang, ShaderLanguage::Spirv);
    o.sourceName = "folder (1)/warning_and_error.slang";
    for (unsigned iteration = 0; iteration < 2; ++iteration) {
        c.ClearCache();
        auto warning = c.Convert("[shader(\"fragment\")]float4 main():SV_Target0{uint errorCount=1.5;return "
                                 "float4(float(errorCount),0,0,1);}",
                                 o);
        success(warning, "A warning or source identifier must not be classified as an error");
        bool located = false;
        for (const auto& d : warning.diagnostics)
            if (d.severity == DiagnosticSeverity::Warning && d.file == o.sourceName && d.line > 0 &&
                d.column > 0)
                located = true;
        require(located, "Warning location lost, including after compiler session reuse");
    }
}
void includes(ShaderConverter& c) {
    MemoryIncludeResolver files;
    files.Add("common/colors.h", "#include \"values.h\"\nvec4 shade(){return vec4(VALUE);}\n");
    files.Add("common/values.h", "#define VALUE 0.25\n");
    auto o = opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv);
    o.includeResolver = &files;
    o.sourceName = "main.frag";
    std::string source =
        "#version 460\n#include \"common/colors.h\"\nlayout(location=0)out vec4 c;void main(){c=shade();}\n";
    auto a = c.Convert(source, o);
    success(a, "Nested virtual includes");
    files.Add("common/values.h", "#define VALUE 0.75\n");
    auto b = c.Convert(source, o);
    success(b, "Changed virtual include");
    require(!b.stats.cacheHit && a.spirv != b.spirv, "Stale include cache hit");
    files.Add("cycle.h", "#include \"cycle.h\"\n");
    auto bad = c.Convert("#version 460\n#include \"cycle.h\"\nvoid main(){}", o);
    require(!bad.success, "Include cycle accepted");
    files.Add("guarded.h", "#ifndef CYSC_GUARDED\n#define CYSC_GUARDED\n#include \"guarded.h\"\n#endif\n");
    success(
        c.Convert(
            "#version 460\n#include \"guarded.h\"\nlayout(location=0)out vec4 c;void main(){c=vec4(1);}", o),
        "Guarded recursive include");
    auto inactive = c.Convert("#version 460\n#if 0\n#include \"missing.h\"\n#endif\nlayout(location=0)out "
                              "vec4 c;void main(){c=vec4(1);}",
                              o);
    success(inactive, "Inactive include");
    files.Add("virtual.h", "float4 shade(){return float4(1,0,0,1);}\n");
    o = opts(ShaderLanguage::Slang, ShaderLanguage::Spirv);
    o.includeResolver = &files;
    success(
        c.Convert("#include \"virtual.h\"\n[shader(\"fragment\")] float4 main():SV_Target0{return shade();}",
                  o),
        "Slang virtual include");
    files.Add("util.slang", "public float4 shade(){return float4(0,1,0,1);}\n");
    success(c.Convert("import util;\n[shader(\"fragment\")] float4 main():SV_Target0{return shade();}", o),
            "Slang virtual import");
    auto slangCycle = c.Convert(
        "#include \"cycle.h\"\n[shader(\"fragment\")] float4 main():SV_Target0{return float4(1);}", o);
    require(!slangCycle.success, "Slang include cycle accepted");
}
void reflection(ShaderConverter& c) {
    auto r = c.Convert(corpus("pbr.frag"), opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv));
    success(r, "PBR reflection");
    require(r.reflection.resources.size() == 3, "PBR resource count");
    bool ubo = false, push = false, sampler = false;
    for (const auto& b : r.reflection.resources) {
        if (b.kind == ResourceKind::UniformBuffer) {
            ubo = b.binding == 2 && b.descriptorSet == 1 && b.members.size() == 2 &&
                  b.members[1].offset == 16 && b.byteSize == 32;
        }
        push |= b.kind == ResourceKind::PushConstant;
        sampler |= b.kind == ResourceKind::SampledImage && b.binding == 4 && b.descriptorSet == 1;
    }
    require(ubo && push && sampler, "Incorrect PBR metadata");
    require(r.reflection.inputs.size() == 2 && r.reflection.outputs.size() == 1, "IO metadata");
    require(r.reflection.ToJson().find("byteSize") != std::string::npos, "Reflection JSON missing fields");
    auto m = c.Convert(corpus("skinning.vert"),
                       opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv, ShaderStage::Vertex));
    success(m, "Matrix reflection");
    auto& member = m.reflection.resources[0].members[0];
    require(member.matrixStride == 16 && member.matrixLayout == MatrixLayout::ColumnMajor,
            "Matrix reflection layout");
}
void threading(ShaderConverter& c) {
    std::vector<BatchItem> items;
    for (int i = 0; i < 24; ++i) {
        auto o = opts();
        o.sourceName = "batch" + std::to_string(i) + ".frag";
        items.push_back({corpus("basic.frag"), o});
    }
    auto results = c.ConvertBatch(items, 8);
    for (const auto& r : results)
        success(r, "Batch threading");
    std::atomic<int> errors{0};
    std::vector<std::jthread> workers;
    for (int i = 0; i < 8; ++i)
        workers.emplace_back([&]() {
            for (int j = 0; j < 4; ++j)
                if (!c.Convert(corpus("basic.hlsl"), opts(ShaderLanguage::Hlsl, ShaderLanguage::Slang))
                         .success)
                    ++errors;
        });
    workers.clear();
    require(errors == 0, "Concurrent conversions failed");
}
void cache(ShaderConverter& c) {
    auto o = opts();
    auto src = corpus("basic.frag");
    c.ClearCache();
    auto a = c.Convert(src, o);
    success(a, "Cache warm");
    auto b = c.Convert(src, o);
    success(b, "Cache hit");
    require(!a.stats.cacheHit && b.stats.cacheHit && a.targetSource == b.targetSource,
            "Cache result mismatch");
    o.defines.push_back({"UNUSED", "1"});
    auto d = c.Convert(src, o);
    success(d, "Define cache key");
    require(!d.stats.cacheHit, "Options omitted from cache key");
    require(c.GetCacheStats().hits > 0, "Cache statistics");
    auto path = std::filesystem::temp_directory_path() / "cysc-contract-disk";
    ConverterConfig config;
    config.diskCachePath = path.string();
    config.memoryCacheEntries = 0;
    ShaderConverter disk(config);
    auto first = disk.Convert(src, o);
    success(first, "Disk write");
    ShaderConverter reopened(config);
    auto second = reopened.Convert(src, o);
    success(second, "Disk read");
    require(second.stats.diskCacheHit && second.targetSource == first.targetSource, "Disk persistence");
    require(second.reflection.ToJson() == first.reflection.ToJson(), "Disk reflection differs");
    ConverterConfig tinyConfig;
    tinyConfig.memoryCacheEntries = 1;
    ShaderConverter tiny(tinyConfig);
    success(tiny.Convert(src, o), "One-entry cache populate");
    require(tiny.Convert(src, o).stats.cacheHit, "One-entry cache did not retain its entry");
}
void modes(ShaderConverter& c) {
    for (auto mode :
         {SlangEmissionMode::Idiomatic, SlangEmissionMode::PreserveSource, SlangEmissionMode::CompatHlsl}) {
        auto o = opts(ShaderLanguage::Hlsl);
        o.slangMode = mode;
        auto r = c.Convert(corpus("basic.hlsl"), o);
        success(r, "Slang emission mode");
        if (mode != SlangEmissionMode::Idiomatic)
            require(r.targetSource.find("Preserve this comment") != std::string::npos, "Comment lost");
        require(r.targetSource.find("[shader(\"fragment\")]") != std::string::npos,
                "Missing entry attribute");
    }
}
void coordinates(ShaderConverter& c) {
    auto o = opts(ShaderLanguage::Glsl, ShaderLanguage::Glsl, ShaderStage::Vertex);
    std::string src = "#version 460\nvoid main(){gl_Position=vec4(1,2,-1,1);}";
    auto a = c.Convert(src, o);
    success(a, "Coordinates baseline");
    o.invertY = true;
    o.halfZ = true;
    auto b = c.Convert(src, o);
    success(b, "Coordinate transform");
    require(a.spirv != b.spirv, "Coordinate flags had no effect");
    require(b.targetSource.find("0.5") != std::string::npos, "Half-Z code missing");
}
void options(ShaderConverter& c) {
    for (auto opt : {OptLevel::None, OptLevel::Size, OptLevel::Performance}) {
        auto o = opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv);
        o.optimization = opt;
        o.emitSpirvDisassembly = true;
        auto r = c.Convert(corpus("pbr.frag"), o);
        success(r, "Optimization/disassembly");
        require(r.spirvDisassembly.find("OpEntryPoint") != std::string::npos, "Missing disassembly");
    }
    auto r = c.Reflect(corpus("basic.frag"), opts());
    success(r, "Reflect");
    auto o = opts(ShaderLanguage::Spirv, ShaderLanguage::Glsl);
    auto back = c.Convert({reinterpret_cast<const char*>(r.spirv.data()), r.spirv.size() * 4}, o);
    success(back, "SPIR-V input");
    for (auto version : {VulkanVersion::V1_2, VulkanVersion::V1_3, VulkanVersion::V1_4}) {
        o = opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv);
        o.vulkanVersion = version;
        success(c.Convert(corpus("basic.frag"), o), "Vulkan version");
    }
}
void advanced(ShaderConverter& c) {
    for (auto flavor : {GlslFlavor::Vulkan460, GlslFlavor::Vulkan450, GlslFlavor::OpenGL460,
                        GlslFlavor::OpenGL450, GlslFlavor::OpenGL330})
        for (auto language : {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang}) {
            auto o = opts(language, ShaderLanguage::Glsl);
            o.glslTarget = flavor;
            auto file = language == ShaderLanguage::Glsl   ? "basic.frag"
                        : language == ShaderLanguage::Hlsl ? "basic.hlsl"
                                                           : "basic.slang";
            success(c.Convert(corpus(file), o), "GLSL flavor " + std::to_string(int(flavor)));
        }
    for (auto model :
         {HlslShaderModel::SM5_0, HlslShaderModel::SM6_0, HlslShaderModel::SM6_2, HlslShaderModel::SM6_6}) {
        auto o = opts(ShaderLanguage::Glsl, ShaderLanguage::Hlsl);
        o.hlslTarget = model;
        success(c.Convert(corpus("basic.frag"), o), "HLSL model");
    }
    for (auto policy : {SamplerPolicy::Combined, SamplerPolicy::Separate})
        for (auto target :
             {ShaderLanguage::Spirv, ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang}) {
            auto o = opts(ShaderLanguage::Glsl, target);
            o.samplerPolicy = policy;
            auto r = c.Convert(corpus("pbr.frag"), o);
            success(r, "Sampler policy " + std::to_string(int(policy)) + " target " +
                           std::to_string(int(target)));
            bool combined = false;
            for (const auto& resource : r.reflection.resources)
                combined |= resource.kind == ResourceKind::SampledImage;
            require(combined == (policy == SamplerPolicy::Combined), "Wrong sampler reflection");
        }
    std::string separate = "[[vk::binding(1,0)]] Texture2D<float4> tex; [[vk::binding(2,0)]] SamplerState "
                           "smp; float4 main(float2 uv:TEXCOORD0):SV_Target0{return tex.Sample(smp,uv);}";
    auto o = opts(ShaderLanguage::Hlsl, ShaderLanguage::Slang);
    o.samplerPolicy = SamplerPolicy::Combined;
    success(c.Convert(separate, o), "Separate to combined sampler");
    MemoryIncludeResolver files;
    files.Add("computed.h", "float4 shade(){return float4(0.25);}\n");
    o = opts(ShaderLanguage::Slang, ShaderLanguage::Spirv);
    o.includeResolver = &files;
    std::string macro = "#define HEADER \"computed.h\"\n#include HEADER\n[shader(\"fragment\")] float4 "
                        "main():SV_Target0{return shade();}\n";
    auto a = c.Convert(macro, o);
    success(a, "Macro include");
    files.Add("computed.h", "float4 shade(){return float4(0.75);}\n");
    auto b = c.Convert(macro, o);
    success(b, "Changed macro include");
    require(!b.stats.cacheHit && a.spirv != b.spirv, "Stale computed include");
    o = opts(ShaderLanguage::Hlsl, ShaderLanguage::Spirv, ShaderStage::Vertex);
    std::string matrix = "cbuffer Scene:register(b0){float4x4 M;};float4 main(float3 "
                         "p:POSITION):SV_Position{return mul(M,float4(p,1));}";
    o.matrixLayout = MatrixLayout::RowMajor;
    auto row = c.Convert(matrix, o);
    success(row, "Row-major matrix");
    o.matrixLayout = MatrixLayout::ColumnMajor;
    auto col = c.Convert(matrix, o);
    success(col, "Column-major matrix");
    require(row.spirv != col.spirv, "Matrix layout flag ignored");
    auto corrupted = col.reflection;
    corrupted.resources[0].members[0].offset += 16;
    std::string reason;
    require(!col.reflection.InterfaceEquivalent(corrupted, &reason) && !reason.empty(),
            "Interface checker missed a layout regression");
    o = opts();
    o.preserveDebugNames = false;
    o.emitSpirvDisassembly = true;
    auto stripped = c.Convert(corpus("pbr.frag"), o);
    success(stripped, "Strip names after synthesis");
    require(stripped.spirvDisassembly.find("OpName ") == std::string::npos, "Debug names were not stripped");
    o = opts(ShaderLanguage::Glsl, ShaderLanguage::Spirv);
    auto lifted =
        c.Convert("#version 460\nlayout(set=0,binding=15)uniform Existing{vec4 value;} existing;uniform "
                  "float time;layout(location=0)out vec4 c;void main(){c=existing.value*time;}",
                  o);
    success(lifted, "Uniform lift binding collision");
    require(lifted.reflection.resources.size() == 2, "Missing lifted buffer");
    require(lifted.reflection.resources[0].binding != lifted.reflection.resources[1].binding,
            "Lifted uniform binding collided");
    auto systemInterface = col.reflection;
    for (auto& output : systemInterface.outputs)
        if (output.builtIn) {
            output.semantic = "SV_Depth";
            break;
        }
    require(!col.reflection.InterfaceEquivalent(systemInterface),
            "Interface checker missed a builtin regression");
    o = opts(ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderStage::Vertex);
    require(!c.Convert("#version 460\nvoid main(){gl_Position=vec4(0,0,0,1);gl_PointSize=3;}", o).success,
            "Unrepresentable HLSL point size was silently discarded");
}
} // namespace
int main(int argc, char** argv) {
    try {
        require(argc == 2, "Group argument required");
        ShaderConverter c;
        auto b = c.Backends();
        if (!(b.slang && b.glslang && b.spirvCross && b.spirvTools)) {
            auto r = c.Convert("void main(){}", opts());
            require(!r.success, "Unavailable backend unexpectedly succeeded");
            if (b.spirvTools && (b.slang || b.glslang)) {
                auto input = b.glslang ? ShaderLanguage::Glsl : ShaderLanguage::Slang;
                auto available = opts(input, ShaderLanguage::Spirv);
                available.emitReflection = b.spirvCross;
                success(c.Convert(corpus(b.glslang ? "basic.frag" : "basic.slang"), available),
                        "Available modular frontend");
                if (b.glslang && b.spirvCross && !b.slang) {
                    available = opts(ShaderLanguage::Glsl, ShaderLanguage::Hlsl);
                    success(c.Convert(corpus("basic.frag"), available), "HLSL verification without Slang");
                    available = opts(ShaderLanguage::Hlsl, ShaderLanguage::Glsl);
                    success(c.Convert(corpus("basic.hlsl"), available), "glslang HLSL fallback");
                }
            }
            std::cout << "Modular build: unavailable backend diagnostic verified\n";
            return 0;
        }
        std::string group = argv[1];
        if (group == "matrix")
            matrix(c);
        else if (group == "stages")
            stages(c);
        else if (group == "diagnostics")
            diagnostics(c);
        else if (group == "includes")
            includes(c);
        else if (group == "reflection")
            reflection(c);
        else if (group == "threading")
            threading(c);
        else if (group == "cache")
            cache(c);
        else if (group == "modes")
            modes(c);
        else if (group == "coordinates")
            coordinates(c);
        else if (group == "options")
            options(c);
        else if (group == "advanced")
            advanced(c);
        else
            throw std::runtime_error("Unknown group");
        std::cout << group << " PASS\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
