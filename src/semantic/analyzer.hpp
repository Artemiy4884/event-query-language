#pragma once

#include "common/types.hpp"
#include "parser/ast.hpp"

#include <stdexcept>
#include <string>
#include <unordered_map>

namespace eql {

class SemanticError : public std::runtime_error {
public:
    SemanticError(int line, const std::string& msg)
        : std::runtime_error("Semantic error at line " + std::to_string(line) + ": " + msg) {}
};

// Validated, indexed knowledge about declared types, functions, and patterns.
struct SemanticContext {
    std::unordered_map<std::string, EventTypeDef>  event_types;   // name -> def
    std::unordered_map<std::string, FunctionDecl*> functions;     // name -> decl
    std::unordered_map<std::string, PatternDecl*>  patterns;      // name -> decl
};

// Validates the AST and builds a SemanticContext.
// Throws SemanticError on the first violation found.
class Analyzer {
public:
    SemanticContext analyze(const Program& program);

private:
    SemanticContext ctx_;

    void check_event_decl   (const EventDecl&    decl);
    void check_function_decl(FunctionDecl&        decl);
    void check_pattern_decl (PatternDecl&         decl);
    void check_rule         (const RuleDecl&      rule,
                             const PatternDecl&   pattern);
    void check_expr         (const AstNode&       node,
                             const PatternDecl&   pattern);
    void check_channel_attr (const ChannelAttrExpr& expr,
                             const PatternDecl&   pattern);

    // Type-family classification used to catch comparisons between
    // incompatible operand kinds (e.g. a string field compared with a
    // numeric literal) at analysis time, before any data is loaded.
    enum class TypeFamily { Numeric, String, Bool };
    TypeFamily  resolve_type_family(const AstNode& expr);
    const char* type_family_name(TypeFamily family);
};

}
