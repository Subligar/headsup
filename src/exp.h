#pragma once

#include "player_status.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>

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
        bool allSeen = true; // every member's distance was known
    };
    // The members in your zone, you included, as the server counts them for a kill: a member out of view counts.
    ExpParty PartyInRange(std::span<const ExpMember> inZone);

    // Phoenix's status_effects.yaml.
    constexpr uint16_t kLevelRestrictionEffect = 143, kDedicationEffect = 249, kBustEffect = 309, kCorsairsRollEffect = 326;
    constexpr int kRhapsodyPercent = 30; // each Rhapsody key item you hold (experience_points.lua)
    constexpr uint16_t kRhapsodyKeyItems[] = {2884, 2885, 2886, 2887, 2888, 2889};
    constexpr int kSyncPenaltyGrace = 10; // levels under your own Level Sync takes no EXP for (level_sync_penalty.lua)
    // Pso'Xja, the Promyvions, Phomiuna Aqueducts, Sacrarium, Riverne A01 and B01 (exp_penalties.lua).
    constexpr uint16_t kLevelCappedZones[] = {9, 16, 18, 20, 22, 27, 28, 29, 30};
    bool LevelCappedZone(uint16_t zone);

    struct GearPercent
    {
        uint16_t item;
        int percent;
    };
    // shortcut: the one item Phoenix's item_mods.sql gives EXP_BONUS (382), by hand; dump it with the items if more appear.
    constexpr GearPercent kExpBonusGear[] = {{27727, 1}};
    int GearExpPercent(std::span<const uint16_t> equipped);
    // The bonuses on you. unsized: one is on that HeadsUp has not sized yet, so the figure reads "~" (ExpBonuses).
    struct ExpBonus
    {
        int percent  = 0;
        bool unsized = false;
        int dedicationPower = 0;                // percent
        std::optional<uint32_t> dedicationLeft; // of its cap; none while unknown, taken as uncapped
        bool operator==(const ExpBonus&) const = default;
    };
    // A kill's EXP from before, the EXP before bonuses: Dedication's share up to what is left of its cap, and the
    // percents, each floored as Lua floors, the whole never below 0.
    uint32_t Paid(double before, int percent, int dedicationPower, std::optional<uint32_t> dedicationLeft);
    struct ExpInputs
    {
        int level        = 0;     // the level you play at (synced or capped)
        int ownLevel     = 0;     // your job's own level
        int highestLevel = 0;     // the party's in range
        int members      = 1;     // in range, you included
        int mobLevel     = 0;     // with its level mod
        int mobBonus     = 0;     // MobRecord::expBonus
        bool signet      = false; // Signet on you, in a region from Ronfaure to Jeuno
        bool cappedZone  = false; // a level-capped zone, under Level Restriction below your own level
        std::optional<int> chain; // your live chain's number
        ExpBonus bonus;
    };
    // Each step's running figure as Phoenix's doubles have it, then the EXP.
    struct ExpSteps
    {
        double base = 0, graded = 0, shared = 0, withMob = 0, capped = 0, chained = 0;
        uint32_t exp = 0;
        bool operator==(const ExpSteps&) const = default;
    };
    // Phoenix's xi.experiencePoints.calculate for one member, in its order of operations.
    ExpSteps ExpFor(const ExpInputs& in);

    // A kill's EXP at each end of the mob's level, alike when it is known; in at the low end.
    struct ExpEstimate
    {
        ExpInputs in;
        ExpSteps low, high;
    };
    // "180 EXP", "~180 EXP", "95-140 EXP", "~95-140 EXP".
    std::string KillExpText(const ExpEstimate& e);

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
