#include "../Internal.h"
#include "../SlangSynthesizer/Edits.h"
#include <charconv>
#include <set>
namespace CyShaderConverter::detail {
std::string StripCombinedSamplerAttributes(std::string_view source) {
    auto ts = Tokens(source);
    std::vector<Edit> edits;
    for (std::size_t i = 0; i + 7 < ts.size(); ++i)
        if (ts[i].Text(source) == "[" && ts[i + 1].Text(source) == "[" &&
            ts[i + 5].Text(source) == "combinedImageSampler" && ts[i + 6].Text(source) == "]" &&
            ts[i + 7].Text(source) == "]")
            edits.push_back({ts[i].offset, End(ts[i + 7]), ""});
    return ApplyEdits(source, std::move(edits));
}
} // namespace CyShaderConverter::detail
#if CYSC_HAS_TOOLS
#include <spirv-tools/libspirv.hpp>
#include <spirv-tools/optimizer.hpp>
#if CYSC_HAS_CROSS
#include <spirv_cross/spirv_glsl.hpp>
#endif
namespace CyShaderConverter::detail {
namespace {
// SPIRV-Tools may reject a pass or a module without emitting a message: never fail silently.
bool failWith(std::vector<Diagnostic>& d, std::size_t before, const char* message, std::string_view tag,
              const ConvertOptions& o) {
    bool reported = false;
    for (auto i = before; i < d.size(); ++i)
        reported |= d[i].severity == DiagnosticSeverity::Error;
    if (!reported)
        Error(d, message, tag, o);
    return false;
}
} // namespace
bool ApplySamplerPolicy(Words& words, const ConvertOptions& o, std::vector<Diagnostic>& d) {
    if (o.samplerPolicy == SamplerPolicy::Auto)
        return true;
    const auto before = d.size();
    auto env = o.vulkanVersion == VulkanVersion::V1_2   ? SPV_ENV_VULKAN_1_2
               : o.vulkanVersion == VulkanVersion::V1_3 ? SPV_ENV_VULKAN_1_3
                                                        : SPV_ENV_VULKAN_1_4;
    spvtools::Optimizer optimizer(env);
    optimizer.SetMessageConsumer([&](spv_message_level_t, const char*, const spv_position_t&, const char* m) {
        Error(d, m, "sampler-policy", o);
    });
    if (o.samplerPolicy == SamplerPolicy::Separate) {
        optimizer.RegisterPass(spvtools::CreateSplitCombinedImageSamplerPass());
        optimizer.RegisterPass(spvtools::CreateResolveBindingConflictsPass());
    } else {
#if CYSC_HAS_CROSS
        // Resolve image/sampler operands passed through helper parameters with
        // the official inliner before pairing their global descriptor origins.
        spvtools::Optimizer inliner(env);
        inliner.SetMessageConsumer([&](spv_message_level_t, const char*, const spv_position_t&,
                                       const char* m) { Error(d, m, "sampler-inline", o); });
        inliner.RegisterPass(spvtools::CreateInlineExhaustivePass());
        inliner.RegisterPass(spvtools::CreateEliminateDeadFunctionsPass());
        inliner.RegisterPass(spvtools::CreateSSARewritePass());
        inliner.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
        Words flattened;
        if (!inliner.Run(words.data(), words.size(), &flattened))
            return failWith(d, before, "Inlining before combined-sampler pairing failed", "sampler-inline",
                            o);
        words = std::move(flattened);
        std::vector<std::pair<std::uint32_t, std::uint32_t>> expanded;
        std::string reason;
        if (!ExpandCombinedPairs(words, expanded, reason)) {
            Error(d, reason, "sampler-policy", o);
            return false;
        }
        if (expanded.empty())
            return true;
        std::string pairs;
        for (const auto& [set, binding] : expanded)
            pairs += std::to_string(set) + ":" + std::to_string(binding) + " ";
        pairs.pop_back();
        optimizer.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
        optimizer.RegisterPass(spvtools::CreateRemoveUnusedInterfaceVariablesPass());
        optimizer.RegisterPass(spvtools::CreateDeadVariableEliminationPass());
        if (!optimizer.RegisterPassFromFlag(("--convert-to-sampled-image=" + pairs).c_str()))
            return failWith(d, before, "SPIRV-Tools rejected the combined-sampler conversion pass",
                            "sampler-policy", o);
        optimizer.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
        optimizer.RegisterPass(spvtools::CreateRemoveUnusedInterfaceVariablesPass());
        optimizer.RegisterPass(spvtools::CreateDeadVariableEliminationPass());
#else
        Error(d, "Combined policy requires SPIRV-Cross", "sampler-policy", o);
        return false;
#endif
    }
    Words result;
    if (!optimizer.Run(words.data(), words.size(), &result))
        return failWith(d, before, "Sampler policy transformation failed", "sampler-policy", o);
    words = std::move(result);
    return true;
}
bool RestoreCombinedSamplers(Words& words, std::string_view source, const ConvertOptions& o,
                             std::vector<Diagnostic>& d) {
    if (source.find("combinedImageSampler") == source.npos)
        return true;
    auto ts = Tokens(source);
    std::set<std::pair<std::uint32_t, std::uint32_t>> bindings;
    for (std::size_t i = 0; i < ts.size(); ++i)
        if (ts[i].Text(source) == "combinedImageSampler") {
            std::uint32_t binding = 0, set = 0;
            bool annotated = false;
            for (std::size_t j = i + 1; j + 2 < ts.size() && ts[j].Text(source) != ";"; ++j)
                if (ts[j].Text(source) == "binding" && j + 5 < ts.size() && ts[j + 1].Text(source) == "(") {
                    auto b = ts[j + 2].Text(source), s = ts[j + 4].Text(source);
                    std::from_chars(b.data(), b.data() + b.size(), binding);
                    std::from_chars(s.data(), s.data() + s.size(), set);
                    annotated = true;
                } else if (ts[j].Text(source) == "register") {
                    auto r = ts[j + 2].Text(source);
                    std::uint32_t b = 0, s = 0;
                    if (r.size() > 1)
                        std::from_chars(r.data() + 1, r.data() + r.size(), b);
                    auto end = Match(ts, source, j + 1, "(", ")");
                    for (auto k = j + 3; k < end; ++k) {
                        auto t = ts[k].Text(source);
                        if (t.starts_with("space"))
                            std::from_chars(t.data() + 5, t.data() + t.size(), s);
                    }
                    bindings.emplace(annotated ? set : s, annotated ? binding : b);
                    break;
                }
        }
    if (bindings.empty())
        return true;
    std::string flag = "--convert-to-sampled-image=";
    for (const auto& [s, b] : bindings)
        flag += std::to_string(s) + ":" + std::to_string(b) + " ";
    flag.pop_back();
    const auto before = d.size();
    auto env = o.vulkanVersion == VulkanVersion::V1_2   ? SPV_ENV_VULKAN_1_2
               : o.vulkanVersion == VulkanVersion::V1_3 ? SPV_ENV_VULKAN_1_3
                                                        : SPV_ENV_VULKAN_1_4;
    spvtools::Optimizer optimizer(env);
    optimizer.SetMessageConsumer([&](spv_message_level_t, const char*, const spv_position_t&, const char* m) {
        Error(d, m, "spirv-combine", o);
    });
    if (!optimizer.RegisterPassFromFlag(flag.c_str()))
        return failWith(d, before, "SPIRV-Tools rejected the combined-sampler restoration pass",
                        "spirv-combine", o);
    optimizer.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
    optimizer.RegisterPass(spvtools::CreateRemoveUnusedInterfaceVariablesPass());
    optimizer.RegisterPass(spvtools::CreateDeadVariableEliminationPass());
    Words result;
    if (!optimizer.Run(words.data(), words.size(), &result))
        return failWith(d, before, "Combined-sampler restoration failed", "spirv-combine", o);
    words = std::move(result);
    return true;
}
bool ProcessSpirv(Words& words, const ConvertOptions& o, std::string* dis, std::vector<Diagnostic>& d) {
    auto env = o.vulkanVersion == VulkanVersion::V1_2   ? SPV_ENV_VULKAN_1_2
               : o.vulkanVersion == VulkanVersion::V1_3 ? SPV_ENV_VULKAN_1_3
                                                        : SPV_ENV_VULKAN_1_4;
    auto consumer = [&](spv_message_level_t level, const char* file, const spv_position_t& pos,
                        const char* msg) {
        d.push_back({level <= SPV_MSG_ERROR     ? DiagnosticSeverity::Error
                     : level == SPV_MSG_WARNING ? DiagnosticSeverity::Warning
                                                : DiagnosticSeverity::Note,
                     msg, file && *file ? file : o.sourceName, static_cast<std::uint32_t>(pos.line),
                     static_cast<std::uint32_t>(pos.column), "spirv-tools"});
    };
    const auto before = d.size();
    spvtools::SpirvTools tools(env);
    tools.SetMessageConsumer(consumer);
    if (!tools.Validate(words))
        return failWith(d, before, "SPIR-V validation failed", "spirv-tools", o);
    if (o.optimization != OptLevel::None || !o.preserveDebugNames) {
        spvtools::Optimizer opt(env);
        opt.SetMessageConsumer(consumer);
        if (o.optimization == OptLevel::Size)
            opt.RegisterSizePasses();
        else if (o.optimization == OptLevel::Performance)
            opt.RegisterPerformancePasses();
        if (!o.preserveDebugNames)
            opt.RegisterPass(spvtools::CreateStripDebugInfoPass());
        Words optimized;
        if (!opt.Run(words.data(), words.size(), &optimized))
            return failWith(d, before, "SPIR-V optimization failed", "spirv-tools", o);
        words = std::move(optimized);
        if (!tools.Validate(words))
            return failWith(d, before, "Optimized SPIR-V failed validation", "spirv-tools", o);
    }
    if (dis && !tools.Disassemble(
                   words, dis, SPV_BINARY_TO_TEXT_OPTION_FRIENDLY_NAMES | SPV_BINARY_TO_TEXT_OPTION_INDENT))
        return failWith(d, before, "SPIR-V disassembly failed", "spirv-tools", o);
    return true;
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool ApplySamplerPolicy(Words&, const ConvertOptions&, std::vector<Diagnostic>&) {
    return true;
}
bool RestoreCombinedSamplers(Words&, std::string_view, const ConvertOptions&, std::vector<Diagnostic>&) {
    return true;
}
bool ProcessSpirv(Words&, const ConvertOptions& o, std::string*, std::vector<Diagnostic>& d) {
    Error(d, "SPIRV-Tools is required for validated conversion", "spirv-tools", o);
    return false;
}
} // namespace CyShaderConverter::detail
#endif
