#pragma once

#include "common/types.hpp"

#include <stdexcept>
#include <string>
#include <unordered_map>

namespace eql {

class LoadError : public std::runtime_error {
public:
    LoadError(const std::string& file, int row, const std::string& msg)
        : std::runtime_error("Load error in '" + file + "' row " +
                             std::to_string(row) + ": " + msg) {}
};

Channel load_csv(const std::string& file_path,
                 const std::string& channel_name,
                 const EventTypeDef& type_def,
                 const std::unordered_map<std::string, EventTypeDef>& all_types);

}
