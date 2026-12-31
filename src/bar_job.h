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
    constexpr double kExpHourWindow         = kSecondsPerHour; // seconds of gains EXP per hour is taken over
    constexpr double kExpLeastSpan          = 60.0;  // seconds of them before it is shown
    constexpr double kExpMaxGap             = 5.0;   // seconds without a sample after which the next one is a new start
    constexpr double kExpMaxUnread          = 120.0; // and seconds of samples the game emptied (a zone change took 9 on the test client)
    constexpr double kPlotStepSeconds       = 15.0;  // the plot's now moves in steps of this, so it is not rebuilt each frame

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
        // Another character (who, the server id), another job, kExpMaxGap without a sample (the widget off) or
        // kExpMaxUnread of emptied ones (the title screen) starts the rate again. An emptied sample is skipped, so a
        // zone change does not.
        void Update(double now, const JobSample& sample, uint32_t who);
        // Points gained an hour over the kExpHourWindow up to now's whole second, or over the time tracked while that
        // is shorter, so the figure shown changes once a second at most; nothing with less than kExpLeastSpan of this
        // job tracked or nothing gained in it.
        std::optional<double> PerHour(double now) const;
        // Each gain of the kExpHourWindow that ends at now, stepped to kPlotStepSeconds, or at the last gain when that
        // is later: x along the window from its start, an hour before its end or the first gain when that is later; y
        // the total earned by then, of the whole.
        std::vector<PlotPoint> Plot(double now) const;

    private:
        struct Gain
        {
            double at       = 0.0;
            uint32_t points = 0;
        };
        std::optional<JobSample> m_Last;
        uint32_t m_Who    = 0;
        double m_LastAt   = 0.0;
        double m_SeenAt   = 0.0; // the last sample of any kind, m_LastAt the last one read
        double m_Since = 0.0; // when this job's tracking began
        std::optional<double> m_FirstGain; // when its first gain came, kept after the gain leaves the window
        std::deque<Gain> m_Gains;
    };

    struct JobReport
    {
        JobSample sample;
        std::optional<double> perHour;
        std::optional<ChainNow> chain{};
        std::vector<PlotPoint> plot{};
        bool operator==(const JobReport&) const = default;
    };

    // The Job & EXP widget's parts as o sets them: Job Info by its Job Text, at the synced levels with Use Synced Level;
    // each EXP text; the bar. base takes its popup and figures while there is a job to show.
    std::vector<PartContent> JobParts(const std::optional<JobReport>& job, const WidgetOptions& o, WidgetContent& base);
    PopupContent JobPopup(const std::optional<JobReport>& job);
    // EXP per hour as it is shown: under 600 to the nearest 10, under 1,200 to the nearest 50, else to the nearest 100.
    uint32_t RoundedRate(double rate);
}
