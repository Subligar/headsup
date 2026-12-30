#pragma once

#include "bar_statuses.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace test
{
    // A status's first id in the game's list by its name, as Sleep is 2 and not Sleep II's 19.
    inline uint16_t StatusIdNamed(std::string_view name)
    {
        const auto records = headsup::StatusRecords();
        const auto found   = std::ranges::find(records, name, [](const headsup::StatusRecord& s) { return std::string_view(s.name); });
        if (found == records.end()) throw std::invalid_argument("no status named " + std::string(name));
        return found->id;
    }
}
