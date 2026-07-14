#include "engine.hpp"

#include <algorithm>
#include <functional>
#include <stdexcept>

namespace eql {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Engine::Engine(const SemanticContext& ctx,
               const std::unordered_map<std::string, Channel>& channels)
    : ctx_(ctx), channels_(channels) {}

// ---------------------------------------------------------------------------
// Public entry point
// ---------------------------------------------------------------------------

std::vector<Incident> Engine::find(const FindStmt& stmt) const {
    // Resolve pattern
    auto pat_it = ctx_.patterns.find(stmt.pattern_name);
    if (pat_it == ctx_.patterns.end()) {
        throw std::runtime_error("Unknown pattern: " + stmt.pattern_name);
    }
    const PatternDecl& pattern = *pat_it->second;

    // Build param -> channel_name mapping from the statement bindings
    std::unordered_map<std::string, std::string> param_to_channel;
    for (const auto& b : stmt.bindings) {
        param_to_channel[b.param] = b.channel;
    }

    // Validate all params are bound
    for (const auto& p : pattern.params) {
        if (!param_to_channel.count(p)) {
            throw std::runtime_error(
                "Pattern '" + pattern.name +
                "' parameter '" + p + "' not bound in FIND statement");
        }
    }

    // Build channel views: filter events to [from, to] time window
    ChannelView view;
    for (const auto& p : pattern.params) {
        const std::string& ch_name = param_to_channel[p];
        auto ch_it = channels_.find(ch_name);
        if (ch_it == channels_.end()) {
            throw std::runtime_error("Channel '" + ch_name + "' not loaded");
        }
        std::vector<const Event*> filtered;
        for (const auto& ev : ch_it->second.events) {
            if (ev.start_time >= stmt.from_time && ev.start_time <= stmt.to_time) {
                filtered.push_back(&ev);
            }
        }
        view[p] = std::move(filtered);
    }

    // Match each rule, collect all tuples per rule
    std::vector<std::vector<EventTuple>> per_rule_matches;
    per_rule_matches.reserve(pattern.rules.size());
    for (const auto& rule : pattern.rules) {
        per_rule_matches.push_back(match_rule(*rule, pattern, view));
        if (per_rule_matches.back().empty()) return {}; // AND semantics: one failing rule = no incidents
    }

    // Build incidents: cross-product of rule matches, merge event sets
    // Each combination = one candidate incident (deduplicate events)
    std::vector<Incident> incidents;

    // Recursive lambda to iterate cross-product
    std::vector<size_t> indices(per_rule_matches.size(), 0);
    auto advance_indices = [&]() -> bool {
        for (int i = static_cast<int>(indices.size()) - 1; i >= 0; --i) {
            ++indices[i];
            if (indices[i] < per_rule_matches[i].size()) return true;
            indices[i] = 0;
        }
        return false;
    };

    do {
        // Collect unique events from all matched tuples for this combination
        std::vector<const Event*> event_set;
        for (size_t r = 0; r < per_rule_matches.size(); ++r) {
            for (const Event* e : per_rule_matches[r][indices[r]]) {
                if (std::find(event_set.begin(), event_set.end(), e) == event_set.end()) {
                    event_set.push_back(e);
                }
            }
        }
        std::sort(event_set.begin(), event_set.end(),
            [](const Event* a, const Event* b) {
                return a->start_time < b->start_time;
            });
        incidents.push_back(Incident{std::move(event_set)});
    } while (advance_indices());

    return incidents;
}

// ---------------------------------------------------------------------------
// Rule matching
// ---------------------------------------------------------------------------

std::vector<Engine::EventTuple> Engine::match_rule(
        const RuleDecl&    rule,
        const PatternDecl& pattern,
        const ChannelView& view) const {

    if (auto* seq = dynamic_cast<const SeqExpr*>(rule.body.get())) {
        return match_seq(*seq, pattern, view);
    }

    // Non-Seq rule: single condition — collect all satisfying events as single-element tuples
    std::vector<EventTuple> results;
    auto cands = candidates_for_step(*rule.body, pattern, view, INT64_MIN / 2);
    for (const Event* e : cands) {
        results.push_back({e});
    }
    return results;
}

std::vector<Engine::EventTuple> Engine::match_seq(
        const SeqExpr&     seq,
        const PatternDecl& pattern,
        const ChannelView& view) const {

    std::vector<EventTuple> results;
    EventTuple current;
    match_seq_step(seq.steps, 0, INT64_MIN / 2, seq.max_span,
                   pattern, view, current, results);
    return results;
}

void Engine::match_seq_step(
        const std::vector<NodePtr>& steps,
        size_t                      step_idx,
        int64_t                     after_time,
        int64_t                     max_span,
        const PatternDecl&          pattern,
        const ChannelView&          view,
        EventTuple&                 current,
        std::vector<EventTuple>&    results) const {

    if (step_idx == steps.size()) {
        // Enforce WITHIN constraint: span from first to last event
        if (max_span >= 0 && current.size() > 1) {
            int64_t span = current.back()->start_time - current.front()->start_time;
            if (span > max_span) return;
        }
        results.push_back(current);
        return;
    }

    const AstNode& step_cond = *steps[step_idx];
    auto cands = candidates_for_step(step_cond, pattern, view, after_time);

    for (const Event* e : cands) {
        // Prune early: if already over budget, no need to recurse deeper
        if (max_span >= 0 && !current.empty()) {
            int64_t span_so_far = e->start_time - current.front()->start_time;
            if (span_so_far > max_span) break; // cands are time-ordered, so we can stop
        }
        current.push_back(e);
        match_seq_step(steps, step_idx + 1, e->start_time, max_span,
                       pattern, view, current, results);
        current.pop_back();
    }
}

// ---------------------------------------------------------------------------
// Candidate selection for a step
// ---------------------------------------------------------------------------

std::vector<const Event*> Engine::candidates_for_step(
        const AstNode&     step_cond,
        const PatternDecl& /*pattern*/,
        const ChannelView& view,
        int64_t            after_time) const {

    // Collect which (channel_param, event_type) pairs this step references
    std::vector<std::pair<std::string, std::string>> refs;
    collect_channel_refs(step_cond, refs);

    // Deduplicate
    std::sort(refs.begin(), refs.end());
    refs.erase(std::unique(refs.begin(), refs.end()), refs.end());

    if (refs.empty()) return {};

    if (refs.size() == 1) {
        // Simple case: one channel reference — evaluate each event individually
        const std::string& param     = refs[0].first;
        const std::string& type_name = refs[0].second;

        auto it = view.find(param);
        if (it == view.end()) return {};

        std::vector<const Event*> result;
        for (const Event* e : it->second) {
            if (e->start_time <= after_time) continue;
            if (e->type_name != type_name) continue;
            if (eval_condition(step_cond, param, *e)) {
                result.push_back(e);
            }
        }
        return result;
    }

    // Multi-channel step: build cartesian product of events, filter by condition
    // The representative time is the max start_time of the event group.
    // We return one representative event (the latest) per satisfying combination.
    std::vector<std::vector<const Event*>> per_param;
    for (const auto& [param, type_name] : refs) {
        auto it = view.find(param);
        if (it == view.end()) { per_param.push_back({}); continue; }
        std::vector<const Event*> filtered;
        for (const Event* e : it->second) {
            if (e->start_time > after_time && e->type_name == type_name)
                filtered.push_back(e);
        }
        per_param.push_back(std::move(filtered));
    }

    // Recursive cross-product evaluation
    std::vector<const Event*> result;
    std::unordered_map<std::string, const Event*> binding;

    std::function<void(size_t)> recurse = [&](size_t idx) {
        if (idx == refs.size()) {
            if (eval_multi(step_cond, binding)) {
                // Return the latest event as the "representative" for ordering
                const Event* latest = nullptr;
                for (const auto& [_, e] : binding) {
                    if (!latest || e->start_time > latest->start_time) latest = e;
                }
                if (latest) result.push_back(latest);
            }
            return;
        }
        const std::string& param = refs[idx].first;
        for (const Event* e : per_param[idx]) {
            binding[param] = e;
            recurse(idx + 1);
        }
    };
    recurse(0);
    return result;
}

// ---------------------------------------------------------------------------
// Condition evaluation
// ---------------------------------------------------------------------------

bool Engine::eval_condition(const AstNode& node,
                             const std::string& bound_param,
                             const Event& event) const {
    std::unordered_map<std::string, const Event*> binding{{bound_param, &event}};
    return eval_multi(node, binding);
}

bool Engine::eval_multi(
        const AstNode& node,
        const std::unordered_map<std::string, const Event*>& binding) const {

    if (auto* bin = dynamic_cast<const BinaryExpr*>(&node)) {
        if (bin->op == "and") {
            return eval_multi(*bin->left, binding) && eval_multi(*bin->right, binding);
        }
        if (bin->op == "or") {
            return eval_multi(*bin->left, binding) || eval_multi(*bin->right, binding);
        }

        // Relational operator
        Value lv = eval_value(*bin->left,  binding);
        Value rv = eval_value(*bin->right, binding);

        auto cmp = [](const Value& a, const Value& b,
                      const std::string& op) -> bool {
            // Both numeric
            auto to_double = [](const Value& v) -> double {
                return std::visit([](auto&& x) -> double {
                    using T = std::decay_t<decltype(x)>;
                    if constexpr (std::is_arithmetic_v<T>) return static_cast<double>(x);
                    return std::numeric_limits<double>::quiet_NaN();
                }, v);
            };

            if (std::holds_alternative<std::string>(a) &&
                std::holds_alternative<std::string>(b)) {
                const auto& sa = std::get<std::string>(a);
                const auto& sb = std::get<std::string>(b);
                if (op == "==")  return sa == sb;
                if (op == "!=")  return sa != sb;
                if (op == "<")   return sa <  sb;
                if (op == ">")   return sa >  sb;
                if (op == "<=")  return sa <= sb;
                if (op == ">=")  return sa >= sb;
            }

            double da = to_double(a), db = to_double(b);
            if (op == "<")  return da <  db;
            if (op == ">")  return da >  db;
            if (op == "<=") return da <= db;
            if (op == ">=") return da >= db;
            if (op == "==") return da == db;
            if (op == "!=") return da != db;
            return false;
        };

        return cmp(lv, rv, bin->op);
    }

    if (auto* un = dynamic_cast<const UnaryExpr*>(&node)) {
        return !eval_multi(*un->operand, binding);
    }

    // A bare primary used as a condition (truthy check)
    Value v = eval_value(node, binding);
    return std::visit([](auto&& x) -> bool {
        using T = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<T, bool>)        return x;
        if constexpr (std::is_arithmetic_v<T>)        return x != T{};
        if constexpr (std::is_same_v<T, std::string>) return !x.empty();
        return false;
    }, v);
}

