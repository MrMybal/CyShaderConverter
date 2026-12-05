#include "../Internal.h"
#if CYSC_HAS_GLSLANG
#include "../SlangSynthesizer/Lexer.h"
#include <filesystem>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#if CYSC_HAS_CROSS
#include <spirv_cross/spirv_cross.hpp>
#endif
#include <limits>
#include <unordered_set>

namespace CyShaderConverter::detail {
namespace {
struct Process {
    Process() {
        if (!glslang::InitializeProcess())
            throw std::runtime_error("glslang InitializeProcess failed");
    }
    ~Process() {
        glslang::FinalizeProcess();
    }
};
EShLanguage stage(ShaderStage s) {
    switch (s) {
    case ShaderStage::Vertex:
        return EShLangVertex;
    case ShaderStage::Fragment:
        return EShLangFragment;
    case ShaderStage::Compute:
        return EShLangCompute;
    case ShaderStage::Geometry:
        return EShLangGeometry;
    case ShaderStage::TessControl:
        return EShLangTessControl;
    case ShaderStage::TessEvaluation:
        return EShLangTessEvaluation;
    case ShaderStage::Mesh:
        return EShLangMesh;
    case ShaderStage::Task:
        return EShLangTask;
    case ShaderStage::RayGen:
        return EShLangRayGen;
    case ShaderStage::Intersection:
        return EShLangIntersect;
    case ShaderStage::AnyHit:
        return EShLangAnyHit;
    case ShaderStage::ClosestHit:
        return EShLangClosestHit;
    case ShaderStage::Miss:
        return EShLangMiss;
    case ShaderStage::Callable:
        return EShLangCallable;
    default:
        throw std::runtime_error("Explicit shader stage required");
    }
}
class Includer final : public glslang::TShader::Includer {
    const SourceBundle& bundle_;
    std::unordered_set<std::string> active_;
    struct Data {
        std::string text;
        std::string canonical;
        bool ownsActive;
    };
    IncludeResult* resolve(const char* n, const char* parent, std::size_t depth, bool local) {
        // Exceptions must never unwind through glslang's preprocessor: record the failure and
        // report it as an include error; CompileGlslang turns it into a diagnostic.
        std::optional<CyShaderConverter::IncludeResult> file;
        try {
            if (bundle_.includes)
                file = bundle_.includes->Resolve(n, parent, !local, static_cast<std::uint32_t>(depth));
        } catch (const std::exception& e) {
            if (bundle_.includes && bundle_.includes->Failure().empty())
                bundle_.includes->Failure(e.what());
            return nullptr;
        } catch (...) {
            if (bundle_.includes && bundle_.includes->Failure().empty())
                bundle_.includes->Failure("Include resolver failed");
            return nullptr;
        }
        if (!file)
            return nullptr;
        const bool inserted = active_.insert(file->canonicalName).second;
        if (!inserted) {
            auto tokens = Tokens(file->contents);
            const bool guarded =
                tokens.size() > 1 && tokens[0].Text(file->contents) == "#" &&
                (tokens[1].Text(file->contents) == "ifndef" || tokens[1].Text(file->contents) == "if");
            if (!guarded)
                return new IncludeResult("", "Include cycle detected", 22, nullptr);
        }
        auto* data = new Data{std::move(file->contents), std::move(file->canonicalName), inserted};
        return new IncludeResult(data->canonical, data->text.data(), data->text.size(), data);
    }

