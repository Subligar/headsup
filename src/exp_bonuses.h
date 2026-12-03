#pragma once

#include "bar_statuses.h"
#include "exp.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace headsup
{
    // An action packet (0x028) as Phoenix fills it: an item's use (CCharEntity::OnItemFinish) names the item as its
    // action; Corsair's Roll (abilities.sql, which Double-Up's action takes back) gives each member it reaches a result
    // whose value is the roll's total. Phoenix's msg.lua names the messages.
    constexpr uint32_t kItemFinishCategory = 5, kAbilityFinishCategory = 6, kCorsairsRollAbility = 114;
    constexpr uint16_t kRollMainMessage = 420, kRollSubMessage = 421, kDoubleUpMessage = 424, kBustMessage = 426,
                       kBustSubMessage = 427;
    struct BonusAction
    {
        enum class Kind : uint8_t
        {
            ItemUsed, // you used an item
            Rolled,   // a Corsair's Roll reached you
            Bust,     // your own Double-Up went bust
            RollLost, // another's bust took their roll off you
        } kind;
        uint32_t actor = 0;
        uint16_t item  = 0; // ItemUsed
        int total      = 0; // Rolled
    };
    // What a 0x028 means for your EXP bonuses; nothing for any other action.
    std::optional<BonusAction> ParseBonusAction(const uint8_t* data, uint32_t size, uint32_t you);

    struct DedicationItem
    {
        uint16_t item;
        int power;
        uint32_t cap, seconds;
    };
    // Phoenix's scripts/items/*.lua (addItemExpEffect with Dedication), with modules/phoenix/lua/items/era_items.lua
    // over the first four. shortcut: copied by hand; read them from the checkout in refresh.sh if Phoenix changes them.
    constexpr DedicationItem kDedicationItems[] = {
        {15761, 75, 500, 5400},     // Chariot Band (era_items)
        {15762, 50, 1000, 10800},   // Empress Band (era_items)
        {15763, 50, 2000, 12600},   // Emperor Band (era_items)
        {15793, 100, 3000, 43200},  // Anniversary Ring (era_items)
        {14671, 150, 30000, 43200}, // Allied Ring
        {26164, 150, 30000, 43200}, // Caliber Ring
        {27556, 150, 30000, 43200}, // Echad Ring
        {15198, 150, 30000, 43200}, // Sprout Beret
        {28569, 75, 30000, 43200},  // Expertise Ring
        {28568, 50, 30000, 43200},  // Resolution Ring
        {15840, 100, 30000, 86400}, // Kupofried's Ring
        {10796, 100, 10000, 43200}, // Decennial Ring
        {11666, 100, 9000, 43200},  // Novennial Ring
        {28528, 100, 11111, 43200}, // Undecennial Ring
        {28562, 100, 12000, 43200}, // Duodecennial Ring
    };
    const DedicationItem* DedicationItemOf(uint16_t item);

    // Corsair's Roll in corsair.lua's rollData: its power by total, 1 to 11; a bust's; what each Phantom Roll+ adds.
    constexpr int kRollPowers[] = {10, 11, 11, 12, 20, 13, 15, 16, 8, 17, 24};
    constexpr int kRollBustPower = 6, kRollPhantomBase = 2, kRollBust = 12;
    // shortcut: the three items item_mods.sql gives PHANTOM_ROLL (881), all past level 75, by hand.
    constexpr GearPercent kPhantomRollGear[] = {{26038, 7}, {28547, 3}, {28548, 5}};
    int PhantomRollOf(std::span<const uint16_t> equipped); // the largest worn, as getMaxGearMod takes it
    // applyRoll's power for you: the total's (the bust's from kRollBust), plus kRollPhantomBase a Phantom Roll+, then
    // ceil(power * corLevel / yourLevel) when the Corsair's level (main, or sub as a subjob) is under yours.
    int RollPower(int total, int phantom, int corLevel, int yourLevel);

    // What config/headsup/dedication.txt keeps of a character's Dedication.
    struct DedicationSave
    {
        uint16_t item     = 0;
        uint32_t left     = 0; // of its cap
        uint32_t secondsLeft = 0;
        bool operator==(const DedicationSave&) const = default;
    };
    // A line a character with a Dedication: its server id, the item, the EXP left and the seconds left, a space apart.
    using DedicationFile = std::map<uint32_t, DedicationSave>;
    std::string DedicationFileText(const DedicationFile& file);
    DedicationFile DedicationFileFrom(std::string_view text); // a line it cannot read is left out
    constexpr double kDedicationSlack = 15.0; // seconds the status may have run since the save
    // Whether a save still describes the Dedication on you. The server stops its clock while you are logged out, so the
    // time left only falls while you play: a status that has run more than the slack since the save was played without
    // HeadsUp watching, and one with more time than the save is another use of a ring.
    bool SaveHolds(const DedicationSave& save, double statusSecondsLeft);

    // Dedication, Corsair's Roll, a Bust and the Level Sync penalty on you, sized from what the server said of them
    // and, where it said too little, from the kills it paid: each holds the values it can still be.
    class ExpBonuses
    {
    public:
        void ItemUsed(uint16_t item); // a Dedication ring: its power, cap and time
        void Rolled(int total, bool own, int ownPhantom, int corLevel, int yourLevel);
        void Bust(int ownPhantom, int corLevel, int yourLevel); // your own Corsair's Roll bust
        void RollLost();
        // Each frame: the statuses on you, and how far Level Sync holds you under your own level. Drops what has worn
        // off; anything on you that nothing above explained can be any of its values.
        void Seen(std::span<const ActiveStatus> statuses, int levelsUnder);
        // A kill's EXP as the server reported it. before: ExpFor's chained (the EXP before bonuses) for each level the
        // mob could be, one when its level is known. sure: every other input was certain.
        void Gained(std::span<const double> before, int knownPercent, uint32_t reported, bool sure);
        void Reset(); // another character
        ExpBonus Now(int knownPercent) const; // unsized while anything is still unknown
        std::optional<DedicationSave> Dedication() const; // while its ring and what is left are known
        void Restore(const DedicationSave& save);

    private:
        // A bonus's possible percents; seen once its status has been on, so a packet's news outlives the frames
        // before the status shows.
        struct Source
        {
            std::vector<int> values;
            bool seen = false;
        };
        struct Dedicated
        {
            uint16_t item = 0;
            std::vector<int> powers;
            std::optional<uint32_t> left;
            double seconds = 0.0;
            bool seen      = false;
        };
        std::vector<int> SyncValues() const;
        void Unexplained(); // what a kill nothing fits leaves: every value each status on you can have

        std::optional<Source> m_Roll, m_Bust;
        std::optional<Dedicated> m_Dedication;
        std::vector<int> m_SyncRates; // the server's possible rates while it takes a share, else empty
        int m_SyncUnder = 0;
    };
}
