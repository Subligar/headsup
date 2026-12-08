#pragma once

#include "action_bits.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>

namespace headsup
{
    // A thief's proc: the additional effect's message, its value the mob's new level (Phoenix's MsgStd).
    constexpr uint32_t kTreasureHunterProcMessage = 603;

    // A drop's chance in per ten thousand at a mob's Treasure Hunter level, as Phoenix rolls a rate of its drop list
    // (per mille, MobDrop): always and never stay, any other rate rolls as its tier's column of the level's row.
    uint16_t DropRateAt(uint16_t perMille, int treasureHunter);

    // Your Treasure Hunter: the trait of your jobs at their levels as the game holds them now, plus your gear's, under
    // the cap the server holds you to. equipped: item IDs, 0 for none.
    int TreasureHunterOf(uint8_t mainJob, uint8_t mainLevel, uint8_t subJob, uint8_t subLevel,
        std::span<const uint16_t> equipped);

    struct MobTreasureHunter
    {
        uint32_t mob; // server ID
        int level;
    };
    // The level a thief's proc in an action packet (0x028) raised a mob to.
    std::optional<MobTreasureHunter> TreasureHunterProcOf(const ParsedAction& action);
    // The level in Phoenix's answer to !th ("Bigmouth_Billy: Treasure Hunter 3"), which is about your target.
    std::optional<int> TreasureHunterAnswerOf(std::string_view line);

    // The mobs' Treasure Hunter levels learned from procs and !th, forgotten as the server sets them back to 0.
    class MobTreasureHunters
    {
    public:
        void Learned(uint32_t mob, int level);
        // Each frame for each mob in view: one seen fighting that stops is forgotten, as the server's claim can go
        // while the mob fights on and keeps its level.
        void Engaged(uint32_t mob, bool engaged);
        void Forget(uint32_t mob);
        void Clear();
        int Of(uint32_t mob) const; // 0 when not known

    private:
        struct Known
        {
            int level    = 0;
            bool engaged = false;
        };
        std::unordered_map<uint32_t, Known> m_Known;
    };
}
