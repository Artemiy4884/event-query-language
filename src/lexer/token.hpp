#pragma once

#include <cstdint>
#include <string>

namespace eql {

enum class TokenType {
    // Literals
    INTEGER,
    FLOAT,
    STRING,
    IDENT,

    // Declaration keywords
    KW_EVENT,
    KW_FUNCTION,
    KW_PATTERN,
    KW_RULE,
    KW_SCRIPT,

    // Expression keywords
    KW_SEQ,
    KW_WITHIN,
    KW_AND,
    KW_OR,
    KW_NOT,

    // Statement keywords
    KW_LOAD,
    KW_FIND,
    KW_IN,
    KW_AS,

    // Primitive type keywords
    KW_U32,
    KW_U64,
    KW_F32,
    KW_F64,
    KW_STRING_T,
    KW_BOOL,

    // Two-char operators
    ARROW,  // ->
    LE,     // <=
    GE,     // >=
    EQ,     // ==
    NEQ,    // !=

    // Single-char operators / punctuation
    LT,        // <
    GT,        // >
    COLON,     // :
    COMMA,     // ,
    DOT,       // .
    SEMICOLON, // ;

    // Delimiters
    LBRACE,   // {
    RBRACE,   // }
    LPAREN,   // (
    RPAREN,   // )
    LBRACKET, // [
    RBRACKET, // ]

    END_OF_FILE
};

struct Token {
    TokenType   type;
    std::string lexeme;
    int64_t     int_value{0};
    double      float_value{0.0};
    int         line{1};
};

}
