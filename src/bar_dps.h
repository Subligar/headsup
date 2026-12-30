#pragma once

#include "bar_content.h"
#include "bar_design.h"

#include <cstdint>
#include <string>
#include <vector>

namespace headsup
{
    constexpr double kMinDpsSeconds = 3.0; // the fewest seconds damage is divided by, so one hit never reads huge
    // A longer gap between counted hits ends the fight: the time to the next hit is left off the clock.
    constexpr double kFightIdleSeconds = 15.0;

    struct Fighter
    {
        uint32_t id = 0, pet = 0; // server ids; pet 0 for none
        std::string name;
    };
    struct DpsRow
    {
        std::string name;
        double damage = 0.0, share = 0.0, dps = 0.0; // share of every row's damage, from 0 to 1
        bool you = false;
        bool operator==(const DpsRow&) const = default;
    };
    enum class DpsGroup : uint8_t { Alone, Party, Alliance };

    // The damage your party and alliance dealt since the last reset, by who dealt it or whose pet did, over one fight
    // clock for everybody.
    class DamageMeter
    {
    public:
        // Your party's and alliance's members, you first, and whether anyone is in an alliance party past yours; none
        // while no DPS widget shows.
        void SetFighters(std::vector<Fighter> fighters, bool alliance);
        DpsGroup Group() const;
        // A fighter's or a fighter's pet's damage; anyone else's is dropped.
        void Add(double now, uint32_t actor, uint32_t damage);
        void Reset();
        // Each fighter with damage, a fighter who left too, highest first; a pet's damage only with pets.
        std::vector<DpsRow> Rows(bool pets) const;

    private:
        struct Total
        {
            uint32_t id;
            std::string name; // as it was at the first hit
            double own = 0.0, pet = 0.0;
        };
        std::vector<Fighter> m_Fighters;
        bool m_Alliance = false;
        std::vector<Total> m_Totals;
        double m_Clock = 0.0, m_LastHit = 0.0;
        bool m_Fought = false;
    };

    // Your DPS, or your damage, and the group's while you are in one; base takes its pop-out while anyone dealt damage.
    std::vector<PartContent> DpsParts(const std::vector<DpsRow>& rows, DpsGroup group, bool damage, WidgetContent& base);
    PopupContent DpsPopup(const std::vector<DpsRow>& rows);
}
