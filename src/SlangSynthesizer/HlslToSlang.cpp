#include "../Internal.h"
#include "Edits.h"
#include <charconv>
#include <unordered_set>

namespace CyShaderConverter::detail {
std::string RepairStrictCasts(std::string_view source, const std::vector<Diagnostic>& diagnostics,
                              std::string_view sourceName) {
    const auto ts = Tokens(source);
    std::vector<Edit> edits;
    struct Numeric {
        std::string scalar;
        unsigned width = 1;
        bool operator==(const Numeric&) const = default;
    };
    auto numeric = [](std::string_view name) {
        Numeric n;
        if (name.starts_with("vector<") && name.ends_with(">")) {
            auto comma = name.find(',');
            if (comma == name.npos)
                return n;
            n.scalar = name.substr(7, comma - 7);
            std::from_chars(name.data() + comma + 1, name.data() + name.size() - 1, n.width);
        } else {
            if (!name.empty() && name.back() >= '1' && name.back() <= '4') {
                n.width = unsigned(name.back() - '0');
                name.remove_suffix(1);
            }
            n.scalar = name;
        }
        if (n.scalar != "float" && n.scalar != "half" && n.scalar != "double" && n.scalar != "int" &&
            n.scalar != "uint" && n.scalar != "bool")
            n.scalar.clear();
        return n;
    };
    std::uint32_t line = 0, column = 0;
    for (const auto& diagnostic : diagnostics) {
        if (diagnostic.severity == DiagnosticSeverity::Error) {
            line = diagnostic.file == sourceName ? diagnostic.line : 0;
            column = diagnostic.column;
        }
        constexpr std::string_view expectedPrefix = "expected an expression of type '";
        auto expected = diagnostic.message.find(expectedPrefix);
        if (expected == std::string::npos || !line || !column)
            continue;
        expected += expectedPrefix.size();
        auto end = diagnostic.message.find('\'', expected);
        if (end == std::string::npos)
            continue;
        auto type = std::string_view(diagnostic.message).substr(expected, end - expected);
        auto got = diagnostic.message.find("got '", end);
        if (got == std::string::npos)
            continue;
        got += 5;
        auto actualEnd = diagnostic.message.find('\'', got);
        if (actualEnd == std::string::npos)
            continue;
        auto target = numeric(type),
             actual = numeric(std::string_view(diagnostic.message).substr(got, actualEnd - got));
        if (target.scalar.empty() || target.width < 1 || target.width > 4 || actual.width > 4 ||
            target.scalar != actual.scalar || target.width >= actual.width)
            continue;
        std::size_t offset = 0;
        for (std::uint32_t row = 1; row < line && offset < source.size(); ++row) {
            auto next = source.find('\n', offset);
            offset = next == source.npos ? source.size() : next + 1;
        }
        offset += column - 1;
        // Only a compiler-confirmed HLSL vector truncation in a typed initializer
        // is changed. The declared type and the compiler's expected type must agree.
        for (std::size_t i = 0; i + 3 < ts.size(); ++i)
            if (numeric(ts[i].Text(source)) == target && ts[i + 1].kind == TokenKind::Identifier &&
                ts[i + 2].Text(source) == "=") {
                auto first = i + 3, last = first;
                int depth = 0;
                for (; last < ts.size(); ++last) {
                    auto word = ts[last].Text(source);
                    if (depth == 0 && (word == ";" || word == ","))
                        break;
                    if (word == "(" || word == "[" || word == "{")
                        ++depth;
                    else if (word == ")" || word == "]" || word == "}")
                        --depth;
                }
                if (last == first || last == ts.size() || offset < ts[first].offset ||
                    offset > End(ts[last - 1]))
                    continue;
                const auto begin = ts[first].offset, finish = End(ts[last - 1]);
                if (std::none_of(edits.begin(), edits.end(), [&](const auto& e) { return e.begin == begin; }))
                    edits.push_back({begin, finish,
                                     target.scalar +
                                         (target.width > 1 ? std::to_string(target.width) : std::string{}) +
                                         "((" + std::string(source.substr(begin, finish - begin)) + ")." +
                                         std::string("xyzw").substr(0, target.width) + ")"});
            }
    }
    return ApplyEdits(source, std::move(edits));
}
std::string ModernizeHlsl(std::string_view source, const ConvertOptions& o,
                          const ShaderReflection* reflection) {
    const auto ts = Tokens(source);
    std::vector<Edit> edits;
    std::unordered_map<std::string, std::string> globals;
    std::vector<std::pair<std::size_t, std::size_t>> blockRanges;
    const bool idiomatic =
        o.slangMode == SlangEmissionMode::Idiomatic && o.targetLanguage != ShaderLanguage::Hlsl;
    std::string matrixPreamble;
    if (o.sourceLanguage == ShaderLanguage::Hlsl && o.targetLanguage == ShaderLanguage::Slang) {
        bool row = o.matrixLayout == MatrixLayout::RowMajor;
        if (o.matrixLayout == MatrixLayout::Auto)
            for (std::size_t i = 0; i + 5 < ts.size(); ++i)
                if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "pragma" &&
                    ts[i + 2].Text(source) == "pack_matrix")
                    row = ts[i + 4].Text(source) == "row_major";
        if (!idiomatic) {
            bool pragma = false;
            for (std::size_t i = 0; i + 5 < ts.size(); ++i)
                if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "pragma" &&
                    ts[i + 2].Text(source) == "pack_matrix") {
                    pragma = true;
                    edits.push_back({ts[i + 4].offset, End(ts[i + 4]), row ? "row_major" : "column_major"});
                }
            if (!pragma)
                matrixPreamble =
                    row ? "#pragma pack_matrix(row_major)\n" : "#pragma pack_matrix(column_major)\n";
            for (std::size_t i = 0; i < ts.size(); ++i) {
                auto word = ts[i].Text(source);
                auto x = word.find('x');
                const bool matrix = x > 0 && x + 2 == word.size() && x >= 2 &&
                                    (word.substr(0, x - 1) == "float" || word.substr(0, x - 1) == "half" ||
                                     word.substr(0, x - 1) == "double" || word.substr(0, x - 1) == "int" ||
                                     word.substr(0, x - 1) == "uint" || word.substr(0, x - 1) == "bool") &&
                                    std::isdigit(static_cast<unsigned char>(word[x - 1])) &&
                                    std::isdigit(static_cast<unsigned char>(word[x + 1]));
                if (matrix && (i == 0 || (ts[i - 1].Text(source) != "row_major" &&
                                          ts[i - 1].Text(source) != "column_major")))
                    edits.push_back({ts[i].offset, ts[i].offset, row ? "row_major " : "column_major "});
            }
        }
    }
    // Locate declarations and function definitions through balanced token groups.
    for (std::size_t i = 0; i < ts.size(); ++i) {
        auto t = ts[i].Text(source);
        if (t == "cbuffer" && i + 1 < ts.size()) {
            auto name = std::string(ts[i + 1].Text(source));
            std::size_t open = i + 2;
            while (open < ts.size() && ts[open].Text(source) != "{")
                ++open;
            if (open == ts.size())
                continue;
            auto close = Match(ts, source, open, "{", "}");
            auto last = close;
            if (last + 1 < ts.size() && ts[last + 1].Text(source) == ";")
                ++last;
            const ResourceBinding* meta = nullptr;
            if (reflection)
                for (const auto& r : reflection->resources) {
                    auto a = r.name, b = name;
                    for (auto& c : a)
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    for (auto& c : b)
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if (a == b &&
                        (r.kind == ResourceKind::UniformBuffer || r.kind == ResourceKind::PushConstant)) {
                        meta = &r;
                        break;
                    }
                }
            std::string attr;
            if (meta)
                attr = meta->kind == ResourceKind::PushConstant
                           ? "[[vk::push_constant]]\n"
                           : "[[vk::binding(" + std::to_string(meta->binding) + ", " +
                                 std::to_string(meta->descriptorSet) + ")]]\n";
            if (idiomatic) {
                std::string fields;
                std::vector<Edit> fieldEdits;
                std::size_t fieldStart = open + 1, index = 0;
                for (std::size_t j = open + 1; j < close; ++j)
                    if (ts[j].Text(source) == ";") {
                        std::size_t nameIndex = j;
                        for (std::size_t k = fieldStart; k < j; ++k)
                            if (ts[k].Text(source) == ":" || ts[k].Text(source) == "[") {
                                nameIndex = k;
                                break;
                            }
                        if (nameIndex == j)
                            nameIndex = j;
                        if (nameIndex > fieldStart && ts[nameIndex - 1].kind == TokenKind::Identifier) {
                            auto member = std::string(ts[nameIndex - 1].Text(source));
                            globals[member] = name + '.' + member;
                        }
                        if (meta && index < meta->members.size() && fieldStart < j) {
                            fieldEdits.push_back(
                                {ts[fieldStart].offset, ts[fieldStart].offset,
                                 "[[vk::offset(" + std::to_string(meta->members[index].offset) + ")]] "});
                        }
                        for (std::size_t k = fieldStart; k + 2 < j; ++k)
                            if (ts[k].Text(source) == ":" && ts[k + 1].Text(source) == "packoffset")
                                fieldEdits.push_back({ts[k].offset, End(ts[j - 1]), ""});
                        ++index;
                        fieldStart = j + 1;
                    }
                // Edits use original offsets; preserve all trivia within the declaration.
                const auto base = End(ts[open]);
                const auto end = ts[close].offset;
                for (auto& e : fieldEdits) {
                    e.begin -= base;
                    e.end -= base;
                }
                fields = ApplyEdits(source.substr(base, end - base), std::move(fieldEdits));
                auto tail = attr + "ConstantBuffer<" + name + "_Data> " + name;
                if (!meta)
                    tail += std::string(source.substr(End(ts[i + 1]), ts[open].offset - End(ts[i + 1])));
                edits.push_back({ts[i].offset, End(ts[last]),
                                 "struct " + name + "_Data\n{" + fields + "};\n" + tail + ";"});
                blockRanges.emplace_back(ts[i].offset, End(ts[last]));
            } else if (!attr.empty())
                edits.push_back({ts[i].offset, ts[i].offset, std::move(attr)});
            i = last;
            continue;
        }
        if (t == o.entryPoint && i + 1 < ts.size() && ts[i + 1].Text(source) == "(") {
            auto close = Match(ts, source, i + 1, "(", ")");
            std::size_t body = close + 1;
            while (body < ts.size() && ts[body].Text(source) != "{" && ts[body].Text(source) != ";")
                ++body;
            if (body < ts.size() && ts[body].Text(source) == "{") {
                // Add attribute only if a shader attribute already preceding this definition is absent.
                std::size_t start = i;
                while (start > 0 && ts[start - 1].Text(source) != "}" && ts[start - 1].Text(source) != ";")
                    --start;
                bool has = false;
                for (std::size_t k = start; k < i; ++k)
                    if (ts[k].Text(source) == "shader")
                        has = true;
                if (!has && o.targetLanguage != ShaderLanguage::Hlsl)
                    edits.push_back({ts[start].offset, ts[start].offset,
                                     "[shader(\"" + std::string(StageName(o.stage)) + "\")]\n"});
            }
        }
    }
    if (idiomatic)
        for (std::size_t i = 0; i < ts.size(); ++i) {
            const auto& t = ts[i];
            bool inside = false;
            for (const auto& [a, b] : blockRanges)
                if (t.offset >= a && t.offset < b) {
                    inside = true;
                    break;
                }
            if (inside)
                continue;
            if (auto g = globals.find(std::string(t.Text(source)));
                g != globals.end() && (i == 0 || ts[i - 1].Text(source) != "."))
                edits.push_back({t.offset, End(t), g->second});
            if (t.Text(source) == "unsigned" && i + 1 < ts.size() && ts[i + 1].Text(source) == "int") {
                edits.push_back({t.offset, End(ts[++i]), "uint"});
            }
        }
    return matrixPreamble + ApplyEdits(source, std::move(edits));
}
} // namespace CyShaderConverter::detail
