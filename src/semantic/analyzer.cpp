#include "analyzer.hpp"

#include <algorithm>

namespace eql {

SemanticContext Analyzer::analyze(const Program& program) {
    // First pass: register all declared names so forward references work
    for (const auto& node : program.declarations) {
        if (auto* e = dynamic_cast<const EventDecl*>(node.get())) {
            check_event_decl(*e);
        }
    }
    for (const auto& node : program.declarations) {
        if (auto* f = dynamic_cast<FunctionDecl*>(node.get())) {
            check_function_decl(*f);
        }
    }
    for (const auto& node : program.declarations) {
        if (auto* p = dynamic_cast<PatternDecl*>(node.get())) {
            check_pattern_decl(*p);
        }
    }

    // Validate FIND statements reference known patterns
    for (const auto& node : program.statements) {
        if (auto* f = dynamic_cast<const FindStmt*>(node.get())) {
            if (ctx_.patterns.find(f->pattern_name) == ctx_.patterns.end()) {
                throw SemanticError(f->line,
                    "unknown pattern '" + f->pattern_name + "'");
            }
            if (f->from_time >= f->to_time) {
                throw SemanticError(f->line,
                    "time window FROM must be less than TO");
            }
        }
    }

    return ctx_;
}

void Analyzer::check_event_decl(const EventDecl& decl) {
    if (ctx_.event_types.count(decl.name)) {
        throw SemanticError(decl.line,
            "duplicate event type '" + decl.name + "'");
    }

    EventTypeDef def;
    def.name = decl.name;
    for (const auto& f : decl.fields) {
        auto dup = std::find_if(def.fields.begin(), def.fields.end(),
            [&](const FieldDef& fd) { return fd.name == f.name; });
        if (dup != def.fields.end()) {
            throw SemanticError(f.line,
                "duplicate field '" + f.name + "' in event '" + decl.name + "'");
        }
        def.fields.push_back({f.name, f.type});
    }

    // start_time and end_time are required
    auto has = [&](const std::string& name) {
        return std::any_of(def.fields.begin(), def.fields.end(),
            [&](const FieldDef& fd) { return fd.name == name; });
    };
    if (!has("start_time")) {
        throw SemanticError(decl.line,
            "event '" + decl.name + "' must declare a 'start_time' field");
    }
    if (!has("end_time")) {
        throw SemanticError(decl.line,
            "event '" + decl.name + "' must declare an 'end_time' field");
    }

    ctx_.event_types[decl.name] = std::move(def);
}

void Analyzer::check_function_decl(FunctionDecl& decl) {
    if (ctx_.functions.count(decl.name)) {
        throw SemanticError(decl.line,
            "duplicate function '" + decl.name + "'");
    }
    if (!ctx_.event_types.count(decl.return_type)) {
        throw SemanticError(decl.line,
            "function '" + decl.name + "' returns unknown type '"
            + decl.return_type + "'");
    }
    ctx_.functions[decl.name] = &decl;
}

void Analyzer::check_pattern_decl(PatternDecl& decl) {
    if (ctx_.patterns.count(decl.name)) {
        throw SemanticError(decl.line,
            "duplicate pattern '" + decl.name + "'");
    }

    // Parameter names must be unique
    for (size_t i = 0; i < decl.params.size(); ++i) {
        for (size_t j = i + 1; j < decl.params.size(); ++j) {
            if (decl.params[i] == decl.params[j]) {
                throw SemanticError(decl.line,
                    "duplicate channel parameter '" + decl.params[i]
                    + "' in pattern '" + decl.name + "'");
            }
        }
    }

    for (const auto& rule : decl.rules) {
        check_rule(*rule, decl);
    }

    ctx_.patterns[decl.name] = &decl;
}

void Analyzer::check_rule(const RuleDecl& rule, const PatternDecl& pattern) {
    if (auto* seq = dynamic_cast<const SeqExpr*>(rule.body.get())) {
        if (seq->steps.empty()) {
            throw SemanticError(seq->line,
                "Seq in rule '" + rule.name + "' must have at least one step");
        }
        for (const auto& step : seq->steps) {
            check_expr(*step, pattern);
        }
    } else {
        check_expr(*rule.body, pattern);
    }
}

namespace {
bool is_relational_op(const std::string& op) {
    return op == "<" || op == ">" || op == "<=" || op == ">=" || op == "==" || op == "!=";
}
}

void Analyzer::check_expr(const AstNode& node, const PatternDecl& pattern) {
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&node)) {
        check_expr(*bin->left,  pattern);
        check_expr(*bin->right, pattern);
        if (is_relational_op(bin->op)) {
            TypeFamily lhs = resolve_type_family(*bin->left);
            TypeFamily rhs = resolve_type_family(*bin->right);
            if (lhs != rhs) {
                throw SemanticError(bin->line,
                    std::string("type mismatch: cannot compare ") + type_family_name(lhs)
                    + " with " + type_family_name(rhs) + " using '" + bin->op + "'");
            }
        }
    } else if (auto* un = dynamic_cast<const UnaryExpr*>(&node)) {
        check_expr(*un->operand, pattern);
    } else if (auto* ca = dynamic_cast<const ChannelAttrExpr*>(&node)) {
        check_channel_attr(*ca, pattern);
    }
}

