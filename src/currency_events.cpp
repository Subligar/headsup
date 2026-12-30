#include "currency_events.h"

#include "currencies.h"

namespace headsup
{
    namespace
    {
        enum class Told : uint8_t
        {
            SealTotals,  // the five stored seals, two to a number from the first: Beastmen's low, Kindred's high, ...
            SealsTraded, // a number for each kind, in SealTotals' order: a traded kind's new total in its high 16 bits
            Total,       // the currency's total in one number
            Gain,        // what it just gained, in one number
        };
        struct EventRow
        {
            uint16_t zone, event;
            Told told;
            uint8_t number; // which holds a Total or Gain
            const char* key;
        };
        // shortcut: made by hand from Phoenix's scripts, checked by tests/test_phoenix_currency_events.py; make it in
        // the refresh if that check fails twice
        constexpr EventRow kEvents[] = {
            {246, 322, Told::SealTotals, 0, nullptr},          // Shami, Port Jeuno
            {246, 321, Told::SealsTraded, 0, nullptr},         // Shami
            {246, 352, Told::SealTotals, 0, nullptr},          // Shemo
            {246, 353, Told::SealsTraded, 0, nullptr},         // Shemo
            {246, 310, Told::Total, 7, "ancient_beastcoins"},  // Sagheera
            {246, 311, Told::Total, 7, "ancient_beastcoins"},  // Sagheera
            // A guild NPC's event tells its own guild's points, whichever guild you are contracted to.
            {235, 340, Told::Total, 0, "guild_goldsmithing"},  // Ellard, Bastok Markets
            {235, 341, Told::Gain, 0, "guild_goldsmithing"},
            {234, 206, Told::Total, 0, "guild_alchemy"},       // Hemewmew, Bastok Mines
            {234, 207, Told::Gain, 0, "guild_alchemy"},
            {237, 800, Told::Total, 0, "guild_smithing"},      // Lorena, Metalworks
            {237, 801, Told::Gain, 0, "guild_smithing"},
            {231, 731, Told::Total, 0, "guild_woodworking"},   // Andreas, Northern San d'Oria
            {231, 732, Told::Gain, 0, "guild_woodworking"},
            {231, 729, Told::Total, 0, "guild_smithing"},      // Macuillie, Northern San d'Oria
            {231, 730, Told::Gain, 0, "guild_smithing"},
            {230, 690, Told::Total, 0, "guild_leathercraft"},  // Alivatand, Southern San d'Oria
            {230, 691, Told::Gain, 0, "guild_leathercraft"},
            {240, 10020, Told::Total, 0, "guild_fishing"},     // Fennella, Port Windurst
            {240, 10021, Told::Gain, 0, "guild_fishing"},
            {238, 10024, Told::Total, 0, "guild_cooking"},     // Qhum Knaidjn, Windurst Waters
            {238, 10025, Told::Gain, 0, "guild_cooking"},
            {241, 10024, Told::Total, 0, "guild_clothcraft"},  // Hauh Colphioh, Windurst Woods
            {241, 10025, Told::Gain, 0, "guild_clothcraft"},
            {241, 10022, Told::Total, 0, "guild_bonecraft"},   // Samigo-Pormigo, Windurst Woods
            {241, 10023, Told::Gain, 0, "guild_bonecraft"},
        };
        struct AssaultRow
        {
            uint16_t zone, message;
            const char* key;
        };
        // Each assault zone's ASSAULT_POINTS_OBTAINED (IDs.lua), checked by the same test.
        constexpr AssaultRow kAssaults[] = {
            {69, 7532, "assault_leujaoam"},
            {66, 7532, "assault_mamool"},
            {63, 7431, "assault_lebros"},
            {56, 7532, "assault_periqia"},
            {55, 7532, "assault_ilrusi"},
        };
        constexpr const char* kSealKeys[] = {"beastmen_seals", "kindred_seals", "kindred_crests", "high_kindred_crests",
            "sacred_kindred_crests"};
        constexpr unsigned kHalfBits = 16;
        constexpr uint32_t kHalfMask = 0xFFFF;
    }

    std::vector<CurrencyNews> CurrencyNewsOf(uint16_t zone, uint16_t event, const std::array<int32_t, 8>& numbers)
    {
        std::vector<CurrencyNews> news;
        for (const EventRow& row : kEvents)
        {
            if (row.zone != zone || row.event != event) continue;
            const auto at = [&](size_t i) { return static_cast<uint32_t>(numbers[i]); };
            for (size_t i = 0; i < std::size(kSealKeys); ++i)
            {
                const int seal = *CurrencyOfKey(kSealKeys[i]);
                if (row.told == Told::SealTotals) news.push_back({seal, (at(i / 2) >> (i % 2 * kHalfBits)) & kHalfMask});
                if (row.told == Told::SealsTraded && at(i) != 0) news.push_back({seal, at(i) >> kHalfBits});
            }
            if (row.told == Told::Total || row.told == Told::Gain)
                news.push_back({*CurrencyOfKey(row.key), at(row.number), row.told == Told::Gain});
        }
        return news;
    }

    std::optional<int> AssaultGain(uint16_t zone, uint16_t message)
    {
        for (const AssaultRow& row : kAssaults)
            if (row.zone == zone && row.message == message) return CurrencyOfKey(row.key);
        return std::nullopt;
    }

    std::optional<int> AssaultZone(uint16_t zone)
    {
        for (const AssaultRow& row : kAssaults)
            if (row.zone == zone) return CurrencyOfKey(row.key);
        return std::nullopt;
    }
}
