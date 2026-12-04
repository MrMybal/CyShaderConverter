#include "../Internal.h"
#if CYSC_HAS_CROSS
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <spirv_cross/spirv_glsl.hpp>

namespace CyShaderConverter::detail {
bool ExpandCombinedPairs(Words& words, std::vector<std::pair<std::uint32_t, std::uint32_t>>& bindings,
                         std::string& error) {
    spirv_cross::CompilerGLSL cross(words);
    cross.build_combined_image_samplers();
    struct Pair {
        std::uint32_t image, sampler, imageVariable, samplerVariable, set, binding;
    };
    std::map<std::pair<std::uint32_t, std::uint32_t>, Pair> pairs;
    std::map<std::uint32_t, std::set<std::uint32_t>> used;
    const auto resources = cross.get_shader_resources();
    auto reserve = [&](const auto& list) {
        for (const auto& r : list)
            used[cross.get_decoration(r.id, spv::DecorationDescriptorSet)].insert(
                cross.get_decoration(r.id, spv::DecorationBinding));
    };
    reserve(resources.uniform_buffers);
    reserve(resources.storage_buffers);
    reserve(resources.separate_images);
    reserve(resources.separate_samplers);
    reserve(resources.storage_images);
    reserve(resources.sampled_images);
    std::map<std::uint32_t, Words> definitions;
    std::vector<Words> instructions;
    for (std::size_t offset = 5; offset < words.size(); offset += words[offset] >> 16) {
        Words instruction(words.begin() + static_cast<std::ptrdiff_t>(offset),
                          words.begin() + static_cast<std::ptrdiff_t>(offset + (words[offset] >> 16)));
        auto op = instruction[0] & 0xffff;
        if (op == spv::OpVariable || op == spv::OpLoad || op == spv::OpAccessChain ||
            op == spv::OpInBoundsAccessChain || op == spv::OpPtrAccessChain || op == spv::OpCopyObject)
            definitions[instruction[2]] = instruction;
        instructions.push_back(std::move(instruction));
    }
    std::uint32_t next = words[3];
    std::set<std::uint32_t> images;
    std::vector<Words> globals, decorations, names;
    std::vector<std::uint32_t> interfaceIds;
    auto cloneVariable = [&](std::uint32_t original, std::uint32_t set, std::uint32_t binding) {
        auto variable = definitions.at(original);
        auto id = next++;
        variable[2] = id;
        globals.push_back(std::move(variable));
        interfaceIds.push_back(id);
        for (const auto& instruction : instructions)
            if ((instruction[0] & 0xffff) == spv::OpDecorate && instruction[1] == original &&
                instruction[2] != spv::DecorationBinding && instruction[2] != spv::DecorationDescriptorSet) {
                auto copy = instruction;
                copy[1] = id;
                decorations.push_back(std::move(copy));
            }
        decorations.push_back({(4u << 16) | spv::OpDecorate, id, spv::DecorationDescriptorSet, set});
        decorations.push_back({(4u << 16) | spv::OpDecorate, id, spv::DecorationBinding, binding});
        auto name = cross.get_name(original) + "_combined_" + std::to_string(id);
        Words named(2 + (name.size() + 1 + 3) / 4, 0);
        named[0] = (static_cast<std::uint32_t>(named.size()) << 16) | spv::OpName;
        named[1] = id;
        std::memcpy(named.data() + 2, name.c_str(), name.size());
        names.push_back(std::move(named));
        return id;
    };
    for (const auto& combined : cross.get_combined_image_samplers()) {
        if (pairs.contains({combined.image_id, combined.sampler_id}))
            continue;
        const auto set = cross.get_decoration(combined.image_id, spv::DecorationDescriptorSet);
        auto binding = cross.get_decoration(combined.image_id, spv::DecorationBinding);
        auto image = combined.image_id;
        if (!images.insert(image).second) {
            binding = 0;
            while (used[set].contains(binding))
                ++binding;
            used[set].insert(binding);
            image = cloneVariable(image, set, binding);
        }
        auto sampler = cloneVariable(combined.sampler_id, set, binding);
        pairs.emplace(std::pair{combined.image_id, combined.sampler_id},
                      Pair{combined.image_id, combined.sampler_id, image, sampler, set, binding});
        bindings.emplace_back(set, binding);
    }
    if (pairs.empty())
        return true;
    std::function<std::uint32_t(std::uint32_t, unsigned)> base = [&](std::uint32_t id,
                                                                     unsigned depth) -> std::uint32_t {
        if (depth > 64)
            return 0;
        auto found = definitions.find(id);
        if (found == definitions.end())
            return 0;
        const auto& instruction = found->second;
        if ((instruction[0] & 0xffff) == spv::OpVariable)
            return id;
        return base(instruction[3], depth + 1);
    };
    auto append = [](Words& out, const Words& instruction) {
        out.insert(out.end(), instruction.begin(), instruction.end());
    };
    Words output(words.begin(), words.begin() + 5);
    bool named = false, decorated = false, global = false;
    for (auto instruction : instructions) {
        const auto opcode = instruction[0] & 0xffff;
        const bool type = opcode >= spv::OpTypeVoid && opcode <= spv::OpTypeForwardPointer;
        if (!named && (opcode == spv::OpDecorate || opcode == spv::OpMemberDecorate || type)) {
            for (const auto& n : names)
                append(output, n);
            named = true;
        }
        if (!decorated && type) {
            for (const auto& d : decorations)
                append(output, d);
            decorated = true;
        }
        if (!global && opcode == spv::OpFunction) {
            for (const auto& g : globals)
                append(output, g);
            global = true;
        }
        if (opcode == spv::OpEntryPoint && words[1] >= 0x10400) {
            instruction.insert(instruction.end(), interfaceIds.begin(), interfaceIds.end());
            instruction[0] = (static_cast<std::uint32_t>(instruction.size()) << 16) | spv::OpEntryPoint;
        }
        if (opcode == spv::OpSampledImage) {
            auto image = base(instruction[3], 0), sampler = base(instruction[4], 0);
            auto found = pairs.find({image, sampler});
            if (found == pairs.end()) {
                error = "Cannot resolve a combined sampler pair through this SPIR-V function parameter";
                return false;
            }
            const auto& pair = found->second;
            std::function<std::uint32_t(std::uint32_t, std::uint32_t, std::uint32_t)> clone =
                [&](std::uint32_t value, std::uint32_t oldVariable, std::uint32_t newVariable) {
                    if (value == oldVariable)
                        return newVariable;
                    auto copy = definitions.at(value);
                    copy[3] = clone(copy[3], oldVariable, newVariable);
                    auto id = next++;
                    copy[2] = id;
                    append(output, copy);
                    return id;
                };
            if (pair.imageVariable != image)
                instruction[3] = clone(instruction[3], image, pair.imageVariable);
            instruction[4] = clone(instruction[4], sampler, pair.samplerVariable);
        }
        append(output, instruction);
    }
    output[3] = next;
    words = std::move(output);
    return true;
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool ExpandCombinedPairs(Words&, std::vector<std::pair<std::uint32_t, std::uint32_t>>&, std::string& error) {
    error = "Combined policy requires SPIRV-Cross";
    return false;
}
} // namespace CyShaderConverter::detail
#endif
