#pragma once
#include <cstddef>
#include <string_view>
#include <vector>
namespace CyShaderConverter::detail {
enum class TokenKind { Identifier, Number, String, Comment, Whitespace, Punctuation };
struct Token {
    TokenKind kind;
    std::size_t offset, length;
    std::string_view Text(std::string_view s) const {
        return s.substr(offset, length);
    }
};
// Non-owning, single pass, no allocation per token. Trivia is retained verbatim.
class Lexer {
  public:
    explicit Lexer(std::string_view source) : source_(source) {}
    bool Next(Token&) noexcept;

  private:
    std::string_view source_;
    std::size_t offset_ = 0;
};
std::vector<Token> Tokens(std::string_view, bool trivia = false);
} // namespace CyShaderConverter::detail
