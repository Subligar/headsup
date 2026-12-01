#pragma once

#include "player_status.h"

#include <cstdint>
#include <optional>
#include <span>

namespace headsup
{
    // A mob's level with its level mod, both ends alike when known; 0 and 0 when HeadsUp knows nothing of it.
    struct MobExpLevel
    {
        int low = 0, high = 0;
        bool Exact() const { return low == high && low > 0; }
    };

    // Seconds the server keeps your chain after a kill of a mob of this level: the bracket's start for chain 0, else
    // the window after "chain #N" (Phoenix's xi.experiencePoints.calculate, live's tables).
    int ChainWindow(int mobLevel, int chain);

    constexpr float kExpRange = 100.0f; // yalms from the mob under which a member counts (DistributeExperiencePoints)
    struct ExpMember
    {
        int level = 0;                 // the level they play at
        std::optional<float> fromMob; // none while out of view
    };
    struct ExpParty
    {
        int members = 0, highestLevel = 0;
    };
    // The members in your zone, you included, as the server counts them for a kill: a member out of view counts.
    ExpParty PartyInRange(std::span<const ExpMember> inZone);

    struct ChainNow
    {
        int number      = 0;
        int secondsLeft = 0;
        bool rough      = false; // the mob's level, which picks the window, was not known
        bool operator==(const ChainNow&) const = default;
    };

    // Your EXP chain as the server's gain messages tell it.
    class ChainTracker
    {
    public:
        // mob: the one the gain followed. highestLevel: the party's in range, which a mob is judged against.
        void Gained(double now, const ExpGain& gain, MobExpLevel mob, int highestLevel);
        void Reset(); // a zone change
        // At the title screen: the server starts the next character's chain as live with number 0.
        void LoggedOut();
        // Nothing once the window has passed; the seconds rounded up.
        std::optional<ChainNow> Now(double now) const;

    private:
        struct Live
        {
            int number = 0;
            double end = 0.0;
            bool rough = false;
        };
        std::optional<Live> m_Live;
        bool m_FreshLogin = false;
    };
}
