#pragma once
#include "Lexer.h"
#include <algorithm>
#include <stdexcept>
#include <string>
namespace CyShaderConverter::detail {
struct Edit {
    std::size_t begin, end;
    std::string replacement;
};
inline std::string ApplyEdits(std::string_view source, std::vector<Edit> edits) {
    std::stable_sort(edits.begin(), edits.end(),
                     [](const auto& a, const auto& b) { return a.begin < b.begin; });
    std::string out;
    out.reserve(source.size() + source.size() / 4);
    std::size_t offset = 0;
    for (const auto& e : edits) {
        if (e.begin < offset)
            throw std::runtime_error("Overlapping synthesizer edits");
        out.append(source.substr(offset, e.begin - offset));
        out += e.replacement;
        offset = e.end;
    }
    out.append(source.substr(offset));
    return out;
}
inline std::size_t Match(const std::vector<Token>& ts, std::string_view source, std::size_t at,
                         std::string_view open, std::string_view close) {
    int depth = 0;
    for (std::size_t i = at; i < ts.size(); ++i) {
        auto t = ts[i].Text(source);
        if (t == open)
            ++depth;
        else if (t == close && !--depth)
            return i;
    }
    throw std::runtime_error("Unbalanced token group in source");
}
inline std::size_t End(const Token& t) {
    return t.offset + t.length;
}
} // namespace CyShaderConverter::detail
