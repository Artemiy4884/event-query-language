#pragma once

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace eql {

// ---------------------------------------------------------------------------
// Primitive value type — covers all field types in event declarations
// ---------------------------------------------------------------------------
using Value = std::variant<int64_t, double, std::string, bool>;

enum class PrimitiveType { U32, U64, F32, F64, STRING, BOOL };

// ---------------------------------------------------------------------------
// Schema definitions (produced by the semantic pass)
// ---------------------------------------------------------------------------
struct FieldDef {
    std::string name;
    PrimitiveType type;
};

struct EventTypeDef {
    std::string name;
    std::vector<FieldDef> fields;
};

// ---------------------------------------------------------------------------
// Runtime data model
// ---------------------------------------------------------------------------

// One event on a channel (start_time == end_time for point events)
struct Event {
    int64_t start_time{0};
    int64_t end_time{0};
    std::string type_name;
    std::unordered_map<std::string, Value> attributes;
};

// A named, time-ordered sequence of events
struct Channel {
    std::string name;
    std::vector<Event> events; // sorted by start_time ascending
};

// A matched incident: the set of events that collectively satisfied a pattern
struct Incident {
    std::vector<const Event*> events;

    int64_t start_time() const { return events.empty() ? 0 : events.front()->start_time; }
    int64_t end_time()   const { return events.empty() ? 0 : events.back()->end_time;    }
};

}
