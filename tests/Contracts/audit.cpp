#include "../Test.h"
#include <set>
#include <thread>
using namespace CyShaderConverter;
namespace {
ConvertOptions options(ShaderLanguage language, ShaderLanguage target = ShaderLanguage::Spirv) {
    ConvertOptions o;
    o.sourceLanguage = language;
    o.targetLanguage = target;
    o.stage = ShaderStage::Fragment;
    o.emitSpirv = true;
    return o;
}
std::string mainSource(ShaderLanguage language, std::string directive) {
    return language == ShaderLanguage::Glsl
               ? "#version 460\n" + directive +
                     "\nlayout(location=0)out vec4 color;void main(){color=shade();}"
               : directive + "\nfloat4 main():SV_Target0{return shade();}";
}
void includes() {
    for (auto language : {ShaderLanguage::Glsl, ShaderLanguage::Slang, ShaderLanguage::Hlsl}) {
        MemoryIncludeResolver resolver;
        const bool glsl = language == ShaderLanguage::Glsl;
        resolver.Add("folder/a.h", "#include \"b.h\"\n");
        resolver.Add("folder/b.h",
                     glsl ? "vec4 shade(){return vec4(0.25);}" : "float4 shade(){return float4(0.25);}");
        auto source = mainSource(language, "#include \"folder/a.h\"");
        auto o = options(language);
        o.includeResolver = &resolver;
        ConverterConfig config;
        config.maxIncludeDepth = 1;
        ShaderConverter shallow(config);
        auto limited = shallow.Convert(source, o);
        require(!limited.success, "Include depth quota ignored for " + std::to_string(int(language)));
        bool reported = false;
        for (const auto& d : limited.diagnostics)
            reported |= d.message.find("maxIncludeDepth") != std::string::npos;
        require(reported, "Depth quota diagnostic absent");
        config.maxIncludeDepth = 2;
        ShaderConverter correct(config);
        success(correct.Convert(source, o), "Exact include depth");
        config.maxSourceBytes = source.size() + 25;
        ShaderConverter small(config);
        require(!small.Convert(source, o).success, "Resolved byte quota ignored");
        resolver.Add("huge.h", std::string(4096, ' '));
        source = mainSource(language, "#if 0\n#include \"huge.h\"\n#endif\n" +
                                          (glsl ? std::string("vec4 shade(){return vec4(1);}")
                                                : std::string("float4 shade(){return float4(1);}")));
        config.maxSourceBytes = source.size() + 8;
        ShaderConverter inactive(config);
        success(inactive.Convert(source, o), "Inactive includes must not consume quotas");
        if (!glsl) {
            source = mainSource(language, "#define HEADER \"folder/a.h\"\n#include HEADER");
            config = {};
            ShaderConverter cached(config);
            auto first = cached.Convert(source, o);
            success(first, "Computed include");
            auto hit = cached.Convert(source, o);
            success(hit, "Computed include cache hit");
            require(hit.stats.cacheHit, "Computed include still disables cache");
            resolver.Add("folder/b.h", "float4 shade(){return float4(0.75);}");
            auto changed = cached.Convert(source, o);
            success(changed, "Computed dependency changed");
            require(!changed.stats.cacheHit && changed.spirv != first.spirv,
                    "Computed dependency cache stale");
            config.maxIncludeDepth = 1;
            ShaderConverter macroShallow(config);
            require(!macroShallow.Convert(source, o).success, "Macro include depth ignored");
            config = {};
            config.diskCachePath = (std::filesystem::temp_directory_path() /
                                    ("cysc-audit-macro-" + std::to_string(int(language))))
                                       .string();
            config.memoryCacheEntries = 0;
            ShaderConverter disk(config);
            success(disk.Convert(source, o), "Macro disk populate");
            ShaderConverter reopened(config);
            auto persisted = reopened.Convert(source, o);
            success(persisted, "Macro disk reopen");
            require(persisted.stats.diskCacheHit, "Compiler-observed dependency manifest not persistent");
            resolver.Add("folder/b.h", "float4 shade(){return float4(0.125);}");
            auto mutation = reopened.Convert(source, o);
            success(mutation, "Disk include mutation");
            require(mutation.spirv != persisted.spirv,
                    "Persistent include manifest allowed stale disk result");
        }
    }
}
void routing() {
    ShaderConverter converter;
    for (auto language : {ShaderLanguage::Slang, ShaderLanguage::Hlsl})
        for (auto target : {ShaderLanguage::Glsl, ShaderLanguage::Hlsl}) {
            if (language == ShaderLanguage::Hlsl && target == ShaderLanguage::Hlsl)
                continue;
            auto o = options(language, target);
            auto result = converter.Convert(
                corpus(language == ShaderLanguage::Slang ? "basic.slang" : "basic.hlsl"), o);
            success(result, "Native compiler emission");
            require(result.stats.emissionBackend == EmissionBackend::Slang, "Native Slang route unused");
        }
}
void profiles() {
    ShaderConverter converter;
    auto o = options(ShaderLanguage::Glsl, ShaderLanguage::Glsl);
    const std::string source = "#version 460\nlayout(location=0)out vec4 c;layout(set=0,binding=1)uniform "
                               "A{vec4 a;};layout(set=2,binding=1)uniform B{vec4 "
                               "b;};layout(push_constant)uniform Push{vec4 p;};void main(){c=a+b+p;}";
    for (auto flavor : {GlslFlavor::OpenGL330, GlslFlavor::OpenGL450, GlslFlavor::OpenGL460}) {
        o.glslTarget = flavor;
        auto result = converter.Convert(source, o);
        success(result, "OpenGL profile and descriptor flattening");
        auto backOptions = o;
        backOptions.sourceLanguage = ShaderLanguage::Glsl;
        backOptions.targetLanguage = ShaderLanguage::Spirv;
        auto back = converter.Convert(result.targetSource, backOptions);
        success(back, "OpenGL target interface");
        std::string reason;
        auto equal = result.reflection.InterfaceEquivalent(back.reflection, &reason);
        require(equal, "OpenGL returned reflection does not describe target: " + reason);
        std::set<std::uint32_t> bindings;
        for (const auto& r : result.reflection.resources) {
            require(r.descriptorSet == 0, "OpenGL set survived");
            require(bindings.insert(r.binding).second, "OpenGL descriptors collided");
        }
    }
    o = options(ShaderLanguage::Slang);
    o.stage = ShaderStage::Auto;
    auto module =
        "[shader(\"fragment\")]float4 unused():SV_Target0{return 1;}\n" + corpus("triangle.mesh.slang");
    auto result = converter.Convert(module, o);
    success(result, "Selected mesh stage inference");
    require(result.reflection.entryPoints[0].stage == ShaderStage::Mesh,
            "Stage inference selected another entry");
    for (auto model :
         {HlslShaderModel::SM5_0, HlslShaderModel::SM6_0, HlslShaderModel::SM6_2, HlslShaderModel::SM6_6}) {
        o = options(ShaderLanguage::Glsl, ShaderLanguage::Hlsl);
        o.hlslTarget = model;
        auto pbr = converter.Convert(corpus("pbr.frag"), o);
        success(pbr, "PBR with descriptor sets across HLSL profiles");
        if (model == HlslShaderModel::SM5_0)
            require(pbr.targetSource.find("space") == std::string::npos, "SM5.0 register spaces survived");
    }
}
void unsupportedProfiles() {
    ShaderConverter converter;
    for (auto file : {"rayquery.slang", "triangle.mesh.slang"})
        for (bool verify : {true, false}) {
            auto o = options(ShaderLanguage::Slang, ShaderLanguage::Hlsl);
            o.stage = ShaderStage::Auto;
            o.sourceName = file;
            o.hlslTarget = HlslShaderModel::SM5_0;
            o.verifyOutput = verify;
            auto unsupported = converter.Convert(corpus(file), o);
            require(!unsupported.success, "Requested SM5.0 silently upgraded for " + std::string(file));
        }
}
void coordinates() {
    ShaderConverter converter;
    auto o = options(ShaderLanguage::Hlsl, ShaderLanguage::Glsl);
    o.stage = ShaderStage::Vertex;
    o.entryPoint = "vertexEntry";
    o.invertY = true;
    o.halfZ = true;
    auto result =
        converter.Convert("float4 vertexEntry(float3 p:POSITION):SV_Position{return float4(p,1);}", o);
    success(result, "Named entry coordinate transform");
    require(result.reflection.entryPoints[0].name == o.entryPoint, "Coordinate transform lost entry point");
    o = options(ShaderLanguage::Spirv, ShaderLanguage::Glsl);
    o.stage = ShaderStage::Auto;
    o.entryPoint = "vertexEntry";
    o.invertY = true;
    auto binary =
        std::string_view(reinterpret_cast<const char*>(result.spirv.data()), result.spirv.size() * 4);
    success(converter.Convert(binary, o), "SPIR-V stage inference before transform");
}
void samplers() {
    ShaderConverter converter;
    const std::vector<std::pair<std::string, std::string>> forms = {
        {"sampler1D", "texture(tex,uv.x)"},
        {"sampler1DArray", "texture(tex,uv)"},
        {"sampler2DArray", "texture(tex,vec3(uv,0))"},
        {"samplerCubeArray", "texture(tex,vec4(uv,1,0))"},
        {"usampler2D", "texture(tex,uv)"},
        {"sampler2DShadow", "texture(tex,vec3(uv,0.5))"},
        {"sampler2DMS", "texelFetch(tex,ivec2(uv),0)"},
        {"sampler2DMSArray", "texelFetch(tex,ivec3(uv,0),0)"}};
    for (const auto& [type, sample] : forms) {
        auto o = options(ShaderLanguage::Glsl, ShaderLanguage::Slang);
        auto source = "#version 460\nlayout(location=0)in vec2 uv;layout(location=0)out vec4 "
                      "color;layout(set=1,binding=3)uniform " +
                      type + " tex;void main(){color=vec4(" + sample + ");}";
        auto r = converter.Convert(source, o);
        success(r, "Combined " + type);
        o.sourceLanguage = ShaderLanguage::Slang;
        o.targetLanguage = ShaderLanguage::Spirv;
        auto back = converter.Convert(r.targetSource, o);
        success(back, "Sampler recompile");
        std::string reason;
        auto equal = r.reflection.InterfaceEquivalent(back.reflection, &reason);
        require(equal, "Sampler " + type + " interface differs: " + reason + "\n" + r.reflection.ToJson() +
                           "\n" + back.reflection.ToJson() + "\n" + r.targetSource);
    }
    auto o = options(ShaderLanguage::Glsl, ShaderLanguage::Slang);
    auto array = converter.Convert(
        "#version 460\nlayout(location=0)in vec2 uv;layout(location=0)out vec4 c;layout(binding=1)uniform "
        "sampler2D images[2];void main(){c=texture(images[1],uv);}",
        o);
    success(array, "Combined descriptor arrays");
    o = options(ShaderLanguage::Hlsl, ShaderLanguage::Slang);
    o.samplerPolicy = SamplerPolicy::Combined;
    auto shared = converter.Convert(
        "[[vk::binding(1,0)]] Texture2D<float4> a;[[vk::binding(2,0)]] Texture2D<float4> "
        "b;[[vk::binding(3,0)]] SamplerState sharedSampler;float4 main(float2 "
        "uv:TEXCOORD0):SV_Target0{return a.Sample(sharedSampler,uv)+b.Sample(sharedSampler,uv);}",
        o);
    success(shared, "Shared sampler combined policy");
    require(shared.reflection.resources.size() == 2, "Shared sampler descriptor remap incorrect");
    auto reused =
        converter.Convert("[[vk::binding(1,0)]] Texture2D<float4> a;[[vk::binding(2,0)]] SamplerState "
                          "first;[[vk::binding(3,0)]] SamplerState second;float4 main(float2 "
                          "uv:TEXCOORD0):SV_Target0{return a.Sample(first,uv)+a.Sample(second,uv);}",
                          o);
    success(reused, "Image sampled through two samplers");
    require(reused.reflection.resources.size() == 2 &&
                reused.reflection.resources[0].binding != reused.reflection.resources[1].binding,
            "Combined image clones collided");
    o = options(ShaderLanguage::Glsl, ShaderLanguage::Slang);
    o.samplerPolicy = SamplerPolicy::Combined;
    auto parameter = converter.Convert(
        "#version 460\nlayout(location=0)in vec2 uv;layout(location=0)out vec4 c;layout(binding=1)uniform "
        "texture2D tex;layout(binding=2)uniform sampler smp;vec4 fetch(texture2D t,sampler s,vec2 p){return "
        "texture(sampler2D(t,s),p);}void main(){c=fetch(tex,smp,uv);}",
        o);
    success(parameter, "Sampler pairing across function parameters");
}
void reflection() {
    ShaderConverter converter;
    auto o = options(ShaderLanguage::Glsl);
    auto original = converter.Convert(corpus("pbr.frag"), o);
    success(original, "Reflect source");
    auto changed = original.reflection;
    for (auto& r : changed.resources)
        if (r.kind == ResourceKind::SampledImage)
            r.imageDimension = "Cube";
    require(!original.reflection.InterfaceEquivalent(changed), "Image dimension mismatch ignored");
    changed = original.reflection;
    changed.inputs[0].noPerspective = !changed.inputs[0].noPerspective;
    require(!original.reflection.InterfaceEquivalent(changed), "Interpolation mismatch ignored");
    o.stage = ShaderStage::Geometry;
    auto geometry = converter.Convert(corpus("passthrough.geom"), o);
    success(geometry, "Geometry execution modes");
    require(!geometry.reflection.entryPoints[0].executionModes.empty(), "Execution modes absent");
    changed = geometry.reflection;
    changed.entryPoints[0].executionModes[0].mode += 100;
    require(!geometry.reflection.InterfaceEquivalent(changed), "Execution modes ignored");
    o = options(ShaderLanguage::Glsl);
    o.stage = ShaderStage::Vertex;
    const std::string block = "#version 460\nlayout(location=0)in vec3 p;out Varyings{layout(location=0)vec2 "
                              "uv;layout(location=1)flat uint material;}v;void "
                              "main(){v.uv=p.xy;v.material=2;gl_Position=vec4(p,1);}";
    auto blockReflection = converter.Convert(block, o);
    success(blockReflection, "Stage interface block reflection");
    std::size_t userOutputs = 0;
    bool materialFlat = false;
    for (const auto& v : blockReflection.reflection.outputs)
        if (!v.builtIn) {
            ++userOutputs;
            materialFlat |= v.location == 1 && v.flat;
        }
    require(userOutputs == 2 && materialFlat, "Stage interface block members or interpolation lost");
    for (auto target : {ShaderLanguage::Slang, ShaderLanguage::Hlsl, ShaderLanguage::Glsl}) {
        o.targetLanguage = target;
        success(converter.Convert(block, o), "Stage interface block round-trip");
    }
    o = options(ShaderLanguage::Slang, ShaderLanguage::Glsl);
    o.stage = ShaderStage::Compute;
    o.hlslTarget = HlslShaderModel::SM6_6;
    auto glsl = converter.Convert(corpus("rayquery.slang"), o);
    success(glsl, "RayQuery GLSL emission");
    o.sourceLanguage = ShaderLanguage::Glsl;
    o.samplerPolicy = SamplerPolicy::Separate;
    for (auto target : {ShaderLanguage::Hlsl, ShaderLanguage::Slang}) {
        o.targetLanguage = target;
        success(converter.Convert(glsl.targetSource, o), "RayQuery SPIRV-Cross fallback");
    }
    o = options(ShaderLanguage::Glsl, ShaderLanguage::Slang);
    const std::string inactive =
        "#version 460\nlayout(location=0)out vec4 color;layout(binding=1)uniform sampler2D "
        "unusedTexture;layout(binding=2)uniform Unused{vec4 parameter;};void main(){color=vec4(1);}";
    for (auto target : {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang}) {
        o.targetLanguage = target;
        auto unused = converter.Convert(inactive, o);
        success(unused, "Inactive resources must not invalidate an active interface");
        require(unused.reflection.resources.empty(), "Inactive resources included in selected interface");
    }
    o = options(ShaderLanguage::Glsl);
    auto entry = converter.Convert("#version 460\nvoid main(){}", o);
    success(entry, "Multi-entry fixture");
    auto words = entry.spirv;
    const auto function = words[3]++, label = words[3]++;
    std::uint32_t voidType = 0, functionType = 0;
    for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16)
        if ((words[offset] & 0xffff) == 54) {
            voidType = words[offset + 1];
            functionType = words[offset + 4];
            break;
        }
    words.insert(words.end(), {(5u << 16) | 54u, voidType, function, 0, functionType, (2u << 16) | 248u,
                               label, (1u << 16) | 253u, (1u << 16) | 56u});
    for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16)
        if ((words[offset] & 0xffff) == 15) {
            auto count = words[offset] >> 16;
            std::vector<std::uint32_t> alias(words.begin() + static_cast<std::ptrdiff_t>(offset),
                                             words.begin() + static_cast<std::ptrdiff_t>(offset + count));
            alias[3] = 0x6568746fu;
            alias[4] = 0x72u;
            alias[2] = function;
            alias.insert(alias.end(), {(3u << 16) | 16u, function, 7u});
            words.insert(words.begin() + static_cast<std::ptrdiff_t>(offset + count), alias.begin(),
                         alias.end());
            break;
        }
    o = options(ShaderLanguage::Spirv, ShaderLanguage::Slang);
    o.entryPoint = "other";
    o.stage = ShaderStage::Auto;
    auto selected = converter.Convert({reinterpret_cast<const char*>(words.data()), words.size() * 4}, o);
    success(selected, "Named SPIR-V entry selection");
    require(selected.reflection.entryPoints.size() == 1 && selected.reflection.entryPoints[0].name == "other",
            "Reflection selected the wrong SPIR-V entry");
    o.entryPoint = "missing";
    require(!converter.Convert({reinterpret_cast<const char*>(words.data()), words.size() * 4}, o).success,
            "Ambiguous SPIR-V selection accepted");
}
void modes() {
    ShaderConverter converter;
    auto mixed = options(ShaderLanguage::Glsl, ShaderLanguage::Slang);
    mixed.stage = ShaderStage::Vertex;
    const std::string matrixArrays =
        "#version 460\nlayout(location=0)in vec3 p;layout(binding=0,std140)uniform "
        "Scene{layout(row_major)mat4 A[2];layout(column_major)mat4 B[2];};void "
        "main(){gl_Position=(A[1]+B[1])*vec4(p,1);}";
    for (auto target : {ShaderLanguage::Slang, ShaderLanguage::Hlsl}) {
        mixed.targetLanguage = target;
        success(converter.Convert(matrixArrays, mixed), "Mixed matrix-array layouts");
        const std::string rectangular =
            "#version 460\nlayout(location=0)in vec3 p;layout(binding=0,std140)uniform "
            "Scene{layout(row_major)mat3x4 A[2];layout(column_major)mat3x4 B[2];};void "
            "main(){gl_Position=(A[1]+B[1])*p;}";
        success(converter.Convert(rectangular, mixed), "Mixed rectangular matrix-array layouts");
    }
    const std::vector<std::string> sources = {
        "// source-preserving matrix contract\ncbuffer Scene:register(b2,space1){float4x4 M;};\nfloat4 "
        "main(float3 p:POSITION):SV_Position{return mul(M,float4(p,1));}",
        "// source-preserving matrix contract\n#pragma pack_matrix(column_major)\ncbuffer "
        "Scene:register(b2,space1){float4x4 M[2];};\nfloat4 main(float3 p:POSITION):SV_Position{return "
        "mul(M[1],float4(p,1));}",
        "// source-preserving matrix contract\n#pragma pack_matrix(row_major)\ncbuffer "
        "Scene:register(b2,space1){float3x4 M[2];};\nfloat4 main(float3 p:POSITION):SV_Position{return "
        "float4(mul(M[1],float4(p,1)),1);}",
        "// source-preserving matrix contract\nfloat4 main(float3 p:POSITION):SV_Position{float3 "
        "narrowed=float4(p,1);uint integral=2.5;return float4(narrowed,integral);}"};
    for (const auto& source : sources) {
        auto o = options(ShaderLanguage::Hlsl);
        o.stage = ShaderStage::Vertex;
        auto original = converter.Convert(source, o);
        success(original, "HLSL source matrix");
        auto normalize = o;
        normalize.targetLanguage = ShaderLanguage::Hlsl;
        success(converter.Convert(source, normalize), "HLSL matrix-array normalization");
        for (auto mode : {SlangEmissionMode::Idiomatic, SlangEmissionMode::PreserveSource,
                          SlangEmissionMode::CompatHlsl}) {
            o.targetLanguage = ShaderLanguage::Slang;
            o.slangMode = mode;
            auto result = converter.Convert(source, o);
            success(result, "Real HLSL emission mode");
            if (mode != SlangEmissionMode::Idiomatic)
                require(result.targetSource.find("source-preserving matrix contract") != std::string::npos,
                        "Comments lost");
            auto backOptions = o;
            backOptions.sourceLanguage = ShaderLanguage::Slang;
            backOptions.targetLanguage = ShaderLanguage::Spirv;
            auto back = converter.Convert(result.targetSource, backOptions);
            success(back, "Emitted matrix recompile");
            std::string reason;
            auto equal = original.reflection.InterfaceEquivalent(back.reflection, &reason);
            require(equal, "Source-preserving matrix layout changed: " + reason + " mode=" +
                               std::to_string(int(mode)) + "\n" + source + "\n" + result.targetSource + "\n" +
                               original.reflection.ToJson() + "\n" + back.reflection.ToJson());
        }
    }
}
} // namespace
int main(int argc, char** argv) {
    try {
        require(argc == 2, "Audit group required");
        std::string group = argv[1];
        if (group == "includes")
            includes();
        else if (group == "routing")
            routing();
        else if (group == "profiles") {
            profiles();
            unsupportedProfiles();
        } else if (group == "coordinates")
            coordinates();
        else if (group == "samplers")
            samplers();
        else if (group == "reflection")
            reflection();
        else if (group == "modes")
            modes();
        else
            throw std::runtime_error("Unknown audit group");
        std::cout << group << " audit PASS\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
