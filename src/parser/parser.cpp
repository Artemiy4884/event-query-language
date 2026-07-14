#include "parser.hpp"

namespace eql {

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

// ---------------------------------------------------------------------------
// Token navigation helpers
// ---------------------------------------------------------------------------

const Token& Parser::peek() const {
    return tokens_[pos_];
}

const Token& Parser::peek_next() const {
    if (pos_ + 1 < tokens_.size()) return tokens_[pos_ + 1];
    return tokens_.back(); // EOF
}

const Token& Parser::advance() {
    if (pos_ < tokens_.size()) ++pos_;
    return tokens_[pos_ - 1];
}

bool Parser::check(TokenType type) const {
    return peek().type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) { advance(); return true; }
    return false;
}

const Token& Parser::expect(TokenType type, const std::string& what) {
    if (!check(type)) {
        throw ParseError(peek().line,
            "expected " + what + ", got '" + peek().lexeme + "'");
    }
    return advance();
}

// ---------------------------------------------------------------------------
// Program
// ---------------------------------------------------------------------------

Program Parser::parse() {
    Program prog;
    while (!check(TokenType::END_OF_FILE)) {
        TokenType t = peek().type;
        if (t == TokenType::KW_EVENT ||
            t == TokenType::KW_FUNCTION ||
            t == TokenType::KW_PATTERN) {
            prog.declarations.push_back(parse_declaration());
        } else {
            prog.statements.push_back(parse_statement());
        }
    }
    return prog;
}

// ---------------------------------------------------------------------------
// Declarations
// ---------------------------------------------------------------------------

NodePtr Parser::parse_declaration() {
    switch (peek().type) {
        case TokenType::KW_EVENT:    return parse_event_decl();
        case TokenType::KW_FUNCTION: return parse_function_decl();
        case TokenType::KW_PATTERN:  return parse_pattern_decl();
        default:
            throw ParseError(peek().line, "expected declaration");
    }
}

NodePtr Parser::parse_event_decl() {
    int line = peek().line;
    expect(TokenType::KW_EVENT, "'event'");
    auto name_tok = expect(TokenType::IDENT, "event type name");

    auto node = std::make_unique<EventDecl>();
    node->line = line;
    node->name = name_tok.lexeme;

    expect(TokenType::LBRACE, "'{'");
    while (!check(TokenType::RBRACE) && !check(TokenType::END_OF_FILE)) {
        FieldDecl field;
        field.line = peek().line;
        field.name = expect(TokenType::IDENT, "field name").lexeme;
        expect(TokenType::COLON, "':'");
        field.type = parse_primitive_type();
        node->fields.push_back(std::move(field));
        match(TokenType::COMMA); // optional trailing comma
    }
    expect(TokenType::RBRACE, "'}'");
    return node;
}

NodePtr Parser::parse_function_decl() {
    int line = peek().line;
    expect(TokenType::KW_FUNCTION, "'function'");
    auto name_tok = expect(TokenType::IDENT, "function name");
    expect(TokenType::ARROW, "'->'");
    auto ret_tok  = expect(TokenType::IDENT, "return type name");

    auto node = std::make_unique<FunctionDecl>();
    node->line        = line;
    node->name        = name_tok.lexeme;
    node->return_type = ret_tok.lexeme;

    expect(TokenType::LBRACE, "'{'");
    expect(TokenType::KW_SCRIPT, "'script'");
    expect(TokenType::COLON, "':'");
    node->script_path = expect(TokenType::STRING, "script path string").lexeme;
    expect(TokenType::RBRACE, "'}'");
    return node;
}

NodePtr Parser::parse_pattern_decl() {
    int line = peek().line;
    expect(TokenType::KW_PATTERN, "'pattern'");
    auto name_tok = expect(TokenType::IDENT, "pattern name");

    auto node = std::make_unique<PatternDecl>();
    node->line = line;
    node->name = name_tok.lexeme;

    // Channel parameters: (C1, C2, ...)
    expect(TokenType::LPAREN, "'('");
    node->params.push_back(expect(TokenType::IDENT, "channel parameter").lexeme);
    while (match(TokenType::COMMA)) {
        node->params.push_back(expect(TokenType::IDENT, "channel parameter").lexeme);
    }
    expect(TokenType::RPAREN, "')'");

    // Output types: -> TypeA, TypeB
    expect(TokenType::ARROW, "'->'");
    node->output_types.push_back(expect(TokenType::IDENT, "output type name").lexeme);
    while (match(TokenType::COMMA)) {
        // Could be a function name too — both are plain identifiers
        node->output_types.push_back(expect(TokenType::IDENT, "output type or function name").lexeme);
    }

    // Rules
    expect(TokenType::LBRACE, "'{'");
    while (!check(TokenType::RBRACE) && !check(TokenType::END_OF_FILE)) {
        node->rules.push_back(parse_rule_decl());
    }
    expect(TokenType::RBRACE, "'}'");
    return node;
}

