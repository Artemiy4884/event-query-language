#include "loader.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace eql {

namespace {

std::vector<std::string> split_csv_row(const std::string& line) {
    std::vector<std::string> cols;
    std::string cell;
    bool in_quotes = false;

    for (char c : line) {
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == ',' && !in_quotes) {
            cols.push_back(cell);
            cell.clear();
        } else {
            cell += c;
        }
    }
    cols.push_back(cell);
    return cols;
}

std::string trim(std::string s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

Value parse_value(const std::string& raw, PrimitiveType type,
                  const std::string& col, const std::string& file, int row) {
    try {
        switch (type) {
            case PrimitiveType::U32:
            case PrimitiveType::U64:
                return static_cast<int64_t>(std::stoll(raw));
            case PrimitiveType::F32:
            case PrimitiveType::F64:
                return std::stod(raw);
            case PrimitiveType::STRING:
                return raw;
            case PrimitiveType::BOOL:
                if (raw == "true"  || raw == "1") return true;
                if (raw == "false" || raw == "0") return false;
                throw std::invalid_argument("not a bool");
        }
    } catch (...) {
        throw LoadError(file, row,
            "cannot parse column '" + col + "' value '" + raw + "'");
    }
    return {};
}

}

Channel load_csv(const std::string& file_path,
                 const std::string& channel_name,
                 const EventTypeDef& type_def,
                 const std::unordered_map<std::string, EventTypeDef>& /*all_types*/) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw LoadError(file_path, 0, "cannot open file");
    }

    // Read header
    std::string header_line;
    if (!std::getline(file, header_line)) {
        throw LoadError(file_path, 1, "empty file — no header row");
    }
    auto headers = split_csv_row(header_line);
    for (auto& h : headers) h = trim(h);

    // Map column index -> field definition
    // Fields not found in the CSV are silently skipped (they keep default 0/false/"")
    std::vector<std::pair<int, const FieldDef*>> col_map; // (col_index, field_def*)
    for (const auto& field : type_def.fields) {
        auto it = std::find(headers.begin(), headers.end(), field.name);
        if (it != headers.end()) {
            col_map.emplace_back(
                static_cast<int>(std::distance(headers.begin(), it)), &field);
        }
    }

    // Locate start_time / end_time column indices
    auto idx_of = [&](const std::string& name) -> int {
        auto it = std::find(headers.begin(), headers.end(), name);
        return it != headers.end()
               ? static_cast<int>(std::distance(headers.begin(), it))
               : -1;
    };
    int st_col = idx_of("start_time");
    int et_col = idx_of("end_time");

    if (st_col < 0) {
        throw LoadError(file_path, 1,
            "CSV must have a 'start_time' column");
    }

    Channel channel;
    channel.name = channel_name;

    std::string row_line;
    int row = 2;
    while (std::getline(file, row_line)) {
        if (trim(row_line).empty()) { ++row; continue; }

        auto cols = split_csv_row(row_line);

        if (static_cast<int>(cols.size()) <= st_col) {
            throw LoadError(file_path, row, "too few columns");
        }

        Event event;
        event.type_name = type_def.name;

        // Parse start_time
        try {
            event.start_time = std::stoll(trim(cols[st_col]));
        } catch (...) {
            throw LoadError(file_path, row,
                "invalid start_time '" + cols[st_col] + "'");
        }

        // Parse end_time (defaults to start_time for point events)
        if (et_col >= 0 && et_col < static_cast<int>(cols.size())) {
            try {
                event.end_time = std::stoll(trim(cols[et_col]));
            } catch (...) {
                throw LoadError(file_path, row,
                    "invalid end_time '" + cols[et_col] + "'");
            }
        } else {
            event.end_time = event.start_time;
        }

        // Parse remaining mapped columns into attributes
        for (const auto& [col_idx, field] : col_map) {
            if (col_idx >= static_cast<int>(cols.size())) {
                throw LoadError(file_path, row,
                    "missing column '" + field->name + "'");
            }
            std::string raw = trim(cols[col_idx]);
            event.attributes[field->name] =
                parse_value(raw, field->type, field->name, file_path, row);
        }

        channel.events.push_back(std::move(event));
        ++row;
    }

    // Ensure events are sorted by start_time ascending
    std::sort(channel.events.begin(), channel.events.end(),
        [](const Event& a, const Event& b) {
            return a.start_time < b.start_time;
        });

    return channel;
}

}
