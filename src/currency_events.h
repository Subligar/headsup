#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace headsup
{
    // What an NPC's event says of one of your currencies: its total, or what you just gained.
    struct CurrencyNews
    {
        int currency    = 0; // kCurrencyTable's place
        uint32_t amount = 0;
        bool gain       = false;
        bool operator==(const CurrencyNews&) const = default;
    };
    // The currencies an event (s2c 0x034) in this zone tells of: stored seals at Shami and Shemo, Ancient Beastcoins at
    // Sagheera, a guild's points at its point NPC. Nothing for any other event, or the same event in another zone.
    std::vector<CurrencyNews> CurrencyNewsOf(uint16_t zone, uint16_t event, const std::array<int32_t, 8>& numbers);

    // The assault points an assault zone's "You gain N Assault points!" (s2c 0x02A) is for; none for any other
    // message or zone.
    std::optional<int> AssaultGain(uint16_t zone, uint16_t message);
    // The assault points an assault zone's entry adds to; none for any other zone.
    std::optional<int> AssaultZone(uint16_t zone);
}
