#pragma once

#include "bar_content.h"
#include "bar_design.h"
#include "bar_types.h"
#include "exp.h"
#include "settings.h"

#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace headsup
{
    constexpr int kLevelCap                 = 75;    // Phoenix's, in the Treasures of Aht Urhgan era
    constexpr uint32_t kLimitPointsPerMerit = 10000; // Phoenix's MAX_LIMIT_POINTS (merit.cpp)
    // Seconds: a gain older than the first is dropped, and so are all before a break between two longer than the second.
    constexpr double kExpOldest             = 2.0 * kSecondsPerHour, kExpMaxBreak = kSecondsPerHour / 2.0;
    constexpr double kExpCheckEvery         = 60.0;  // and how often that is looked at while nothing is gained
    constexpr double kExpJoined             = 60.0;  // gains closer than this share one estimate
    constexpr double kExpMaxGap             = 5.0;   // seconds without a sample after which the next one is a new start
    constexpr double kExpMaxUnread          = 120.0; // and seconds of samples the game emptied (a zone change took 9 on the test client)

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

    // EXP an hour since an older gain, whose own was earned before that time, and how much it counts: less over a
    // longer time.
    struct RateEstimate
    {
        double amount = 0.0, weight = 0.0;
        bool operator==(const RateEstimate&) const = default;
    };
    struct RateRange
    {
        double low = 0.0, high = 0.0, middle = 0.0;
    };
    // Around one estimate a fifth each way, from one of two to the other, and of more a deviation each way from the
    // median of the gaussian fitted to them by weight, which is their mean.
    std::optional<RateRange> RangeOf(std::span<const RateEstimate> estimates);
    // "5.2k - 6.7k", the low rounded down and the high up; "~4k" when they are the same.
    std::string RateText(const RateRange& range);
    // The estimates by amount across and weight up, over the range.
    Graph GraphOf(std::span<const RateEstimate> estimates, const RateRange& range);

    class ExpTracker
    {
    public:
        // Another character (who, the server id), another job, kExpMaxGap without a sample (the widget off) or
        // kExpMaxUnread of emptied ones (the title screen) starts again. An emptied sample is skipped, so a
        // zone change does not.
        void Update(double now, const JobSample& sample, uint32_t who);
        // The newest gain's with each older one kExpJoined or more from the last used, nearest first. They change only
        // as a gain comes or goes.
        const std::vector<RateEstimate>& Estimates() const { return m_Estimates; }

    private:
        struct Gain
        {
            double at       = 0.0;
            uint32_t points = 0;
        };
        void DropOld(double now);
        void Estimate();

        std::optional<JobSample> m_Last;
        uint32_t m_Who    = 0;
        double m_LastAt   = 0.0;
        double m_SeenAt   = 0.0; // the last sample of any kind, m_LastAt the last one read
        double m_CheckedAt = 0.0;
        std::deque<Gain> m_Gains; // newest first
        std::vector<RateEstimate> m_Estimates;
    };

    struct JobReport
    {
        JobSample sample;
        std::optional<ChainNow> chain{};
        std::vector<RateEstimate> estimates{};
        bool operator==(const JobReport&) const = default;
    };

    // The Job & EXP widget's parts as o sets them: Job Info by its Job Text, at the synced levels with Use Synced Level;
    // each EXP text; the bar. base takes its popup and figures while there is a job to show.
    std::vector<PartContent> JobParts(const std::optional<JobReport>& job, const WidgetOptions& o, WidgetContent& base);
    PopupContent JobPopup(const std::optional<JobReport>& job);
}
