#pragma once

#include "bar_content.h"
#include "bar_design.h"
#include "bar_types.h"
#include "exp.h"
#include "settings.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace headsup
{
    constexpr int kLevelCap                 = 75;    // Phoenix's, in the Treasures of Aht Urhgan era
    constexpr uint32_t kLimitPointsPerMerit = 10000; // Phoenix's MAX_LIMIT_POINTS (merit.cpp)
    constexpr double kExpWindow             = 600.0; // seconds of gains EXP per hour is taken over
    constexpr double kExpHourWindow         = kSecondsPerHour; // and the hour average is
    constexpr double kExpLeastSpan          = 60.0;  // seconds of them before it is shown
    constexpr double kExpMaxGap             = 5.0;   // seconds without a sample after which the next one is a new start

    // Your jobs and EXP as the game keeps them (Ashita's IPlayer, from the server's 0x061 and 0x063). The levels are
    // your jobs' own (0x01B); the synced ones those Level Sync or a level cap holds you to.
    struct JobSample
    {
        uint8_t mainJob = 0, mainLevel = 0, subJob = 0, subLevel = 0;
        uint8_t syncedMainLevel = 0, syncedSubLevel = 0;
        uint32_t exp = 0, expNeeded = 0; // into this level, and the whole of it
        uint32_t limitPoints = 0, merits = 0, meritsMax = 0;
        bool limitMode = false;
        bool operator==(const JobSample&) const = default;
    };

    // "WAR" and the rest by job number; "" for none or one past RUN.
    const char* JobName(uint8_t job);
    constexpr size_t kJobSlots = 23; // job numbers 0 (none) to 22 (RUN)
    // "WAR 75 / NIN 37", the subjob left out when it has no name or no levels; "-" without a main job.
    std::string JobsText(uint8_t mainJob, uint8_t mainLevel, uint8_t subJob, uint8_t subLevel);
    // A subjob's level under a main job's: its own, up to half the main job's (Phoenix's SUBJOB_RATIO 1).
    uint8_t SubLevelUnder(uint8_t mainLevel, uint8_t subLevel);
    // What after earned over before: EXP below the cap; limit points (and any EXP) at it. Nothing across a job change,
    // a lost level, a jump of more than one or EXP lost.
    uint32_t Gained(const JobSample& before, const JobSample& after);

    class ExpTracker
    {
    public:
        // who is the player's server id: another character, a job change or a gap longer than kExpMaxGap (the widget
        // off, the title screen) starts the rate again rather than counting the difference as gained.
        void Update(double now, const JobSample& sample, uint32_t who);
        void Reset();
        // Points gained an hour over the kExpWindow up to now's whole second, so the figure shown changes once a second
        // at most; nothing with less than kExpLeastSpan of this job tracked or nothing gained in it.
        std::optional<double> PerHour(double now) const;
        // The same over the kExpHourWindow.
        std::optional<double> HourAverage(double now) const;

    private:
        std::optional<double> Rate(double now, double window) const;
        struct Gain
        {
            double at       = 0.0;
            uint32_t points = 0;
        };
        std::optional<JobSample> m_Last;
        uint32_t m_Who    = 0;
        double m_LastAt   = 0.0;
        double m_Since = 0.0; // when this job's tracking began
        std::deque<Gain> m_Gains;
    };

    struct JobReport
    {
        JobSample sample;
        std::optional<double> perHour;
        std::optional<ChainNow> chain{};
        std::optional<double> hourAverage{};
        bool operator==(const JobReport&) const = default;
    };

    // The Job & EXP widget's parts as o sets them: Job Info by its Job Text, at the synced levels with Use Synced Level;
    // each EXP text; the bar. base takes its popup and figures while there is a job to show.
    std::vector<PartContent> JobParts(const std::optional<JobReport>& job, const WidgetOptions& o, WidgetContent& base);
    PopupContent JobPopup(const std::optional<JobReport>& job);
}
