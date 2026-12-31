#include "vanadiel.h"

#include <algorithm>
#include <string_view>

namespace headsup
{
    namespace
    {
        constexpr int64_t kVanaDayMs  = 86400000LL, kVanaHourMs = 3600000LL, kVanaMinuteMs = 60000LL; // Vana'diel ms
        constexpr int kStartYear = 886, kDaysPerMonth = 30, kMonthsPerYear = 12;
        constexpr int kMinutesPerHour = 60;
        // Phoenix's get_phase: the cycle is 84 days, and day 0 of the epoch is day 38 of it (886 years plus 26 days).
        constexpr int kMoonCycle = 84, kMoonHalf = 42, kMoonOffset = 38;
        // Phoenix digs ores only in its Lesser Waxing Crescent (pxi_digging_logic.lua, common.lua): 6% to 21% waxing.
        constexpr int kOreMoonFirst = 6, kOreMoonLast = 21;
        enum PhaseIndex
        {
            kFull, kWaningGibbous, kLastQuarter, kWaningCrescent, kNew, kWaxingCrescent, kFirstQuarter, kWaxingGibbous,
            kPhaseCount
        };
        constexpr const char* kPhaseNames[kPhaseCount] = {"Full Moon", "Waning Gibbous", "Last Quarter",
            "Waning Crescent", "New Moon", "Waxing Crescent", "First Quarter", "Waxing Gibbous"};
        constexpr const char* kWeekdays[kVanaDaysPerWeek] = {"Firesday", "Earthsday", "Watersday", "Windsday", "Iceday",
            "Lightningday", "Lightsday", "Darksday"};
        constexpr Element kWeekdayElements[kVanaDaysPerWeek] = {Element::Fire, Element::Earth, Element::Water,
            Element::Wind, Element::Ice, Element::Lightning, Element::Light, Element::Dark};

        using S = Season;
        // By month, 1 to 12.
        constexpr Season kSeasons[kMonthsPerYear] = {S::Winter, S::Spring, S::Spring, S::Spring, S::Spring, S::Summer,
            S::Summer, S::Summer, S::Fall, S::Fall, S::Fall, S::Winter};
        constexpr int kSeasonCount = static_cast<int>(Season::Fall) + 1;
        constexpr const char* kSeasonNames[kSeasonCount] = {"Winter", "Spring", "Summer", "Fall"};

        int64_t VanaMs(int64_t unixMs) { return std::max<int64_t>(0, unixMs - kVanaEpochUnixMs) * kVanaSpeed; }

        void MoonOn(uint32_t day, int& percent, MoonDirection& direction)
        {
            const int daysmod = static_cast<int>((static_cast<int64_t>(day) + kMoonOffset) % kMoonCycle);
            const double half = kMoonHalf;
            percent   = daysmod >= kMoonHalf ? static_cast<int>(100.0 * ((daysmod - kMoonHalf) / half) + 0.5)
                                             : static_cast<int>(100.0 * (1.0 - daysmod / half) + 0.5);
            direction = daysmod == 0 || daysmod == kMoonHalf ? MoonDirection::None
                        : daysmod < kMoonHalf                ? MoonDirection::Waning
                                                             : MoonDirection::Waxing;
        }

        // Whether today passes the test of the moon's percent and direction, and when the first day that differs starts.
        MoonSpan SpanOf(int64_t unixMs, const auto& passes)
        {
            const uint32_t today = VanaAt(unixMs).day;
            const auto on        = [&](uint32_t day) {
                int percent = 0;
                MoonDirection direction{};
                MoonOn(day, percent, direction);
                return passes(percent, direction);
            };
            const bool now = on(today);
            for (uint32_t ahead = 1; ahead <= kMoonCycle; ++ahead)
                if (on(today + ahead) != now) return {now, SecondsToDay(unixMs, today + ahead)};
            return {now, 0.0};
        }
    }

