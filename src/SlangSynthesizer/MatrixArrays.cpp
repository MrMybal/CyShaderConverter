#include "../Internal.h"
#include "Edits.h"
#include <map>
#include <set>

namespace CyShaderConverter::detail {
std::string WrapMatrixArrays(std::string_view source) {
    auto ts = Tokens(source);
    struct Field {
        std::size_t type, name, rank;
        std::string wrapper;
    };
    std::vector<Field> fields;
    std::set<std::string> identifiers;
    for (const auto& token : ts)
        if (token.kind == TokenKind::Identifier)
            identifiers.emplace(token.Text(source));
    std::map<std::string, std::string> wrappers;
    std::string definitions;
    for (std::size_t i = 0; i + 3 < ts.size(); ++i) {
        auto type = ts[i].Text(source);
        auto x = type.find('x');
        if (x == type.npos || x < 2 || x + 2 != type.size() || type[x - 1] < '2' || type[x - 1] > '4' ||
            type[x + 1] < '2' || type[x + 1] > '4')
            continue;
        auto scalar = type.substr(0, x - 1);
        if (scalar != "float" && scalar != "half" && scalar != "double")
            continue;
        if (ts[i + 1].kind != TokenKind::Identifier || ts[i + 2].Text(source) != "[")
            continue;
        auto qualifier = i ? ts[i - 1].Text(source) : std::string_view{};
        if (qualifier != "row_major" && qualifier != "column_major")
            throw std::runtime_error("Matrix array has no explicit physical qualifier");
        auto key = std::string(type) + "_" + std::string(qualifier);
        if (!wrappers.contains(key)) {
            auto name = "_cysc_matrix_" + key;
            for (unsigned suffix = 1; identifiers.contains(name); ++suffix)
                name = "_cysc_matrix_" + key + "_" + std::to_string(suffix);
            identifiers.insert(name);
            wrappers[key] = name;
            definitions += "struct " + name + " { " + std::string(qualifier) + " " + std::string(type) +
                           " _cysc_value; };\n";
        }
        std::size_t rank = 0, end = i + 2;
        while (end < ts.size() && ts[end].Text(source) == "[") {
            ++rank;
            end = Match(ts, source, end, "[", "]") + 1;
        }
        fields.push_back({i, i + 1, rank, wrappers.at(key)});
    }
    if (fields.empty())
        throw std::runtime_error("Mixed matrix arrays could not be represented");
    std::map<std::string, Field> names;
    for (const auto& field : fields) {
        auto name = std::string(ts[field.name].Text(source));
        if (auto found = names.find(name); found != names.end() && (found->second.wrapper != field.wrapper ||
                                                                    found->second.rank != field.rank))
            throw std::runtime_error("Ambiguous matrix array member in generated source: " + name);
        names.insert_or_assign(name, field);
    }
    std::vector<Edit> edits;
    for (const auto& field : fields)
        edits.push_back({ts[field.type - 1].offset, End(ts[field.type]), field.wrapper});
    for (std::size_t i = 0; i < ts.size(); ++i) {
        auto found = names.find(std::string(ts[i].Text(source)));
        if (found == names.end())
            continue;
        if (std::any_of(fields.begin(), fields.end(), [&](const auto& field) { return field.name == i; }))
            continue;
        auto before = i ? ts[i - 1].Text(source) : std::string_view{};
        if ((i && ts[i - 1].kind == TokenKind::Identifier && before != "return" && before != "else") ||
            before == ">")
            throw std::runtime_error("Shadowed matrix array member in generated source: " + found->first);
        auto end = i + 1;
        for (std::size_t dim = 0; dim < found->second.rank; ++dim) {
            if (end >= ts.size() || ts[end].Text(source) != "[")
                throw std::runtime_error("Whole matrix-array value requires a typed conversion");
            end = Match(ts, source, end, "[", "]") + 1;
        }
        edits.push_back({End(ts[end - 1]), End(ts[end - 1]), "._cysc_value"});
    }
    return definitions + ApplyEdits(source, std::move(edits));
}
} // namespace CyShaderConverter::detail
