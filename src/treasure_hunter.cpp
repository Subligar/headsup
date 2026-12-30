#include "treasure_hunter.h"

#include "mobdata.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <string>

namespace headsup
{
    namespace
    {
        constexpr uint32_t kPerTenThousandPerMille = 10;
        constexpr uint32_t kAlways                 = 10000; // per ten thousand
        // Phoenix's xi.combat.treasureHunter (scripts/combat/basic/treasure_hunter.lua): a rate's tier is the first
        // bracket at or below it, from very common down; its chance at each level 0 to 14 is in per ten thousand.
        constexpr uint16_t kBrackets[] = {2400, 1500, 1000, 500, 100, 50, 0};
        constexpr uint16_t kRates[][std::size(kBrackets)] = {
            {2400, 1500, 1000, 500, 100, 50, 10},
            {4800, 3000, 1200, 600, 150, 75, 20},
            {5600, 4000, 1500, 700, 200, 100, 30},
            {6000, 4250, 1650, 750, 225, 120, 35},
            {6400, 4500, 1800, 800, 250, 140, 40},
            {6666, 4750, 1900, 850, 300, 160, 45},
            {6800, 5000, 2000, 900, 350, 180, 50},
            {6900, 5250, 2100, 950, 400, 200, 60},
            {7050, 5500, 2250, 1050, 475, 230, 70},
            {7200, 5750, 2400, 1150, 550, 260, 80},
            {7350, 6000, 2650, 1250, 650, 300, 90},
            {7400, 6250, 2800, 1350, 750, 350, 100},
            {7600, 6500, 2950, 1550, 825, 400, 115},
            {7800, 6750, 3100, 1750, 900, 450, 130},
            {8000, 7000, 3250, 2000, 1000, 500, 150},
        };
        constexpr int kTopLevel = static_cast<int>(std::size(kRates)) - 1;

        // Phoenix's sql/traits.sql: Treasure Hunter and Treasure Hunter II, +1 each, a subjob's too.
        constexpr uint8_t kThief = 6; // xi::Job::THF
        constexpr uint8_t kTraitLevels[] = {15, 45};
        // enmity_container.cpp: what a mob takes from anyone acting on it.
        constexpr int kThiefCap = 8, kOtherCap = 4;

        constexpr std::string_view kAnswer = ": Treasure Hunter ";
        // A chat line's color codes, each a byte of these and the one after it, and line breaks below this.
        constexpr char kColorCodes[] = {'\x1E', '\x1F', '\x7F'};
        constexpr unsigned char kFirstPrinted = 0x20;

        std::string PrintedOf(std::string_view line)
        {
            std::string printed;
            for (size_t i = 0; i < line.size(); ++i)
                if (std::ranges::find(kColorCodes, line[i]) != std::end(kColorCodes))
                    ++i;
                else if (static_cast<unsigned char>(line[i]) >= kFirstPrinted)
                    printed += line[i];
            return printed;
        }

        int TraitOf(uint8_t job, uint8_t level)
        {
            if (job != kThief) return 0;
            return static_cast<int>(std::ranges::count_if(kTraitLevels, [&](uint8_t at) { return level >= at; }));
        }
    }

    uint16_t DropRateAt(uint16_t perMille, int treasureHunter)
    {
        const uint32_t rate = perMille * kPerTenThousandPerMille;
        if (rate == 0 || rate >= kAlways) return static_cast<uint16_t>(std::min(rate, kAlways));
        const auto tier = std::ranges::find_if(kBrackets, [&](uint32_t floor) { return rate >= floor; });
        const size_t bracket = static_cast<size_t>(tier - std::begin(kBrackets));
        return kRates[std::clamp(treasureHunter, 0, kTopLevel)][bracket];
    }

    int TreasureHunterOf(uint8_t mainJob, uint8_t mainLevel, uint8_t subJob, uint8_t subLevel,
        std::span<const uint16_t> equipped)
    {
        int level = TraitOf(mainJob, mainLevel) + TraitOf(subJob, subLevel);
        for (const uint16_t id : equipped)
            if (const ItemMagic* item = id != 0 ? ItemMagicOf(id) : nullptr) level += item->treasureHunter;
        return std::min(level, mainJob == kThief ? kThiefCap : kOtherCap);
    }

    std::optional<MobTreasureHunter> TreasureHunterProcOf(const ParsedAction& action)
    {
        for (const ParsedResult& r : action.results)
            if (r.addedMessage == kTreasureHunterProcMessage)
                return MobTreasureHunter{r.target, static_cast<int>(r.addedValue)};
        return std::nullopt;
    }

    std::optional<int> TreasureHunterAnswerOf(std::string_view line)
    {
        const std::string printed = PrintedOf(line);
        const std::string_view text(printed);
        // The mob's name is one word (the server's, with underscores): a player's chat line has "Name : " before it.
        const size_t at = text.find(kAnswer);
        if (at == 0 || at == std::string_view::npos || text.substr(0, at).find(' ') != std::string_view::npos)
            return std::nullopt;
        const std::string_view digits = text.substr(at + kAnswer.size());
        int level = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), level);
        if (error != std::errc() || end != digits.data() + digits.size()) return std::nullopt;
        return level;
    }

    void MobTreasureHunters::Learned(uint32_t mob, int level) { m_Known[mob].level = level; }

    void MobTreasureHunters::Engaged(uint32_t mob, bool engaged)
    {
        const auto it = m_Known.find(mob);
        if (it == m_Known.end()) return;
        if (engaged)
            it->second.engaged = true;
        else if (it->second.engaged)
            m_Known.erase(it);
    }

    void MobTreasureHunters::Forget(uint32_t mob) { m_Known.erase(mob); }

    void MobTreasureHunters::Clear() { m_Known.clear(); }

    int MobTreasureHunters::Of(uint32_t mob) const
    {
        const auto it = m_Known.find(mob);
        return it != m_Known.end() ? it->second.level : 0;
    }
}
