#pragma once

#include "token.hpp"
#include <stdexcept>
#include <string>
#include <vector>

namespace eql {

class LexError : public std::runtime_error {
public:
    LexError(int line, const std::string& msg)
        : std::runtime_error("Lex error at line " + std::to_string(line) + ": " + msg) {}
};

class Lexer {
public:
    explicit Lexer(std::string source);
    std::vector<Token> tokenize();

private:
    std::string source_;
    size_t      pos_{0};
    int         line_{1};

    bool   at_end() const;
    char   peek() const;
    char   peek_next() const;
    char   advance();
    bool   match(char expected);

    void   skip_whitespace_and_comments();
    Token  read_string();
    Token  read_number();
    Token  read_ident_or_keyword();
    Token  make(TokenType type, std::string lexeme = "") const;
};

}