    VanaTime VanaAt(int64_t unixMs)
    {
        const int64_t vana = VanaMs(unixMs);
        const int64_t days = vana / kVanaDayMs;
        VanaTime t;
        t.day        = static_cast<uint32_t>(days);
        t.year       = kStartYear + static_cast<int>(days / kVanaDaysPerYear);
        t.month      = static_cast<int>((days / kDaysPerMonth) % kMonthsPerYear) + 1;
        t.dayOfMonth = static_cast<int>(days % kDaysPerMonth) + 1;
        t.hour       = static_cast<int>((vana / kVanaHourMs) % kVanaHoursPerDay);
        t.minute     = static_cast<int>((vana / kVanaMinuteMs) % kMinutesPerHour);
        t.weekday    = static_cast<int>(days % kVanaDaysPerWeek);
        MoonOn(t.day, t.moonPercent, t.moonDirection);
        return t;
    }

    const char* WeekdayName(int weekday) { return kWeekdays[std::clamp(weekday, 0, kVanaDaysPerWeek - 1)]; }

    Element WeekdayElement(int weekday) { return kWeekdayElements[std::clamp(weekday, 0, kVanaDaysPerWeek - 1)]; }

    const char* MoonPhaseName(int percent, MoonDirection direction)
    {
        const auto phase = [&] {
            switch (direction)
            {
            case MoonDirection::None: return percent >= 100 ? kFull : kNew;
            case MoonDirection::Waning:
                return percent >= 94 ? kFull : percent >= 61 ? kWaningGibbous : percent >= 41 ? kLastQuarter
                     : percent >= 11 ? kWaningCrescent : kNew;
            case MoonDirection::Waxing:
                return percent >= 90 ? kFull : percent >= 56 ? kWaxingGibbous : percent >= 39 ? kFirstQuarter
                     : percent >= 6 ? kWaxingCrescent : kNew;
            }
            return kNew;
        };
        return kPhaseNames[phase()];
    }

    std::span<const char* const> MoonPhases() { return kPhaseNames; }

    MoonSpan PhaseSpan(int64_t unixMs, const char* phase)
    {
        return SpanOf(unixMs, [&](int percent, MoonDirection direction) {
            return std::string_view(MoonPhaseName(percent, direction)) == phase;
        });
    }

    MoonSpan OreMoon(int64_t unixMs)
    {
        return SpanOf(unixMs, [](int percent, MoonDirection direction) {
            return direction == MoonDirection::Waxing && percent >= kOreMoonFirst && percent <= kOreMoonLast;
        });
    }

    double SecondsToNextDay(int64_t unixMs)
    {
        const int64_t intoDay = VanaMs(unixMs) % kVanaDayMs;
        return static_cast<double>(kVanaDayMs - intoDay) / static_cast<double>(kVanaSpeed) / kMsPerEarthSecond;
    }

    double SecondsToNextPhase(int64_t unixMs)
    {
        const VanaTime now = VanaAt(unixMs);
        return PhaseSpan(unixMs, MoonPhaseName(now.moonPercent, now.moonDirection)).changeIn;
    }

    Season SeasonOf(int month) { return kSeasons[std::clamp(month, 1, kMonthsPerYear) - 1]; }

    const char* SeasonName(Season season) { return kSeasonNames[static_cast<int>(season)]; }

    Season NextSeason(Season season) { return static_cast<Season>((static_cast<int>(season) + 1) % kSeasonCount); }

    double SecondsToNextSeason(int64_t unixMs)
    {
        const VanaTime now   = VanaAt(unixMs);
        const Season season  = SeasonOf(now.month);
        const uint32_t start = now.day - static_cast<uint32_t>(now.dayOfMonth - 1); // this month's first day
        for (int month = 1; month <= kMonthsPerYear; ++month)
            if (SeasonOf((now.month - 1 + month) % kMonthsPerYear + 1) != season)
                return SecondsToDay(unixMs, start + static_cast<uint32_t>(month * kDaysPerMonth));
        return 0.0;
    }

    double SecondsToDay(int64_t unixMs, uint32_t day)
    {
        const double start = static_cast<double>(day) * static_cast<double>(kVanaDayMs);
        return (start - static_cast<double>(VanaMs(unixMs))) / static_cast<double>(kVanaSpeed) / kMsPerEarthSecond;
    }

    int64_t DayStartMs(uint32_t day) { return kVanaEpochUnixMs + static_cast<int64_t>(day) * kVanaDayMs / kVanaSpeed; }
}
