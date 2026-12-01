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
    }

    int ChainWindow(int mobLevel, int chain) { return Window(mobLevel, chain, chain > 0); }

    ExpParty PartyInRange(std::span<const ExpMember> inZone)
    {
        ExpParty party;
        for (const ExpMember& member : inZone)
            if (!member.fromMob || *member.fromMob < kExpRange)
            {
                ++party.members;
                party.highestLevel = std::max(party.highestLevel, member.level);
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