std::unique_ptr<RuleDecl> Parser::parse_rule_decl() {
    int line = peek().line;
    expect(TokenType::KW_RULE, "'rule'");
    auto name_tok = expect(TokenType::IDENT, "rule name");

    auto node = std::make_unique<RuleDecl>();
    node->line = line;
    node->name = name_tok.lexeme;

    expect(TokenType::LBRACE, "'{'");
    node->body = parse_rule_body();
    expect(TokenType::RBRACE, "'}'");
    return node;
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

NodePtr Parser::parse_statement() {
    switch (peek().type) {
        case TokenType::KW_LOAD: return parse_load_stmt();
        case TokenType::KW_FIND: return parse_find_stmt();
        default:
            throw ParseError(peek().line,
                "expected statement (LOAD or FIND), got '" + peek().lexeme + "'");
    }
}

NodePtr Parser::parse_load_stmt() {
    int line = peek().line;
    expect(TokenType::KW_LOAD, "'LOAD'");
    auto path_tok = expect(TokenType::STRING, "file path string");
    expect(TokenType::KW_AS, "'as'");
    auto alias_tok = expect(TokenType::IDENT, "channel alias");

    auto node = std::make_unique<LoadStmt>();
    node->line      = line;
    node->file_path = path_tok.lexeme;
    node->alias     = alias_tok.lexeme;
    return node;
}

NodePtr Parser::parse_find_stmt() {
    int line = peek().line;
    expect(TokenType::KW_FIND, "'FIND'");
    auto pattern_tok = expect(TokenType::IDENT, "pattern name");

    expect(TokenType::KW_IN, "'IN'");

    // Channel bindings: (C1: AX, C2: AY)
    expect(TokenType::LPAREN, "'('");
    std::vector<ChannelBinding> bindings;
    do {
        ChannelBinding b;
        b.param   = expect(TokenType::IDENT, "channel parameter").lexeme;
        expect(TokenType::COLON, "':'");
        b.channel = expect(TokenType::IDENT, "channel alias").lexeme;
        bindings.push_back(std::move(b));
    } while (match(TokenType::COMMA));
    expect(TokenType::RPAREN, "')'");

    // Time window: [from:to]
    expect(TokenType::LBRACKET, "'['");
    int64_t from = parse_timestamp();
    expect(TokenType::COLON, "':'");
    int64_t to   = parse_timestamp();
    expect(TokenType::RBRACKET, "']'");

    auto node = std::make_unique<FindStmt>();
    node->line         = line;
    node->pattern_name = pattern_tok.lexeme;
    node->bindings     = std::move(bindings);
    node->from_time    = from;
    node->to_time      = to;
    return node;
}

int64_t Parser::parse_timestamp() {
    if (check(TokenType::INTEGER)) {
        int64_t v = peek().int_value;
        advance();
        return v;
    }
    if (check(TokenType::FLOAT)) {
        int64_t v = static_cast<int64_t>(peek().float_value);
        advance();
        return v;
    }
    throw ParseError(peek().line, "expected integer timestamp");
}

// ---------------------------------------------------------------------------
// Rule body
// ---------------------------------------------------------------------------

NodePtr Parser::parse_rule_body() {
    if (check(TokenType::KW_SEQ)) return parse_seq_expr();
    return parse_condition();
}

NodePtr Parser::parse_seq_expr() {
    int line = peek().line;
    expect(TokenType::KW_SEQ, "'Seq'");
    expect(TokenType::COLON, "':'");
    expect(TokenType::LBRACKET, "'['");

    auto node = std::make_unique<SeqExpr>();
    node->line = line;
    node->steps.push_back(parse_condition());
    while (match(TokenType::COMMA)) {
        node->steps.push_back(parse_condition());
    }
    expect(TokenType::RBRACKET, "']'");

    // Optional WITHIN N time constraint
    if (match(TokenType::KW_WITHIN)) {
        node->max_span = parse_timestamp();
    }

    return node;
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

NodePtr Parser::parse_condition() {
    auto left = parse_and_expr();
    while (check(TokenType::KW_OR)) {
        int line = peek().line;
        advance();
        auto right = parse_and_expr();
        auto bin = std::make_unique<BinaryExpr>();
        bin->line  = line;
        bin->op    = "or";
        bin->left  = std::move(left);
        bin->right = std::move(right);
        left = std::move(bin);
    }
    return left;
}

NodePtr Parser::parse_and_expr() {
    auto left = parse_not_expr();
    while (check(TokenType::KW_AND)) {
        int line = peek().line;
        advance();
        auto right = parse_not_expr();
        auto bin = std::make_unique<BinaryExpr>();
        bin->line  = line;
        bin->op    = "and";
        bin->left  = std::move(left);
        bin->right = std::move(right);
        left = std::move(bin);
    }
    return left;
}

NodePtr Parser::parse_not_expr() {
    if (check(TokenType::KW_NOT)) {
        int line = peek().line;
        advance();
        auto un = std::make_unique<UnaryExpr>();
        un->line    = line;
        un->op      = "not";
        un->operand = parse_not_expr();
        return un;
    }
    return parse_comparison();
}

NodePtr Parser::parse_comparison() {
    auto left = parse_primary();

    auto is_relop = [](TokenType t) {
        return t == TokenType::LT || t == TokenType::GT ||
               t == TokenType::LE || t == TokenType::GE ||
               t == TokenType::EQ || t == TokenType::NEQ;
    };

    if (!is_relop(peek().type)) return left;

    int line = peek().line;
    std::string op = advance().lexeme;
    auto right = parse_primary();

    auto bin = std::make_unique<BinaryExpr>();
    bin->line  = line;
    bin->op    = op;
    bin->left  = std::move(left);
    bin->right = std::move(right);
    return bin;
}

NodePtr Parser::parse_primary() {
    int line = peek().line;

    // Parenthesised expression
    if (match(TokenType::LPAREN)) {
        auto inner = parse_condition();
        expect(TokenType::RPAREN, "')'");
        return inner;
    }

    // Integer literal
    if (check(TokenType::INTEGER)) {
        auto n = std::make_unique<IntLiteralExpr>();
        n->line  = line;
        n->value = peek().int_value;
        advance();
        return n;
    }

    // Float literal
    if (check(TokenType::FLOAT)) {
        auto n = std::make_unique<FloatLiteralExpr>();
        n->line  = line;
        n->value = peek().float_value;
        advance();
        return n;
    }

    // String literal
    if (check(TokenType::STRING)) {
        auto n = std::make_unique<StringLiteralExpr>();
        n->line  = line;
        n->value = peek().lexeme;
        advance();
        return n;
    }

    // Channel attribute:  IDENT -> IDENT . IDENT
    if (check(TokenType::IDENT) &&
        peek_next().type == TokenType::ARROW) {

        auto ca = std::make_unique<ChannelAttrExpr>();
        ca->line          = line;
        ca->channel_param = advance().lexeme; // IDENT
        expect(TokenType::ARROW, "'->'");
        ca->event_type    = expect(TokenType::IDENT, "event type name").lexeme;
        expect(TokenType::DOT,   "'.'");
        ca->attribute     = expect(TokenType::IDENT, "attribute name").lexeme;
        return ca;
    }

    throw ParseError(line,
        "unexpected token '" + peek().lexeme + "' in expression");
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

PrimitiveType Parser::parse_primitive_type() {
    switch (peek().type) {
        case TokenType::KW_U32:      advance(); return PrimitiveType::U32;
        case TokenType::KW_U64:      advance(); return PrimitiveType::U64;
        case TokenType::KW_F32:      advance(); return PrimitiveType::F32;
        case TokenType::KW_F64:      advance(); return PrimitiveType::F64;
        case TokenType::KW_STRING_T: advance(); return PrimitiveType::STRING;
        case TokenType::KW_BOOL:     advance(); return PrimitiveType::BOOL;
        default:
            throw ParseError(peek().line,
                "expected primitive type (u32/u64/f32/f64/string/bool), got '"
                + peek().lexeme + "'");
    }
}

}
