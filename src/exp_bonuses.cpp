#include "exp_bonuses.h"

#include "action_bits.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>

namespace headsup
{
    namespace
    {
        constexpr int kSyncRates[]      = {0, 15, 20, 25}; // level_sync_penalty.lua's tiers, by the server's population
        constexpr int kSyncMaxPenalty   = 50;
        constexpr double kSyncRateScale = 10.0;  // a rate is tenths of a percent a level
        constexpr double kTimerRounding = 1.0;   // seconds a status's time left may read over its save
        constexpr double kPercent       = 100.0;
        constexpr int kSaveFields       = 4;

        std::vector<int> Distinct(std::vector<int> values)
        {
            std::ranges::sort(values);
            values.erase(std::ranges::unique(values).begin(), values.end());
            return values;
        }

        // A Phantom Roll+ a Corsair can wear: none or one of the items.
        std::vector<int> PhantomChoices()
        {
            std::vector<int> choices{0};
            for (const GearPercent& gear : kPhantomRollGear)
                choices.push_back(gear.percent);
            return choices;
        }

        // A roll whose total and Corsair nothing said: any total with any Phantom Roll+, from a Corsair of your level.
        std::vector<int> AnyRoll()
        {
            std::vector<int> values;
            for (int total = 1; total < kRollBust; ++total)
                for (const int phantom : PhantomChoices())
                    values.push_back(RollPower(total, phantom, 0, 0));
            return Distinct(std::move(values));
        }

        // A Bust nothing said: another's (it gave you nothing) or your own with any Phantom Roll+.
        std::vector<int> AnyBust()
        {
            std::vector<int> values{0};
            for (const int phantom : PhantomChoices())
                values.push_back(-RollPower(kRollBust, phantom, 0, 0));
            return Distinct(std::move(values));
        }

        std::vector<int> AnyDedication()
        {
            std::vector<int> powers;
            for (const DedicationItem& item : kDedicationItems)
                powers.push_back(item.power);
            return Distinct(std::move(powers));
        }

        int SyncPercent(int rate, int levelsUnder)
        {
            return -static_cast<int>(std::floor(std::min(levelsUnder * rate / kSyncRateScale, static_cast<double>(kSyncMaxPenalty))));
        }

        uint32_t DedicationTaken(double before, int power, std::optional<uint32_t> left)
        {
            const auto share = static_cast<uint32_t>(std::max(std::floor(before * power / kPercent), 0.0));
            return left ? std::min(share, *left) : share;
        }

        const ActiveStatus* Find(std::span<const ActiveStatus> statuses, uint16_t id)
        {
            const auto it = std::ranges::find(statuses, id, &ActiveStatus::id);
            return it != statuses.end() ? &*it : nullptr;
        }

        bool Keeps(const std::vector<int>& values, int value) { return std::ranges::find(values, value) != values.end(); }

        // The values in values that some fit used.
        template <typename Fits, typename Field>
        std::vector<int> Used(const Fits& fits, Field field)
        {
            std::vector<int> used;
            for (const auto& fit : fits)
                used.push_back(fit.*field);
            return Distinct(std::move(used));
        }
    }

    std::optional<BonusAction> ParseBonusAction(const uint8_t* data, uint32_t size, uint32_t you)
    {
        const std::optional<ParsedAction> action = ParseAction(data, size);
        if (!action) return std::nullopt;
        if (action->category == kItemFinishCategory)
        {
            if (action->actor != you) return std::nullopt;
            return BonusAction{BonusAction::Kind::ItemUsed, action->actor, static_cast<uint16_t>(action->argument), 0};
        }
        if (action->category != kAbilityFinishCategory || action->argument != kCorsairsRollAbility) return std::nullopt;
        for (const ParsedResult& result : action->results)
        {
            if (result.target != you) continue;
            switch (result.message)
            {
            case kRollMainMessage:
            case kRollSubMessage:
            case kDoubleUpMessage:
                return BonusAction{BonusAction::Kind::Rolled, action->actor, 0, static_cast<int>(result.value)};
            case kBustMessage: return BonusAction{BonusAction::Kind::Bust, action->actor, 0, 0};
            case kBustSubMessage: return BonusAction{BonusAction::Kind::RollLost, action->actor, 0, 0};
            default: return std::nullopt;
            }
        }
        return std::nullopt;
    }

    const DedicationItem* DedicationItemOf(uint16_t item)
    {
        const auto it = std::ranges::find(kDedicationItems, item, &DedicationItem::item);
        return it != std::end(kDedicationItems) ? &*it : nullptr;
    }

    int PhantomRollOf(std::span<const uint16_t> equipped)
    {
        int most = 0;
        for (const uint16_t item : equipped)
            for (const GearPercent& gear : kPhantomRollGear)
                if (gear.item == item) most = std::max(most, gear.percent);
        return most;
    }

