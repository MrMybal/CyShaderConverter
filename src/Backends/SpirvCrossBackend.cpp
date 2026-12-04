#include "../Internal.h"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>
#if CYSC_HAS_CROSS
#include <spirv_cross/spirv_glsl.hpp>
#include <spirv_cross/spirv_hlsl.hpp>
namespace CyShaderConverter::detail {
namespace {
void nameEntry(spirv_cross::Compiler& c, const ConvertOptions& o) {
    auto entries = c.get_entry_points_and_stages();
    if (!entries.empty()) {
        auto selected = std::find_if(entries.begin(), entries.end(),
                                     [&](const auto& entry) { return entry.name == o.entryPoint; });
        if (selected == entries.end()) {
            if (entries.size() != 1)
                throw std::runtime_error("Ambiguous SPIR-V entry point; specify entryPoint");
            selected = entries.begin();
        }
        c.rename_entry_point(selected->name, o.entryPoint, selected->execution_model);
        c.set_entry_point(o.entryPoint, selected->execution_model);
    }
}
} // namespace
bool CrossCompile(const Words& words, const ConvertOptions& o, ShaderLanguage target, std::string& out,
                  std::vector<Diagnostic>& d) {
    try {
        if (target == ShaderLanguage::Hlsl || target == ShaderLanguage::Slang) {
            spirv_cross::CompilerHLSL c(words);
            nameEntry(c, o);
            auto opts = c.get_hlsl_options();
            c.set_enabled_interface_variables(c.get_active_interface_variables());
            opts.shader_model = o.hlslTarget == HlslShaderModel::SM5_0   ? 50
                                : o.hlslTarget == HlslShaderModel::SM6_6 ? 66
                                : o.hlslTarget == HlslShaderModel::SM6_2 ? 62
                                                                         : 60;
            // Slang needs Vulkan descriptor spaces even for an SM5 HLSL request.
            // Retain spaces until Vulkan annotations have captured their metadata.
            opts.shader_model = std::max(opts.shader_model, 51u);
            if (target == ShaderLanguage::Slang)
                opts.shader_model = std::max(opts.shader_model, 67u);
            opts.point_size_compat = false;
            opts.point_coord_compat = false;
            opts.use_entry_point_name = true;
            opts.preserve_structured_buffers = true;
            c.set_hlsl_options(opts);
            auto resources = c.get_shader_resources();
            for (const auto& r : resources.storage_buffers) {
                const auto& t = c.get_type(r.base_type_id);
                if (t.member_types.size() == 1 && !c.get_type(t.member_types[0]).array.empty() &&
                    c.type_struct_member_offset(t, 0) == 0)
                    c.set_decoration_string(r.id, spv::DecorationUserTypeGOOGLE,
                                            c.has_decoration(r.id, spv::DecorationNonWritable)
                                                ? "structuredbuffer"
                                                : "rwstructuredbuffer");
            }
            auto map = [&](const auto& list) {
                for (const auto& r : list) {
                    spirv_cross::HLSLResourceBinding b{};
                    b.stage = c.get_execution_model();
                    b.desc_set = c.get_decoration(r.id, spv::DecorationDescriptorSet);
                    b.binding = c.get_decoration(r.id, spv::DecorationBinding);
                    b.cbv = b.srv = b.sampler = b.uav = {b.desc_set, b.binding};
                    c.add_hlsl_resource_binding(b);
                }
            };
            map(resources.uniform_buffers);
            map(resources.storage_buffers);
            map(resources.sampled_images);
            map(resources.separate_images);
            map(resources.separate_samplers);
            map(resources.storage_images);
            out = c.compile();
            if (target == ShaderLanguage::Hlsl) {
                ShaderReflection reflection;
                if (!BuildReflection(words, reflection, d, o))
                    return false;
                auto annotate = o;
                annotate.targetLanguage = ShaderLanguage::Hlsl;
                annotate.slangMode = SlangEmissionMode::CompatHlsl;
                out = "#pragma pack_matrix(row_major)\n" + SynthesizeSlang(out, annotate, reflection);
            }
        } else {
            spirv_cross::CompilerGLSL c(words);
            nameEntry(c, o);
            auto opts = c.get_common_options();
            opts.version = o.glslTarget == GlslFlavor::OpenGL330 ? 330
                           : o.glslTarget == GlslFlavor::Vulkan450 || o.glslTarget == GlslFlavor::OpenGL450
                               ? 450
                               : 460;
            opts.vulkan_semantics =
                o.glslTarget == GlslFlavor::Vulkan460 || o.glslTarget == GlslFlavor::Vulkan450;
            opts.es = false;
            opts.separate_shader_objects = true;
            opts.enable_420pack_extension = true;
            c.set_common_options(opts);
            std::set<std::uint32_t> flatBindings;
            if (!opts.vulkan_semantics) {
                auto resources = c.get_shader_resources();
                std::vector<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>> ids;
                auto collect = [&](const auto& list) {
                    for (const auto& r : list)
                        ids.emplace_back(c.get_decoration(r.id, spv::DecorationDescriptorSet),
                                         c.get_decoration(r.id, spv::DecorationBinding), r.id);
                };
                collect(resources.uniform_buffers);
                collect(resources.storage_buffers);
                collect(resources.sampled_images);
                collect(resources.separate_images);
                collect(resources.separate_samplers);
                collect(resources.storage_images);
                collect(resources.subpass_inputs);
                collect(resources.acceleration_structures);
                std::sort(ids.begin(), ids.end());
                for (const auto& [set, binding, id] : ids) {
                    (void)id;
                    if (set == 0)
                        flatBindings.insert(binding);
                }
                std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> remap;
                for (const auto& [set, binding, id] : ids) {
                    auto key = std::pair{set, binding};
                    if (!remap.contains(key)) {
                        auto chosen = binding;
                        if (set && flatBindings.contains(chosen)) {
                            chosen = 0;
                            while (flatBindings.contains(chosen))
                                ++chosen;
                        }
                        flatBindings.insert(chosen);
                        remap[key] = chosen;
                    }
                    c.set_decoration(id, spv::DecorationBinding, remap[key]);
                }
            }
            if (!opts.vulkan_semantics || o.samplerPolicy == SamplerPolicy::Combined) {
                c.build_dummy_sampler_for_combined_images();
                c.build_combined_image_samplers();
                std::set<std::uint32_t> combinedBindings;
                for (const auto& r : c.get_combined_image_samplers()) {
                    c.set_name(r.combined_id, c.get_name(r.image_id) + "_" + c.get_name(r.sampler_id));
                    c.set_decoration(r.combined_id, spv::DecorationDescriptorSet,
                                     c.get_decoration(r.image_id, spv::DecorationDescriptorSet));
                    auto binding = c.get_decoration(r.image_id, spv::DecorationBinding);
                    if (!opts.vulkan_semantics && combinedBindings.contains(binding)) {
                        binding = 0;
                        while (flatBindings.contains(binding))
                            ++binding;
                    }
                    flatBindings.insert(binding);
                    combinedBindings.insert(binding);
                    c.set_decoration(r.combined_id, spv::DecorationBinding, binding);
                }
            }
            out = c.compile();
        }
        return true;
    } catch (const std::exception& e) {
        Error(d, e.what(), "spirv-cross", o);
        return false;
    }
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool CrossCompile(const Words&, const ConvertOptions& o, ShaderLanguage, std::string&,
                  std::vector<Diagnostic>& d) {
    Error(d, "SPIRV-Cross backend unavailable", "spirv-cross", o);
    return false;
}
} // namespace CyShaderConverter::detail
#endif
