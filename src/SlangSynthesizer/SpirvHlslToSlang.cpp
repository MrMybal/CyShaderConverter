#include "../Internal.h"
#include "Edits.h"
#include <array>
#include <charconv>
#include <map>
#include <set>
#include <tuple>

namespace CyShaderConverter::detail {
namespace {
std::string inlineEntryWrapper(std::string_view source, const ConvertOptions& o) {
    auto ts = Tokens(source);
    const auto helper = o.entryPoint + "_inner";
    std::size_t definition = ts.size(), helperOpen = 0, helperClose = 0, entryOpen = 0, entryClose = 0;
    std::vector<std::string_view> parameters;
    std::size_t occurrences = 0;
    for (std::size_t i = 1; i + 1 < ts.size(); ++i) {
        auto name = ts[i].Text(source);
        if (name == helper)
            ++occurrences;
        if ((name != helper && name != o.entryPoint) || ts[i + 1].Text(source) != "(")
            continue;
        auto close = Match(ts, source, i + 1, "(", ")");
        if (close + 1 >= ts.size() || ts[close + 1].Text(source) != "{" || ts[i - 1].Text(source) != "void")
            continue;
        if (name == o.entryPoint) {
            entryOpen = close + 1;
            entryClose = Match(ts, source, entryOpen, "{", "}");
            continue;
        }
        definition = i - 1;
        helperOpen = close + 1;
        helperClose = Match(ts, source, helperOpen, "{", "}");
        std::size_t first = i + 2;
        for (std::size_t j = first; j <= close; ++j)
            if (j == close || ts[j].Text(source) == ",") {
                if (j > first) {
                    auto variable = j - 1;
                    for (auto k = first; k < j; ++k)
                        if (ts[k].Text(source) == "[") {
                            variable = k - 1;
                            break;
                        }
                    parameters.push_back(ts[variable].Text(source));
                }
                first = j + 1;
            }
    }
    if (occurrences != 2 || definition == ts.size() || !entryOpen || entryOpen + 4 >= entryClose ||
        ts[entryOpen + 1].Text(source) != helper || ts[entryOpen + 2].Text(source) != "(")
        return std::string(source);
    auto callClose = Match(ts, source, entryOpen + 2, "(", ")");
    if (callClose + 2 != entryClose || ts[callClose + 1].Text(source) != ";")
        return std::string(source);
    std::size_t argument = entryOpen + 3;
    for (auto parameter : parameters) {
        if (argument >= callClose || ts[argument].Text(source) != parameter)
            return std::string(source);
        ++argument;
        if (argument < callClose) {
            if (ts[argument].Text(source) != ",")
                return std::string(source);
            ++argument;
        }
    }
    if (argument != callClose)
        return std::string(source);
    // The entire void entry body is one call, with identical parameter names.
    // Moving the helper body introduces neither argument evaluation nor scopes.
    // This also avoids treating mesh OutputVertices/OutputIndices as plain arrays.
    return ApplyEdits(
        source,
        {{ts[definition].offset, End(ts[helperClose]), ""},
         {End(ts[entryOpen]), ts[entryClose].offset,
          std::string(source.substr(End(ts[helperOpen]), ts[helperClose].offset - End(ts[helperOpen])))}});
}
} // namespace
std::string RebindNativeHlsl(std::string_view source, const ShaderReflection& reflection) {
    auto tokens = Tokens(source);
    std::vector<Edit> edits;
    std::size_t declaration = 0;
    int depth = 0;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        auto word = tokens[i].Text(source);
        if (word == "{")
            ++depth;
        else if (word == "}") {
            --depth;
            if (depth == 0)
                declaration = i + 1;
        } else if (word == ";" && depth == 0)
            declaration = i + 1;
        if (word != "register" || depth || i + 2 >= tokens.size())
            continue;
        const auto reg = tokens[i + 2].Text(source);
        if (reg.empty())
            continue;
        auto nameIndex = i - 2;
        while (tokens[nameIndex].Text(source) == "]") {
            int count = 1;
            while (nameIndex && count) {
                --nameIndex;
                if (tokens[nameIndex].Text(source) == "]")
                    ++count;
                else if (tokens[nameIndex].Text(source) == "[")
                    --count;
            }
            --nameIndex;
        }
        const bool block = tokens[declaration].Text(source) == "cbuffer";
        if (block)
            nameIndex = declaration + 1;
        auto name = tokens[nameIndex].Text(source);
        const ResourceBinding* selected = nullptr;
        for (const auto& r : reflection.resources) {
            const bool kind =
                reg[0] == 'b'
                    ? (r.kind == ResourceKind::UniformBuffer || r.kind == ResourceKind::PushConstant)
                : reg[0] == 's' ? (r.kind == ResourceKind::Sampler || r.kind == ResourceKind::SampledImage)
                : reg[0] == 'u'
                    ? (r.kind == ResourceKind::StorageBuffer || r.kind == ResourceKind::StorageImage)
                    : (r.kind == ResourceKind::SeparateImage || r.kind == ResourceKind::SampledImage ||
                       r.kind == ResourceKind::AccelerationStructure ||
                       r.kind == ResourceKind::StorageBuffer);
            if (!kind)
                continue;
            if (name == r.name || name == r.instanceName) {
                selected = &r;
                break;
            }
            const auto& base = r.instanceName.empty() ? r.name : r.instanceName;
            if (!base.empty() && name.starts_with(base + "_"))
                selected = &r;
        }
        if (!selected && block) {
            for (const auto& r : reflection.resources)
                if (r.kind == ResourceKind::UniformBuffer || r.kind == ResourceKind::PushConstant) {
                    if (selected) {
                        selected = nullptr;
                        break;
                    }
                    selected = &r;
                }
        }
        if (!selected)
            continue;
        const auto close = Match(tokens, source, i + 1, "(", ")");
        edits.push_back({tokens[i + 2].offset, tokens[close].offset,
                         std::string(1, reg[0]) + std::to_string(selected->binding) + ", space" +
                             std::to_string(selected->descriptorSet)});
        if (block && name != selected->name)
            edits.push_back({tokens[nameIndex].offset, End(tokens[nameIndex]), selected->name});
    }
    return ApplyEdits(source, std::move(edits));
}
std::string SynthesizeSlang(std::string_view source, const ConvertOptions& o,
                            const ShaderReflection& reflection) {
    auto inlined = inlineEntryWrapper(source, o);
    source = inlined;
    // First attach exact descriptor metadata to non-cbuffer resource declarations.
    auto ts = Tokens(source);
    std::vector<Edit> edits;
    // SPIRV-Cross redeclares HLSL's built-in RayDesc. Slang distinguishes that
    // user struct from the intrinsic TraceRayInline parameter. Remove only the
    // exact built-in definition, when a real RayQuery uses it.
    if (std::any_of(ts.begin(), ts.end(), [&](const auto& t) { return t.Text(source) == "RayQuery"; })) {
        constexpr std::array<std::string_view, 17> definition = {
            "struct", "RayDesc",   "{", "float3", "Origin", ";", "float", "TMin", ";",
            "float3", "Direction", ";", "float",  "TMax",   ";", "}",     ";"};
        for (std::size_t i = 0; i + definition.size() <= ts.size(); ++i) {
            bool exact = true;
            for (std::size_t j = 0; j < definition.size(); ++j)
                exact &= ts[i + j].Text(source) == definition[j];
            if (exact)
                edits.push_back({ts[i].offset, End(ts[i + definition.size() - 1]), ""});
        }
        if (!edits.empty()) {
            inlined = ApplyEdits(source, std::move(edits));
            source = inlined;
            ts = Tokens(source);
            edits.clear();
        }
    }
    std::size_t declaration = 0;
    int depth = 0;
    struct Pair {
        std::string image, sampler, type;
        std::string valueType = "float4", arrays;
        bool shadow = false;
        std::size_t imageStart = 0, imageEnd = 0, samplerStart = 0, samplerEnd = 0;
        std::uint32_t binding = 0, set = 0;
    };
    std::map<std::pair<std::uint32_t, std::uint32_t>, Pair> pairs;
    for (const auto& r : reflection.resources)
        if (r.kind == ResourceKind::SampledImage && o.samplerPolicy != SamplerPolicy::Separate) {
            Pair pair;
            pair.binding = r.binding;
            pair.set = r.descriptorSet;
            pair.shadow = r.imageDepth;
            pairs[{r.descriptorSet, r.binding}] = std::move(pair);
        }
    for (std::size_t i = 0; i < ts.size(); ++i) {
        auto t = ts[i].Text(source);
        if (t == "{") {
            ++depth;
        } else if (t == "}") {
            --depth;
            if (depth == 0)
                declaration = i + 1;
        } else if (t == ";" && depth == 0)
            declaration = i + 1;
        if (t != "register" || depth != 0 || i + 2 >= ts.size() || declaration >= ts.size())
            continue;
        // A cbuffer has no opening brace yet; ModernizeHlsl owns that declaration.
        if (ts[declaration].Text(source) == "cbuffer")
            continue;
        auto reg = ts[i + 2].Text(source);
        if (reg.size() < 2)
            continue;
        std::uint32_t binding = 0, set = 0;
        std::from_chars(reg.data() + 1, reg.data() + reg.size(), binding);
        auto close = Match(ts, source, i + 1, "(", ")");
        for (std::size_t j = i + 3; j < close; ++j) {
            auto a = ts[j].Text(source);
            if (a.starts_with("space"))
                std::from_chars(a.data() + 5, a.data() + a.size(), set);
        }
        auto end = close;
        while (end + 1 < ts.size() && ts[end + 1].Text(source) != ";")
            ++end;
        if (end + 1 < ts.size())
            ++end;
        auto colon = i - 1;
        auto nameIndex = colon - 1;
        while (ts[nameIndex].Text(source) == "]") {
            int nesting = 1;
            while (nameIndex > declaration && nesting) {
                --nameIndex;
                if (ts[nameIndex].Text(source) == "]")
                    ++nesting;
                else if (ts[nameIndex].Text(source) == "[")
                    --nesting;
            }
            if (nameIndex > declaration)
                --nameIndex;
        }
        auto name = std::string(ts[nameIndex].Text(source));
        const auto arrays =
            std::string(source.substr(End(ts[nameIndex]), ts[colon].offset - End(ts[nameIndex])));
        auto pair = pairs.find({set, binding});
        if (pair != pairs.end() && (reg[0] == 't' || reg[0] == 's')) {
            auto& p = pair->second;
            if (reg[0] == 't') {
                p.image = name;
                p.imageStart = ts[declaration].offset;
                p.imageEnd = End(ts[end]);
                p.type = ts[declaration].Text(source);
                p.arrays = arrays;
                if (declaration + 2 < nameIndex && ts[declaration + 1].Text(source) == "<")
                    p.valueType = source.substr(ts[declaration + 2].offset,
                                                ts[nameIndex - 1].offset - ts[declaration + 2].offset);
            } else {
                p.sampler = name;
                p.samplerStart = ts[declaration].offset;
                p.samplerEnd = End(ts[end]);
            }
        } else {
            for (const auto& resource : reflection.resources)
                if (resource.kind == ResourceKind::StorageImage && resource.descriptorSet == set &&
                    resource.binding == binding && resource.imageFormat) {
                    constexpr std::array formats = {"",          "rgba32f",      "rgba16f",
                                                    "r32f",      "rgba8",        "rgba8_snorm",
                                                    "rg32f",     "rg16f",        "r11f_g11f_b10f",
                                                    "r16f",      "rgba16",       "rgb10_a2",
                                                    "rg16",      "rg8",          "r16",
                                                    "r8",        "rgba16_snorm", "rg16_snorm",
                                                    "rg8_snorm", "r16_snorm",    "r8_snorm",
                                                    "rgba32i",   "rgba16i",      "rgba8i",
                                                    "r32i",      "rg32i",        "rg16i",
                                                    "rg8i",      "r16i",         "r8i",
                                                    "rgba32ui",  "rgba16ui",     "rgba8ui",
                                                    "r32ui",     "rgb10_a2ui",   "rg32ui",
                                                    "rg16ui",    "rg8ui",        "r16ui",
                                                    "r8ui",      "r64ui",        "r64i"};
                    if (resource.imageFormat < formats.size())
                        edits.push_back({ts[declaration].offset, ts[declaration].offset,
                                         "[[vk::image_format(\"" +
                                             std::string(formats[resource.imageFormat]) + "\")]]\n"});
                }
            edits.push_back(
                {ts[declaration].offset, ts[declaration].offset,
                 "[[vk::binding(" + std::to_string(binding) + ", " + std::to_string(set) + ")]]\n"});
        }
    }
    for (const auto& [key, p] : pairs) {
        (void)key;
        if (p.image.empty() || (p.sampler.empty() && p.type.find("MS") == std::string::npos))
            throw std::runtime_error("Combined sampler pair could not be reconstructed from SPIR-V bindings");
        if (o.targetLanguage == ShaderLanguage::Hlsl) {
            auto attr = "[[vk::combinedImageSampler]] [[vk::binding(" + std::to_string(p.binding) + ", " +
                        std::to_string(p.set) + ")]]\n";
            edits.push_back({p.imageStart, p.imageStart, attr});
            if (!p.sampler.empty())
                edits.push_back({p.samplerStart, p.samplerStart, attr});
            continue;
        }
        std::string type = p.type.starts_with("Texture") ? "Sampler" + p.type.substr(7) : "";
        if (p.shadow)
            type += "Shadow";
        if (type.empty())
            throw std::runtime_error("Unsupported combined image dimensionality: " + p.type);
        edits.push_back({p.imageStart, p.imageEnd,
                         "[[vk::image_format(\"unknown\")]] [[vk::binding(" + std::to_string(p.binding) +
                             ", " + std::to_string(p.set) + ")]] " + type +
                             (p.shadow ? "" : "<" + p.valueType + ">") + " " + p.image + p.arrays + ';'});
        if (!p.sampler.empty())
            edits.push_back({p.samplerStart, p.samplerEnd, ""});
        for (std::size_t i = 0; i < ts.size(); ++i)
            if (ts[i].Text(source) == p.image) {
                auto method = i + 1;
                while (method < ts.size() && ts[method].Text(source) == "[")
                    method = Match(ts, source, method, "[", "]") + 1;
                if (method + 3 >= ts.size() || ts[method].Text(source) != "." ||
                    ts[method + 2].Text(source) != "(" || ts[method + 3].Text(source) != p.sampler)
                    continue;
                auto comma = method + 4;
                while (comma < ts.size() && ts[comma].Text(source) == "[")
                    comma = Match(ts, source, comma, "[", "]") + 1;
                if (comma < ts.size() && ts[comma].Text(source) == ",")
                    edits.push_back({ts[method + 3].offset, End(ts[comma]), ""});
            }
    }
    auto annotated = ApplyEdits(source, std::move(edits));
    auto result = ModernizeHlsl(annotated, o, &reflection);
    // TEXCOORD locations in SPIRV-Cross HLSL encode SPIR-V location numbers exactly.
    ts = Tokens(result);
    edits.clear();
    if (o.targetLanguage == ShaderLanguage::Slang) {
        std::set<std::string> names;
        for (const auto& t : ts)
            if (t.kind == TokenKind::Identifier)
                names.emplace(t.Text(result));
        std::map<std::string, std::string> replacements;
        for (const auto& [oldName, newName] : std::vector<std::pair<std::string, std::string>>{
                 {"SPIRV_Cross_Input", "EntryInput"}, {"SPIRV_Cross_Output", "EntryOutput"}}) {
            auto chosen = newName;
            for (std::uint32_t suffix = 1; names.contains(chosen); ++suffix)
                chosen = newName + std::to_string(suffix);
            replacements.emplace(oldName, chosen);
        }
        for (const auto& t : ts)
            if (t.kind == TokenKind::Identifier)
                if (auto i = replacements.find(std::string(t.Text(result))); i != replacements.end())
                    edits.push_back({t.offset, End(t), i->second});
    }
    for (std::size_t i = 1; i + 1 < ts.size(); ++i)
        if (ts[i].Text(result) == ":" && ts[i + 1].Text(result).starts_with("TEXCOORD")) {
            auto semantic = ts[i + 1].Text(result);
            std::uint32_t loc = 0;
            std::from_chars(semantic.data() + 8, semantic.data() + semantic.size(), loc);
            bool known = false;
            for (const auto& v : reflection.inputs)
                known |= v.location == loc;
            for (const auto& v : reflection.outputs)
                known |= v.location == loc;
            if (known) {
                std::size_t start = i;
                while (start > 0 && ts[start - 1].Text(result) != ";" && ts[start - 1].Text(result) != "{" &&
                       ts[start - 1].Text(result) != "(" && ts[start - 1].Text(result) != ",")
                    --start;
                edits.push_back(
                    {ts[start].offset, ts[start].offset, "[[vk::location(" + std::to_string(loc) + ")]] "});
            }
        }
    result = ApplyEdits(result, std::move(edits));
    // Slang's std140 array-of-matrix lowering uses the session default for its
    // physical wrapper. Retain the canonical layout as a source-visible pragma.
    MatrixLayout arrays = MatrixLayout::Auto;
    bool mixedArrays = false;
    auto visit = [&](auto&& self, const std::vector<BufferMember>& members) -> void {
        for (const auto& m : members) {
            if (m.matrixStride && !m.type.arrayDimensions.empty()) {
                if (arrays != MatrixLayout::Auto && arrays != m.matrixLayout)
                    mixedArrays = true;
                arrays = m.matrixLayout;
            }
            self(self, m.members);
        }
    };
    if (o.targetLanguage == ShaderLanguage::Slang || o.targetLanguage == ShaderLanguage::Hlsl) {
        for (const auto& resource : reflection.resources)
            visit(visit, resource.members);
        if (mixedArrays)
            result = WrapMatrixArrays(result);
        else if (arrays != MatrixLayout::Auto) {
            auto layout = arrays == MatrixLayout::RowMajor ? "column_major" : "row_major";
            ts = Tokens(result);
            edits.clear();
            bool pragma = false;
            for (std::size_t i = 0; i + 5 < ts.size(); ++i)
                if (ts[i].Text(result) == "#" && ts[i + 1].Text(result) == "pragma" &&
                    ts[i + 2].Text(result) == "pack_matrix") {
                    pragma = true;
                    edits.push_back({ts[i + 4].offset, End(ts[i + 4]), layout});
                }
            result = ApplyEdits(result, std::move(edits));
            if (!pragma)
                result = std::string("#pragma pack_matrix(") + layout + ")\n" + result;
        }
    }
    if (o.targetLanguage == ShaderLanguage::Hlsl && o.hlslTarget == HlslShaderModel::SM5_0) {
        // SM5.0 has no register spaces. Vulkan annotations retain the canonical
        // set/binding while each D3D register class gets disjoint physical ranges.
        ts = Tokens(result);
        edits.clear();
        std::map<std::tuple<char, std::uint32_t, std::uint32_t>, std::uint32_t> registers;
        std::map<char, std::uint32_t> next;
        for (std::size_t i = 0; i + 2 < ts.size(); ++i)
            if (ts[i].Text(result) == "register" && ts[i + 1].Text(result) == "(") {
                auto reg = ts[i + 2].Text(result);
                if (reg.size() < 2)
                    continue;
                std::uint32_t binding = 0, set = 0;
                std::from_chars(reg.data() + 1, reg.data() + reg.size(), binding);
                auto end = Match(ts, result, i + 1, "(", ")");
                for (auto j = i + 3; j < end; ++j) {
                    auto value = ts[j].Text(result);
                    if (value.starts_with("space"))
                        std::from_chars(value.data() + 5, value.data() + value.size(), set);
                }
                auto key = std::tuple{reg[0], set, binding};
                if (!registers.contains(key)) {
                    std::uint32_t count = 1;
                    for (const auto& r : reflection.resources)
                        if (r.descriptorSet == set && r.binding == binding) {
                            count = std::max(1u, r.count);
                            break;
                        }
                    registers[key] = next[reg[0]];
                    next[reg[0]] += count;
                }
                edits.push_back({ts[i + 2].offset, ts[end].offset,
                                 std::string(1, reg[0]) + std::to_string(registers[key])});
            }
        result = ApplyEdits(result, std::move(edits));
    }
    return result;
}
} // namespace CyShaderConverter::detail
