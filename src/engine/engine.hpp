#pragma once

#include "common/types.hpp"
#include "parser/ast.hpp"
#include "semantic/analyzer.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace eql {

// Evaluates a FIND statement against the loaded channels and returns every
// incident (set of events) that satisfies all rules of the pattern.
class Engine {
public:
    Engine(const SemanticContext& ctx,
           const std::unordered_map<std::string, Channel>& channels);

    std::vector<Incident> find(const FindStmt& stmt) const;

private:
    const SemanticContext&                           ctx_;
    const std::unordered_map<std::string, Channel>& channels_;

    // Evaluate one rule against a set of channel views (param -> filtered events).
    // Returns all possible event tuples (one per Seq step) that satisfy the rule.
    using EventTuple = std::vector<const Event*>;
    using ChannelView = std::unordered_map<std::string, std::vector<const Event*>>;

    std::vector<EventTuple> match_rule(
        const RuleDecl&    rule,
        const PatternDecl& pattern,
        const ChannelView& view) const;

    std::vector<EventTuple> match_seq(
        const SeqExpr&     seq,
        const PatternDecl& pattern,
        const ChannelView& view) const;

    // Recursive backtracking for one step
    void match_seq_step(
        const std::vector<NodePtr>& steps,
        size_t                      step_idx,
        int64_t                     after_time,
        int64_t                     max_span,
        const PatternDecl&          pattern,
        const ChannelView&          view,
        EventTuple&                 current,
        std::vector<EventTuple>&    results) const;

    // Returns events from view that satisfy the step's condition and start > after_time
    std::vector<const Event*> candidates_for_step(
        const AstNode&     step_cond,
        const PatternDecl& pattern,
        const ChannelView& view,
        int64_t            after_time) const;

    // Evaluate a condition expression against a single event (bound to one channel param)
    bool eval_condition(const AstNode& node,
                        const std::string& bound_param,
                        const Event& event) const;

    // Evaluate a condition where multiple channel params might be referenced;
    // binding maps param -> event for this step
    bool eval_multi(const AstNode& node,
                    const std::unordered_map<std::string, const Event*>& binding) const;

    Value eval_value(const AstNode& node,
                     const std::unordered_map<std::string, const Event*>& binding) const;

    // Extract which (channel_param, event_type) pairs a step expression references
    void collect_channel_refs(
        const AstNode&                                   node,
        std::vector<std::pair<std::string, std::string>>& out) const;
};

}
