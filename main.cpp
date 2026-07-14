#include "data/loader.hpp"
#include "engine/engine.hpp"
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "semantic/analyzer.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

std::string read_file(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) throw std::runtime_error("Cannot open file: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void print_incident(const eql::Incident& inc, size_t index) {
    std::cout << "Incident #" << index + 1
              << "  [" << inc.start_time() << " .. " << inc.end_time() << "]\n";
    for (const eql::Event* e : inc.events) {
        std::cout << "  event type=" << e->type_name
                  << " start=" << e->start_time
                  << " end="   << e->end_time;
        for (const auto& [k, v] : e->attributes) {
            std::cout << " " << k << "=";
            std::visit([](auto&& x) { std::cout << x; }, v);
        }
        std::cout << "\n";
    }
}

}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: eql <query_file.eql> [--quiet]\n";
        return 1;
    }
    const bool quiet = argc >= 3 && std::string(argv[2]) == "--quiet";

    try {
        // 1. Read and lex the query source
        std::string source = read_file(argv[1]);
        eql::Lexer  lexer(std::move(source));
        auto        tokens = lexer.tokenize();

        // 2. Parse into AST
        eql::Parser parser(std::move(tokens));
        eql::Program program = parser.parse();

        // 3. Semantic analysis — produces validated type/pattern registry
        eql::Analyzer  analyzer;
        eql::SemanticContext ctx = analyzer.analyze(program);

        // 4. Execute LOAD statements
        std::unordered_map<std::string, eql::Channel> channels;
        for (const auto& stmt_node : program.statements) {
            if (auto* load = dynamic_cast<const eql::LoadStmt*>(stmt_node.get())) {
                // Find the event type matching this channel's data.
                // The event type must have been used in a pattern that binds this alias,
                // but for loading we infer the type from the first pattern that references it.
                // As a convenience, we just try to load with the first declared event type
                // that has matching CSV headers.
                if (ctx.event_types.empty()) {
                    throw std::runtime_error(
                        "No event types declared — cannot load '" + load->file_path + "'");
                }
                // Use the first event type declared (can be extended to per-channel type hints)
                const eql::EventTypeDef& type_def = ctx.event_types.begin()->second;
                if (!quiet) {
                    std::cout << "Loading channel '" << load->alias
                              << "' from '" << load->file_path << "' ...\n";
                }
                channels[load->alias] = eql::load_csv(
                    load->file_path, load->alias, type_def, ctx.event_types);
                if (!quiet) {
                    std::cout << "  Loaded " << channels[load->alias].events.size()
                              << " events.\n";
                }
            }
        }

        // 5. Execute FIND statements
        eql::Engine engine(ctx, channels);
        for (const auto& stmt_node : program.statements) {
            if (auto* find = dynamic_cast<const eql::FindStmt*>(stmt_node.get())) {
                if (!quiet) {
                    std::cout << "\nFIND " << find->pattern_name
                              << " [" << find->from_time << " .. " << find->to_time << "]\n";
                }
                auto incidents = engine.find(*find);
                if (quiet) {
                    std::cout << incidents.size() << "\n";
                } else if (incidents.empty()) {
                    std::cout << "  No incidents found.\n";
                } else {
                    std::cout << "  " << incidents.size() << " incident(s) found:\n";
                    for (size_t i = 0; i < incidents.size(); ++i) {
                        print_incident(incidents[i], i);
                    }
                }
            }
        }

    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
