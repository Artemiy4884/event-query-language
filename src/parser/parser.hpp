#pragma once

#include "ast.hpp"
#include "lexer/token.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace eql {

class ParseError : public std::runtime_error {
public:
    ParseError(int line, const std::string& msg)
        : std::runtime_error("Parse error at line " + std::to_string(line) + ": " + msg) {}
};

// Recursive-descent parser for the EQL language.
// Consumes a flat token stream and produces a Program AST.
class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    Program parse();

private:
    std::vector<Token> tokens_;
    size_t             pos_{0};

    // Token navigation
    const Token& peek() const;
    const Token& peek_next() const;
    const Token& advance();
    bool         check(TokenType type) const;
    bool         match(TokenType type);
    const Token& expect(TokenType type, const std::string& what);

    // Top-level
    NodePtr     parse_declaration();
    NodePtr     parse_statement();

    // Declarations
    NodePtr     parse_event_decl();
    NodePtr     parse_function_decl();
    NodePtr     parse_pattern_decl();
    std::unique_ptr<RuleDecl> parse_rule_decl();

    // Statements
    NodePtr     parse_load_stmt();
    NodePtr     parse_find_stmt();
    int64_t     parse_timestamp();

    // Expressions (precedence climbing)
    NodePtr     parse_condition();    // or
    NodePtr     parse_and_expr();
    NodePtr     parse_not_expr();
    NodePtr     parse_comparison();
    NodePtr     parse_primary();

    // Rule body
    NodePtr     parse_rule_body();
    NodePtr     parse_seq_expr();

    // Helpers
    PrimitiveType parse_primitive_type();
};

}