    int RollPower(int total, int phantom, int corLevel, int yourLevel)
    {
        int power = total >= kRollBust ? kRollBustPower : kRollPowers[std::clamp(total, 1, kRollBust - 1) - 1];
        power += kRollPhantomBase * phantom;
        if (corLevel < yourLevel) power = static_cast<int>(std::ceil(static_cast<double>(power) * corLevel / yourLevel));
        return power;
    }

    std::string DedicationFileText(const DedicationFile& file)
    {
        std::string text;
        for (const auto& [character, save] : file)
            text += std::to_string(character) + " " + std::to_string(save.item) + " " + std::to_string(save.left) + " " +
                    std::to_string(save.secondsLeft) + "\n";
        return text;
    }

    DedicationFile DedicationFileFrom(std::string_view text)
    {
        DedicationFile file;
        while (!text.empty())
        {
            const size_t end           = text.find('\n');
            const std::string_view line = text.substr(0, end);
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
            uint32_t values[kSaveFields] = {};
            const char* at               = line.data();
            const char* last             = line.data() + line.size();
            bool read                    = true;
            for (uint32_t& value : values)
            {
                while (at < last && *at == ' ')
                    ++at;
                const auto [next, problem] = std::from_chars(at, last, value);
                read = read && problem == std::errc{};
                at   = next;
            }
            if (read && at == last) file[values[0]] = DedicationSave{static_cast<uint16_t>(values[1]), values[2], values[3]};
        }
        return file;
    }

    bool SaveHolds(const DedicationSave& save, double statusSecondsLeft)
    {
        const double run = save.secondsLeft - statusSecondsLeft;
        return DedicationItemOf(save.item) != nullptr && run >= -kTimerRounding && run <= kDedicationSlack;
    }

    void ExpBonuses::ItemUsed(uint16_t item)
    {
        const DedicationItem* ring = DedicationItemOf(item);
        if (ring == nullptr) return;
        // A weaker ring than the Dedication on you does nothing (addItemExpEffect).
        if (m_Dedication && m_Dedication->powers.size() == 1 && m_Dedication->powers.front() > ring->power) return;
        m_Dedication = Dedicated{item, {ring->power}, ring->cap, static_cast<double>(ring->seconds), false};
    }

    void ExpBonuses::Rolled(int total, bool own, int ownPhantom, int corLevel, int yourLevel)
    {
        std::vector<int> values;
        for (const int phantom : own ? std::vector<int>{ownPhantom} : PhantomChoices())
            values.push_back(RollPower(total, phantom, corLevel, yourLevel));
        m_Roll = Source{Distinct(std::move(values)), false};
    }

    void ExpBonuses::Bust(int ownPhantom, int corLevel, int yourLevel)
    {
        m_Bust = Source{{-RollPower(kRollBust, ownPhantom, corLevel, yourLevel)}, false};
        m_Roll.reset();
    }

    void ExpBonuses::RollLost() { m_Roll.reset(); }

    void ExpBonuses::Seen(std::span<const ActiveStatus> statuses, int levelsUnder)
    {
        const auto track = [&](std::optional<Source>& source, uint16_t status, std::vector<int> (*any)()) {
            if (Find(statuses, status) != nullptr)
            {
                if (!source) source = Source{any(), false};
                source->seen = true;
            }
            else if (source && source->seen)
                source.reset();
        };
        track(m_Roll, kCorsairsRollEffect, AnyRoll);
        track(m_Bust, kBustEffect, AnyBust);
        if (const ActiveStatus* dedication = Find(statuses, kDedicationEffect))
        {
            if (!m_Dedication) m_Dedication = Dedicated{0, AnyDedication(), std::nullopt, 0.0, false};
            m_Dedication->seen = true;
            if (dedication->secondsLeft) m_Dedication->seconds = *dedication->secondsLeft;
        }
        else if (m_Dedication && m_Dedication->seen)
            m_Dedication.reset();
        if (Find(statuses, kLevelSyncEffect) != nullptr && levelsUnder > kSyncPenaltyGrace)
        {
            if (m_SyncRates.empty()) m_SyncRates.assign(std::begin(kSyncRates), std::end(kSyncRates));
            m_SyncUnder = levelsUnder;
        }
        else
            m_SyncRates.clear();
    }

    std::vector<int> ExpBonuses::SyncValues() const
    {
        std::vector<int> values;
        for (const int rate : m_SyncRates)
            values.push_back(SyncPercent(rate, m_SyncUnder));
        return values.empty() ? std::vector<int>{0} : Distinct(std::move(values));
    }

