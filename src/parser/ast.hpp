#pragma once

#include "common/types.hpp"

#include <memory>
#include <string>
#include <vector>

namespace eql {

// ---------------------------------------------------------------------------
// AST node hierarchy
// ---------------------------------------------------------------------------

struct AstNode {
    int line{0};
    virtual ~AstNode() = default;
};

using NodePtr = std::unique_ptr<AstNode>;

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

// C1->EventType.attribute
struct ChannelAttrExpr : AstNode {
    std::string channel_param; // e.g. "C1"
    std::string event_type;    // e.g. "S"
    std::string attribute;     // e.g. "value_start"
};

struct IntLiteralExpr : AstNode {
    int64_t value;
};

struct FloatLiteralExpr : AstNode {
    double value;
};

struct StringLiteralExpr : AstNode {
    std::string value;
};

struct BoolLiteralExpr : AstNode {
    bool value;
};

// Binary: arithmetic/relational/logical
struct BinaryExpr : AstNode {
    std::string op; // "<", ">", "<=", ">=", "==", "!=", "and", "or"
    NodePtr     left;
    NodePtr     right;
};

struct UnaryExpr : AstNode {
    std::string op; // "not"
    NodePtr     operand;
};

// ---------------------------------------------------------------------------
// Rule body
// ---------------------------------------------------------------------------

// Seq: [step1, step2, ...]  — each step is a condition expression
// Optional WITHIN N constraint: last_event.start_time - first_event.start_time <= max_span
struct SeqExpr : AstNode {
    std::vector<NodePtr> steps;
    int64_t max_span{-1};   // -1 means unconstrained
};

// ---------------------------------------------------------------------------
// Declarations
// ---------------------------------------------------------------------------

struct FieldDecl {
    std::string   name;
    PrimitiveType type;
    int           line{0};
};

struct EventDecl : AstNode {
    std::string            name;
    std::vector<FieldDecl> fields;
};

struct FunctionDecl : AstNode {
    std::string name;
    std::string return_type;
    std::string script_path;
};

struct RuleDecl : AstNode {
    std::string name;
    NodePtr     body; // SeqExpr or a condition expression
};

struct PatternDecl : AstNode {
    std::string              name;
    std::vector<std::string> params;        // channel parameter names
    std::vector<std::string> output_types;  // declared output event types
    std::vector<std::unique_ptr<RuleDecl>> rules;
};

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

struct LoadStmt : AstNode {
    std::string file_path;
    std::string alias;
};

struct ChannelBinding {
    std::string param;   // pattern channel parameter
    std::string channel; // loaded channel alias
};

struct FindStmt : AstNode {
    std::string                  pattern_name;
    std::vector<ChannelBinding>  bindings;
    int64_t                      from_time{0};
    int64_t                      to_time{0};
};

// ---------------------------------------------------------------------------
// Top-level program
// ---------------------------------------------------------------------------

struct Program {
    std::vector<NodePtr> declarations; // EventDecl, FunctionDecl, PatternDecl
    std::vector<NodePtr> statements;   // LoadStmt, FindStmt
};

}
