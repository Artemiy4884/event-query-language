#include "lexer.hpp"

#include <unordered_map>

namespace eql {

namespace {

const std::unordered_map<std::string, TokenType> KEYWORDS = {
    {"event",    TokenType::KW_EVENT},
    {"function", TokenType::KW_FUNCTION},
    {"pattern",  TokenType::KW_PATTERN},
    {"rule",     TokenType::KW_RULE},
    {"script",   TokenType::KW_SCRIPT},
    {"Seq",      TokenType::KW_SEQ},
    {"WITHIN",   TokenType::KW_WITHIN},
    {"and",      TokenType::KW_AND},
    {"or",       TokenType::KW_OR},
    {"not",      TokenType::KW_NOT},
    {"LOAD",     TokenType::KW_LOAD},
    {"FIND",     TokenType::KW_FIND},
    {"IN",       TokenType::KW_IN},
    {"as",       TokenType::KW_AS},
    {"u32",      TokenType::KW_U32},
    {"u64",      TokenType::KW_U64},
    {"f32",      TokenType::KW_F32},
    {"f64",      TokenType::KW_F64},
    {"string",   TokenType::KW_STRING_T},
    {"bool",     TokenType::KW_BOOL},
};

}

Lexer::Lexer(std::string source) : source_(std::move(source)) {}

bool Lexer::at_end() const { return pos_ >= source_.size(); }

char Lexer::peek() const {
    return at_end() ? '\0' : source_[pos_];
}

char Lexer::peek_next() const {
    return (pos_ + 1 >= source_.size()) ? '\0' : source_[pos_ + 1];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') ++line_;
    return c;
}

bool Lexer::match(char expected) {
    if (at_end() || source_[pos_] != expected) return false;
    advance();
    return true;
}

Token Lexer::make(TokenType type, std::string lexeme) const {
    return Token{type, std::move(lexeme), 0, 0.0, line_};
}

void Lexer::skip_whitespace_and_comments() {
    while (!at_end()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek_next() == '/') {
            while (!at_end() && peek() != '\n') advance();
        } else {
            break;
        }
    }
}

Token Lexer::read_string() {
    int start_line = line_;
    std::string value;
    while (!at_end() && peek() != '"') {
        char c = advance();
        if (c == '\\') {
            if (at_end()) throw LexError(start_line, "unterminated string escape");
            char esc = advance();
            switch (esc) {
                case '"':  value += '"';  break;
                case '\\': value += '\\'; break;
                case 'n':  value += '\n'; break;
                case 't':  value += '\t'; break;
                default:   value += esc;  break;
            }
        } else {
            value += c;
        }
    }
    if (at_end()) throw LexError(start_line, "unterminated string literal");
    advance();
    return Token{TokenType::STRING, value, 0, 0.0, start_line};
}

Token Lexer::read_number() {
    int start_line = line_;
    size_t start = pos_ - 1;
    bool is_float = false;

    while (!at_end() && std::isdigit(peek())) advance();

    if (!at_end() && peek() == '.' && std::isdigit(peek_next())) {
        is_float = true;
        advance(); // consume '.'
        while (!at_end() && std::isdigit(peek())) advance();
    }

    std::string lexeme = source_.substr(start, pos_ - start);

    if (is_float) {
        double val = std::stod(lexeme);
        return Token{TokenType::FLOAT, lexeme, 0, val, start_line};
    }
    int64_t val = std::stoll(lexeme);
    return Token{TokenType::INTEGER, lexeme, val, 0.0, start_line};
}

Token Lexer::read_ident_or_keyword() {
    int start_line = line_;
    size_t start = pos_ - 1;
    while (!at_end() && (std::isalnum(peek()) || peek() == '_')) advance();
    std::string lexeme = source_.substr(start, pos_ - start);

    auto it = KEYWORDS.find(lexeme);
    if (it != KEYWORDS.end()) {
        return Token{it->second, lexeme, 0, 0.0, start_line};
    }
    return Token{TokenType::IDENT, lexeme, 0, 0.0, start_line};
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;

    while (true) {
        skip_whitespace_and_comments();
        if (at_end()) {
            tokens.push_back(make(TokenType::END_OF_FILE, ""));
            break;
        }

        int tok_line = line_;
        char c = advance();

        switch (c) {
            case '{': tokens.push_back({TokenType::LBRACE,   "{", 0, 0.0, tok_line}); break;
            case '}': tokens.push_back({TokenType::RBRACE,   "}", 0, 0.0, tok_line}); break;
            case '(': tokens.push_back({TokenType::LPAREN,   "(", 0, 0.0, tok_line}); break;
            case ')': tokens.push_back({TokenType::RPAREN,   ")", 0, 0.0, tok_line}); break;
            case '[': tokens.push_back({TokenType::LBRACKET, "[", 0, 0.0, tok_line}); break;
            case ']': tokens.push_back({TokenType::RBRACKET, "]", 0, 0.0, tok_line}); break;
            case ',': tokens.push_back({TokenType::COMMA,    ",", 0, 0.0, tok_line}); break;
            case '.': tokens.push_back({TokenType::DOT,      ".", 0, 0.0, tok_line}); break;
            case ';': tokens.push_back({TokenType::SEMICOLON,";", 0, 0.0, tok_line}); break;

            case '-':
                if (match('>')) tokens.push_back({TokenType::ARROW, "->", 0, 0.0, tok_line});
                else throw LexError(tok_line, "expected '>' after '-'");
                break;

            case ':': tokens.push_back({TokenType::COLON, ":", 0, 0.0, tok_line}); break;

            case '<':
                if (match('=')) tokens.push_back({TokenType::LE, "<=", 0, 0.0, tok_line});
                else            tokens.push_back({TokenType::LT, "<",  0, 0.0, tok_line});
                break;

            case '>':
                if (match('=')) tokens.push_back({TokenType::GE, ">=", 0, 0.0, tok_line});
                else            tokens.push_back({TokenType::GT, ">",  0, 0.0, tok_line});
                break;

            case '=':
                if (match('=')) tokens.push_back({TokenType::EQ, "==", 0, 0.0, tok_line});
                else throw LexError(tok_line, "unexpected '='; did you mean '=='?");
                break;

            case '!':
                if (match('=')) tokens.push_back({TokenType::NEQ, "!=", 0, 0.0, tok_line});
                else throw LexError(tok_line, "unexpected '!'; did you mean '!='?");
                break;

            case '"':
                tokens.push_back(read_string());
                break;

            default:
                if (std::isdigit(c)) {
                    tokens.push_back(read_number());
                } else if (std::isalpha(c) || c == '_') {
                    tokens.push_back(read_ident_or_keyword());
                } else {
                    throw LexError(tok_line,
                        std::string("unexpected character '") + c + "'");
                }
                break;
        }
    }

    return tokens;
}

}