    void ExpBonuses::Unexplained()
    {
        if (m_Roll) m_Roll->values = AnyRoll();
        if (m_Bust) m_Bust->values = AnyBust();
        if (!m_SyncRates.empty()) m_SyncRates.assign(std::begin(kSyncRates), std::end(kSyncRates));
        if (m_Dedication) m_Dedication->left.reset();
    }

    void ExpBonuses::Gained(std::span<const double> before, int knownPercent, uint32_t reported, bool sure)
    {
        if (!sure || before.empty())
        {
            // Its share of this kill is unknown, so what is left is too.
            if (m_Dedication) m_Dedication->left.reset();
            return;
        }
        const std::vector<int> rolls = m_Roll ? m_Roll->values : std::vector<int>{0};
        const std::vector<int> busts = m_Bust ? m_Bust->values : std::vector<int>{0};
        const std::vector<int> syncs = SyncValues();
        const std::vector<int> powers = m_Dedication ? m_Dedication->powers : std::vector<int>{0};
        const std::optional<uint32_t> left = m_Dedication ? m_Dedication->left : std::nullopt;
        const bool percentUnknown = rolls.size() > 1 || busts.size() > 1 || syncs.size() > 1;
        // Dedication's power and a percent unknown together can trade off against each other.
        if (powers.size() > 1 && percentUnknown) return;
        struct Fit
        {
            int roll, bust, sync, power;
            uint32_t taken;
        };
        std::vector<Fit> fits;
        for (const double b : before)
            for (const int roll : rolls)
                for (const int bust : busts)
                    for (const int sync : syncs)
                        for (const int power : powers)
                            if (Paid(b, knownPercent + roll + bust + sync, power, left) == reported)
                                fits.push_back(Fit{roll, bust, sync, power, DedicationTaken(b, power, left)});
        if (fits.empty())
        {
            // A Dedication whose cap is unknown that paid less than its whole share used the last of it.
            if (m_Dedication && !left && powers.size() == 1 && !percentUnknown)
                for (const double b : before)
                {
                    const int percent = knownPercent + rolls.front() + busts.front() + syncs.front();
                    if (Paid(b, percent, 0, std::nullopt) <= reported && reported < Paid(b, percent, powers.front(), std::nullopt))
                    {
                        m_Dedication.reset();
                        return;
                    }
                }
            Unexplained();
            return;
        }
        if (m_Roll) m_Roll->values = Used(fits, &Fit::roll);
        if (m_Bust) m_Bust->values = Used(fits, &Fit::bust);
        const std::vector<int> syncsUsed = Used(fits, &Fit::sync);
        std::erase_if(m_SyncRates, [&](int rate) { return !Keeps(syncsUsed, SyncPercent(rate, m_SyncUnder)); });
        if (!m_Dedication) return;
        m_Dedication->powers = Used(fits, &Fit::power);
        if (!left) return;
        const uint32_t taken = fits.front().taken;
        if (std::ranges::any_of(fits, [&](const Fit& fit) { return fit.taken != taken; }))
            m_Dedication->left.reset();
        else if (*left <= taken)
            m_Dedication.reset(); // the server ends it as its cap runs out
        else
            m_Dedication->left = *left - taken;
    }

    void ExpBonuses::Reset()
    {
        m_Roll.reset();
        m_Bust.reset();
        m_Dedication.reset();
        m_SyncRates.clear();
    }

    ExpBonus ExpBonuses::Now(int knownPercent) const
    {
        const std::vector<int> rolls = m_Roll ? m_Roll->values : std::vector<int>{0};
        const std::vector<int> busts = m_Bust ? m_Bust->values : std::vector<int>{0};
        const std::vector<int> syncs = SyncValues();
        ExpBonus now;
        now.percent = knownPercent + rolls.front() + busts.front() + syncs.front();
        now.unsized = rolls.size() > 1 || busts.size() > 1 || syncs.size() > 1;
        if (m_Dedication)
        {
            now.dedicationPower = m_Dedication->powers.front();
            now.dedicationLeft  = m_Dedication->left;
            now.unsized         = now.unsized || m_Dedication->powers.size() > 1;
        }
        return now;
    }

    std::optional<DedicationSave> ExpBonuses::Dedication() const
    {
        if (!m_Dedication || m_Dedication->item == 0 || !m_Dedication->left) return std::nullopt;
        return DedicationSave{m_Dedication->item, *m_Dedication->left,
            static_cast<uint32_t>(std::lround(m_Dedication->seconds))};
    }

    void ExpBonuses::Restore(const DedicationSave& save)
    {
        if (const DedicationItem* ring = DedicationItemOf(save.item))
            m_Dedication = Dedicated{save.item, {ring->power}, save.left, static_cast<double>(save.secondsLeft), true};
    }
}