Analyzer::TypeFamily Analyzer::resolve_type_family(const AstNode& expr) {
    if (dynamic_cast<const IntLiteralExpr*>(&expr))    return TypeFamily::Numeric;
    if (dynamic_cast<const FloatLiteralExpr*>(&expr))  return TypeFamily::Numeric;
    if (dynamic_cast<const StringLiteralExpr*>(&expr)) return TypeFamily::String;
    if (dynamic_cast<const BoolLiteralExpr*>(&expr))   return TypeFamily::Bool;

    if (auto* ca = dynamic_cast<const ChannelAttrExpr*>(&expr)) {
        // Name resolution for this channel_attr is validated separately by
        // check_channel_attr; here it is assumed to already be well-formed.
        auto type_it = ctx_.event_types.find(ca->event_type);
        if (type_it != ctx_.event_types.end()) {
            const auto& fields = type_it->second.fields;
            auto field_it = std::find_if(fields.begin(), fields.end(),
                [&](const FieldDef& f) { return f.name == ca->attribute; });
            if (field_it != fields.end()) {
                switch (field_it->type) {
                    case PrimitiveType::U32:
                    case PrimitiveType::U64:
                    case PrimitiveType::F32:
                    case PrimitiveType::F64:  return TypeFamily::Numeric;
                    case PrimitiveType::STRING: return TypeFamily::String;
                    case PrimitiveType::BOOL:   return TypeFamily::Bool;
                }
            }
        }
        // Unknown type/field already reported by check_channel_attr; default
        // to Numeric here so a single bad reference doesn't also cascade
        // into a spurious second type-mismatch error.
        return TypeFamily::Numeric;
    }

    // Nested comparisons (e.g. the result of a previous relational
    // expression) are only reachable through 'and'/'or', which are boolean.
    return TypeFamily::Bool;
}

const char* Analyzer::type_family_name(TypeFamily family) {
    switch (family) {
        case TypeFamily::Numeric: return "a numeric field";
        case TypeFamily::String:  return "a string field";
        case TypeFamily::Bool:    return "a bool field";
    }
    return "unknown";
}

void Analyzer::check_channel_attr(const ChannelAttrExpr& expr,
                                   const PatternDecl& pattern) {
    // Channel parameter must be declared in the pattern
    auto param_it = std::find(pattern.params.begin(), pattern.params.end(),
                              expr.channel_param);
    if (param_it == pattern.params.end()) {
        throw SemanticError(expr.line,
            "unknown channel parameter '" + expr.channel_param
            + "' in pattern '" + pattern.name + "'");
    }

    // Event type must be declared
    auto type_it = ctx_.event_types.find(expr.event_type);
    if (type_it == ctx_.event_types.end()) {
        throw SemanticError(expr.line,
            "unknown event type '" + expr.event_type + "'");
    }

    // Attribute must exist on the event type
    const auto& fields = type_it->second.fields;
    auto field_it = std::find_if(fields.begin(), fields.end(),
        [&](const FieldDef& f) { return f.name == expr.attribute; });
    if (field_it == fields.end()) {
        throw SemanticError(expr.line,
            "event type '" + expr.event_type + "' has no field '"
            + expr.attribute + "'");
    }
}

}