Value Engine::eval_value(
        const AstNode& node,
        const std::unordered_map<std::string, const Event*>& binding) const {

    if (auto* ca = dynamic_cast<const ChannelAttrExpr*>(&node)) {
        auto it = binding.find(ca->channel_param);
        if (it == binding.end()) {
            throw std::runtime_error(
                "Channel param '" + ca->channel_param + "' not bound");
        }
        const Event& ev = *it->second;
        if (ca->attribute == "start_time") return static_cast<int64_t>(ev.start_time);
        if (ca->attribute == "end_time")   return static_cast<int64_t>(ev.end_time);
        auto attr_it = ev.attributes.find(ca->attribute);
        if (attr_it == ev.attributes.end()) {
            throw std::runtime_error(
                "Attribute '" + ca->attribute + "' not found on event");
        }
        return attr_it->second;
    }

    if (auto* n = dynamic_cast<const IntLiteralExpr*>(&node))    return n->value;
    if (auto* n = dynamic_cast<const FloatLiteralExpr*>(&node))  return n->value;
    if (auto* n = dynamic_cast<const StringLiteralExpr*>(&node)) return n->value;
    if (auto* n = dynamic_cast<const BoolLiteralExpr*>(&node))   return n->value;

    throw std::runtime_error("Cannot evaluate node as value");
}

// ---------------------------------------------------------------------------
// Channel reference collection
// ---------------------------------------------------------------------------

void Engine::collect_channel_refs(
        const AstNode& node,
        std::vector<std::pair<std::string, std::string>>& out) const {

    if (auto* ca = dynamic_cast<const ChannelAttrExpr*>(&node)) {
        out.emplace_back(ca->channel_param, ca->event_type);
    } else if (auto* bin = dynamic_cast<const BinaryExpr*>(&node)) {
        collect_channel_refs(*bin->left,  out);
        collect_channel_refs(*bin->right, out);
    } else if (auto* un = dynamic_cast<const UnaryExpr*>(&node)) {
        collect_channel_refs(*un->operand, out);
    }
}

}
