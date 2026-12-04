#include "Lexer.h"
#include <cctype>
namespace CyShaderConverter::detail {
bool Lexer::Next(Token& t) noexcept {
    if (offset_ >= source_.size())
        return false;
    const auto start = offset_++;
    const auto ch = static_cast<unsigned char>(source_[start]);
    auto isIdent = [](unsigned char c) { return std::isalnum(c) != 0 || c == '_'; };
    if (std::isspace(ch)) {
        t.kind = TokenKind::Whitespace;
        while (offset_ < source_.size() && std::isspace(static_cast<unsigned char>(source_[offset_])))
            ++offset_;
    } else if (std::isalpha(ch) || ch == '_') {
        t.kind = TokenKind::Identifier;
        while (offset_ < source_.size() && isIdent(static_cast<unsigned char>(source_[offset_])))
            ++offset_;
    } else if (std::isdigit(ch)) {
        t.kind = TokenKind::Number;
        while (offset_ < source_.size() &&
               (isIdent(static_cast<unsigned char>(source_[offset_])) || source_[offset_] == '.'))
            ++offset_;
    } else if (ch == '"' || ch == '\'') {
        t.kind = TokenKind::String;
        while (offset_ < source_.size()) {
            const char c = source_[offset_++];
            if (c == '\\' && offset_ < source_.size())
                ++offset_;
            else if (c == static_cast<char>(ch))
                break;
        }
    } else if (ch == '/' && offset_ < source_.size() && source_[offset_] == '/') {
        t.kind = TokenKind::Comment;
        ++offset_;
        while (offset_ < source_.size() && source_[offset_] != '\n')
            ++offset_;
    } else if (ch == '/' && offset_ < source_.size() && source_[offset_] == '*') {
        t.kind = TokenKind::Comment;
        ++offset_;
        while (offset_ < source_.size()) {
            if (source_[offset_++] == '*' && offset_ < source_.size() && source_[offset_] == '/') {
                ++offset_;
                break;
            }
        }
    } else
        t.kind = TokenKind::Punctuation;
    t.offset = start;
    t.length = offset_ - start;
    return true;
}
std::vector<Token> Tokens(std::string_view s, bool trivia) {
    std::vector<Token> result;
    result.reserve(s.size() / 4);
    Lexer l(s);
    Token t{};
    while (l.Next(t))
        if (trivia || (t.kind != TokenKind::Whitespace && t.kind != TokenKind::Comment))
            result.push_back(t);
    return result;
}
} // namespace CyShaderConverter::detail