  public:
    explicit Includer(const SourceBundle& b) : bundle_(b) {}
    IncludeResult* includeLocal(const char* n, const char* p, std::size_t d) override {
        return resolve(n, p, d, true);
    }
    IncludeResult* includeSystem(const char* n, const char* p, std::size_t d) override {
        return resolve(n, p, d, false);
    }
    void releaseInclude(IncludeResult* r) override {
        // glslang also releases the null result of a failed lookup.
        if (!r)
            return;
        if (r->userData) {
            auto* d = static_cast<Data*>(r->userData);
            if (d->ownsActive)
                active_.erase(d->canonical);
            delete d;
        }
        delete r;
    }
};
} // namespace
bool CompileGlslang(std::string_view src, const ConvertOptions& o, const SourceBundle& bundle, Words& words,
                    std::vector<Diagnostic>& d, bool validateOpenGl, bool relaxedVulkan) {
    static Process process;
    (void)process;
    const auto lang = stage(o.stage);
    glslang::TShader shader(lang);
    const std::string lifted = validateOpenGl ? std::string(src)
                               : o.sourceLanguage == ShaderLanguage::Glsl
                                   ? LiftGlsl(src, o)
                                   : StripCombinedSamplerAttributes(src);
    const char* text = lifted.data();
    const char* name = o.sourceName.c_str();
    if (lifted.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::runtime_error("Shader too large");
    const auto length = static_cast<int>(lifted.size());
    shader.setStringsWithLengthsAndNames(&text, &length, &name, 1);
    shader.setEntryPoint(o.entryPoint.c_str());
    shader.setSourceEntryPoint(o.sourceLanguage == ShaderLanguage::Glsl ? "main" : o.entryPoint.c_str());
    const bool hlsl = o.sourceLanguage == ShaderLanguage::Hlsl;
    shader.setEnvInput(hlsl ? glslang::EShSourceHlsl : glslang::EShSourceGlsl, lang, glslang::EShClientVulkan,
                       100);
    if (validateOpenGl)
        shader.setEnvInput(glslang::EShSourceGlsl, lang, glslang::EShClientOpenGL, 100);
    if (relaxedVulkan)
        shader.setEnvInputVulkanRulesRelaxed();
    auto client = o.vulkanVersion == VulkanVersion::V1_2   ? glslang::EShTargetVulkan_1_2
                  : o.vulkanVersion == VulkanVersion::V1_3 ? glslang::EShTargetVulkan_1_3
                                                           : glslang::EShTargetVulkan_1_4;
    shader.setEnvClient(glslang::EShClientVulkan, client);
    if (validateOpenGl)
        shader.setEnvClient(glslang::EShClientOpenGL, glslang::EShTargetOpenGL_450);
    if (!validateOpenGl)
        shader.setEnvTarget(glslang::EShTargetSpv, o.vulkanVersion == VulkanVersion::V1_2
                                                       ? glslang::EShTargetSpv_1_5
                                                       : glslang::EShTargetSpv_1_6);
    shader.setAutoMapBindings(true);
    shader.setAutoMapLocations(true);
    shader.setGlobalUniformBlockName("CyOpenGLUniforms");
    shader.setGlobalUniformSet(0);
    shader.setGlobalUniformBinding(15);
    std::string preamble = hlsl ? "" : "#extension GL_GOOGLE_include_directive : enable\n";
    if (!hlsl && o.matrixLayout == MatrixLayout::RowMajor)
        preamble += "layout(row_major) uniform; layout(row_major) buffer;\n";
    else if (!hlsl && o.matrixLayout == MatrixLayout::ColumnMajor)
        preamble += "layout(column_major) uniform; layout(column_major) buffer;\n";
    for (const auto& define : o.defines)
        preamble += "#define " + define.name + " " + define.value + '\n';
    if (hlsl && o.matrixLayout == MatrixLayout::RowMajor)
        preamble += "#pragma pack_matrix(row_major)\n";
    else if (hlsl && o.matrixLayout == MatrixLayout::ColumnMajor)
        preamble += "#pragma pack_matrix(column_major)\n";
    shader.setPreamble(preamble.c_str());
    Includer includer(bundle);
    auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules | EShMsgDisplayErrorColumn |
                                             (hlsl ? (EShMsgReadHlsl | EShMsgHlslOffsets) : 0));
    if (validateOpenGl)
        messages = EShMsgDisplayErrorColumn;
    bool ok = shader.parse(GetDefaultResources(), 450, false, messages, includer);
    auto first = d.size();
    ParseDiagnostics(shader.getInfoLog(), "glslang", o, d);
    if (bundle.includes && !bundle.includes->Failure().empty()) {
        Error(d, bundle.includes->Failure(), "includes", o);
        return false;
    }
    if (!ok) {
        if (!hlsl && !validateOpenGl && !relaxedVulkan && o.autoMapOpenGLUniforms &&
            (!bundle.includes || bundle.includes->Failure().empty())) {
            std::vector<Diagnostic> retry;
            if (CompileGlslang(src, o, bundle, words, retry, false, true)) {
                d.resize(first);
                d.insert(d.end(), retry.begin(), retry.end());
                return true;
            }
        }
        if (!HasErrors(d))
            Error(d, "Shader parsing failed", "glslang", o);
        return false;
    }
    glslang::TProgram program;
    program.addShader(&shader);
    ok = program.link(messages);
    ParseDiagnostics(program.getInfoLog(), "glslang-link", o, d);
    if (!ok)
        return false;
    if (validateOpenGl)
        return true;
    if (!program.mapIO()) {
        Error(d, "Resource/IO mapping failed", "glslang", o);
        return false;
    }
    glslang::SpvOptions opts;
    opts.disableOptimizer = true;
    opts.generateDebugInfo = false;
    opts.stripDebugInfo = false; // Names remain available until synthesis/reflection has completed.
    spv::SpvBuildLogger logger;
    glslang::GlslangToSpv(*program.getIntermediate(lang), words, &logger, &opts);
    ParseDiagnostics(logger.getAllMessages(), "glslang-spirv", o, d);
#if CYSC_HAS_CROSS
    if (!hlsl) {
        // mapIO may attach a block location even when all locations already live
        // on its members. Vulkan forbids those two representations together.
        spirv_cross::Compiler reflected(words);
        auto resources = reflected.get_shader_resources();
        std::unordered_set<std::uint32_t> memberLocations;
        auto inspect = [&](const auto& list) {
            for (const auto& r : list) {
                const auto& base = reflected.get_type(r.base_type_id);
                for (std::uint32_t i = 0; i < base.member_types.size(); ++i)
                    if (reflected.has_member_decoration(base.self, i, spv::DecorationLocation))
                        memberLocations.insert(r.id);
            }
        };
        inspect(resources.stage_inputs);
        inspect(resources.stage_outputs);
        if (!memberLocations.empty()) {
            Words corrected(words.begin(), words.begin() + 5);
            for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16) {
                auto count = words[offset] >> 16;
                if ((words[offset] & 0xffff) == spv::OpDecorate && count >= 4 &&
                    memberLocations.contains(words[offset + 1]) &&
                    words[offset + 2] == spv::DecorationLocation)
                    continue;
                corrected.insert(corrected.end(), words.begin() + static_cast<std::ptrdiff_t>(offset),
                                 words.begin() + static_cast<std::ptrdiff_t>(offset + count));
            }
            words = std::move(corrected);
        }
    }
    if (!hlsl && o.autoMapOpenGLUniforms) {
        spirv_cross::Compiler reflection(words);
        auto resources = reflection.get_shader_resources();
        std::unordered_set<std::uint32_t> used;
        std::uint32_t liftedId = 0;
        auto inspect = [&](const auto& list) {
            for (const auto& r : list) {
                if (r.name == "CyOpenGLUniforms") {
                    liftedId = r.id;
                    continue;
                }
                if (reflection.get_decoration(r.id, spv::DecorationDescriptorSet) == 0)
                    used.insert(reflection.get_decoration(r.id, spv::DecorationBinding));
            }
        };
        inspect(resources.uniform_buffers);
        inspect(resources.storage_buffers);
        inspect(resources.sampled_images);
        inspect(resources.separate_images);
        inspect(resources.separate_samplers);
        inspect(resources.storage_images);
        if (liftedId && used.contains(15)) {
            std::uint32_t binding = 0;
            while (used.contains(binding))
                ++binding;
            for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16)
                if ((words[offset] & 0xffff) == spv::OpDecorate && (words[offset] >> 16) >= 4 &&
                    words[offset + 1] == liftedId && words[offset + 2] == spv::DecorationBinding)
                    words[offset + 3] = binding;
        }
    }
#endif
    return !words.empty() && RestoreCombinedSamplers(words, src, o, d);
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool CompileGlslang(std::string_view, const ConvertOptions& o, const SourceBundle&, Words&,
                    std::vector<Diagnostic>& d, bool, bool) {
    Error(d, "glslang backend unavailable", "glslang", o);
    return false;
}
} // namespace CyShaderConverter::detail
#endif
