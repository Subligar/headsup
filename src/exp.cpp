#include "exp.h"

#include "con.h"
#include "generated/phoenix_rules.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace headsup
{
    namespace
    {
        const ChainBracket& BracketOf(int mobLevel)
        {
            for (const ChainBracket& bracket : kChainBrackets)
                if (mobLevel <= bracket.maxLevel) return bracket;
            return kChainBrackets[std::size(kChainBrackets) - 1];
        }

        // A kill the server counted as chained with this number reads windows[min(number + 1, 5)] in Lua's count; one
        // that started a chain, the start.
        int Window(int mobLevel, int number, bool chained)
        {
            const ChainBracket& bracket = BracketOf(mobLevel);
            return chained ? bracket.windows[std::min(number, kChainSteps - 1)] : bracket.start;
        }

        constexpr int kLevelRatioAbove = 50; // a highest level above this grades by level, not by the EXP to the next
        constexpr int kTnlReach        = 7;  // nor does one more than this above yours
        constexpr int kHighestLevel    = 99; // exp_penalties.lua's own-level grade counts no higher
        constexpr double kCappedHalf   = 0.5;
        constexpr double kPercent      = 100.0;

        double ToNext(int level) { return level >= 0 && level < static_cast<int>(std::size(kExpToNext)) ? kExpToNext[level] : 0.0; }

        // Lua's left-to-right order: base * level / highest, not base * (level / highest).
        double Graded(double base, int level, int highest)
        {
            if (highest > kLevelRatioAbove || highest > level + kTnlReach) return base * level / highest;
            return base * ToNext(level) / ToNext(highest);
        }

        double CapOf(int level)
        {
            for (const ExpCap& cap : kExpCaps)
                if (level <= cap.maxLevel) return cap.cap;
            return kExpCaps[std::size(kExpCaps) - 1].cap;
        }

        double ShareOf(int members, bool signet)
        {
            const auto& shares = signet ? kPartyShareSignet : kPartyShare;
            return shares[std::clamp(members, 1, static_cast<int>(std::size(shares))) - 1];
        }
    }

    bool LevelCappedZone(uint16_t zone) { return std::ranges::find(kLevelCappedZones, zone) != std::end(kLevelCappedZones); }

    int GearExpPercent(std::span<const uint16_t> equipped)
    {
        int percent = 0;
        for (const uint16_t item : equipped)
            for (const GearPercent& gear : kExpBonusGear)
                if (gear.item == item) percent += gear.percent;
        return percent;
    }

    uint32_t Paid(double before, int percent, int dedicationPower, std::optional<uint32_t> dedicationLeft)
    {
        double dedication = std::max(std::floor(before * dedicationPower / kPercent), 0.0);
        if (dedicationLeft) dedication = std::min(dedication, static_cast<double>(*dedicationLeft));
        const double bonus = dedication + std::floor(before * percent / kPercent);
        return static_cast<uint32_t>(std::floor(std::max(before + bonus, 0.0)));
    }

    ExpSteps ExpFor(const ExpInputs& in)
    {
        ExpSteps s;
        if (in.level <= 0 || in.highestLevel <= 0) return s;
        double base = BaseExp(in.highestLevel, in.mobLevel);
        int level = in.level, highest = in.highestLevel;
        if (in.cappedZone)
        {
            // Graded again at your own level: the better of that and half the held grade.
            const int highestOwn = std::min(std::max(in.ownLevel, in.highestLevel), kHighestLevel);
            const double ownBase = BaseExp(highestOwn, in.mobLevel);
            if (Graded(base, level, highest) * kCappedHalf <= Graded(ownBase, in.ownLevel, highestOwn))
            {
                base    = ownBase;
                level   = in.ownLevel;
                highest = highestOwn;
            }
            else
                base *= kCappedHalf;
        }
        s.base    = base;
        s.graded  = Graded(base, level, highest);
        s.shared  = s.graded * ShareOf(in.members, in.signet);
        s.withMob = s.shared * (1 + in.mobBonus / kPercent);
        s.capped  = std::min(s.withMob, CapOf(level));
        s.chained = s.capped;
        if (in.chain && Difficulty(in.highestLevel, in.mobLevel) > Con::DecentChallenge)
            s.chained *= kChainMultipliers[std::min<size_t>(*in.chain + 1, std::size(kChainMultipliers) - 1)];
        s.exp = Paid(s.chained, in.bonus.percent, in.bonus.dedicationPower, in.bonus.dedicationLeft);
        return s;
    }

    std::string KillExpText(const ExpEstimate& e)
    {
        std::string text = e.in.bonus.unsized ? "~" : "";
        text += std::to_string(e.low.exp);
        if (e.high.exp != e.low.exp) text += "-" + std::to_string(e.high.exp);
        return text + " EXP";
    }

    int ChainWindow(int mobLevel, int chain) { return Window(mobLevel, chain, chain > 0); }

    ExpParty PartyInRange(std::span<const ExpMember> inZone)
    {
        ExpParty party;
        for (const ExpMember& member : inZone)
        {
            party.allSeen = party.allSeen && member.fromMob.has_value();
            if (!member.fromMob || *member.fromMob < kExpRange)
            {
                ++party.members;
                party.highestLevel = std::max(party.highestLevel, member.level);
            }
        }
        return party;
    }

    void ChainTracker::Gained(double now, const ExpGain& gain, MobExpLevel mob, int highestLevel)
    {
        const bool rough = !mob.Exact();
        if (gain.chained)
        {
            m_Live       = Live{gain.chain, now + ChainWindow(mob.low, gain.chain), rough};
            m_FreshLogin = false;
            return;
        }
        // The server never chains Decent Challenge or weaker, and leaves a live chain alone for one.
        if (Now(now) || mob.low <= 0 || Difficulty(highestLevel, mob.low) < Con::EvenMatch) return;
        m_Live       = Live{0, now + Window(mob.low, 0, m_FreshLogin), rough};
        m_FreshLogin = false;
    }

    void ChainTracker::Reset() { m_Live.reset(); }

    void ChainTracker::LoggedOut()
    {
        m_Live.reset();
        m_FreshLogin = true;
    }

    std::optional<ChainNow> ChainTracker::Now(double now) const
    {
        if (!m_Live || now >= m_Live->end) return std::nullopt;
        return ChainNow{m_Live->number, static_cast<int>(std::ceil(m_Live->end - now)), m_Live->rough};
    }
}
