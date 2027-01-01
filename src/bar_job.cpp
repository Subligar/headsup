#include "bar_job.h"

#include "ph_timers.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>
#include <vector>

namespace headsup
{
    namespace
    {
        const char* const kJobNames[] = {"", "WAR", "MNK", "WHM", "BLM", "RDM", "THF", "PLD", "DRK", "BST", "BRD", "RNG",
            "SAM", "NIN", "DRG", "SMN", "BLU", "COR", "PUP", "DNC", "SCH", "GEO", "RUN"};
        constexpr auto kHour = static_cast<double>(kSecondsPerHour);
        constexpr double kFullWeightUnder = kHour / 2.0, kMostWeightUpTo = kHour; // the time an estimate is over
        constexpr double kFullWeight = 1.0, kMostWeight = 0.8, kHalfWeight = 0.5;
        constexpr double kLoneSpread     = 0.2;   // around a single estimate, of it
        constexpr double kRateStep       = 100.0; // what a rate is shown to
        constexpr size_t kGraphLeast     = 3;     // estimates
        constexpr double kGraphRoom      = 0.05;  // free at each side, of what the graph covers
        constexpr double kGraphLeastSpan = 400.0; // so estimates that agree still have labels around them
        constexpr double kGraphMostSteps = 4.0;   // from label to label

        // 4200 as "4.2k", for an amount rounded to kRateStep.
        std::string Thousands(double amount)
        {
            constexpr int kThousand = 1000;
            const int whole = static_cast<int>(std::lround(amount)), tenths = whole % kThousand / static_cast<int>(kRateStep);
            if (whole < kThousand) return std::to_string(whole);
            return std::to_string(whole / kThousand) + (tenths > 0 ? "." + std::to_string(tenths) : "") + "k";
        }

        uint32_t Rise(uint64_t before, uint64_t after) { return after > before ? static_cast<uint32_t>(after - before) : 0; }

        uint64_t LimitTotal(const JobSample& s) { return static_cast<uint64_t>(s.merits) * kLimitPointsPerMerit + s.limitPoints; }

        bool AtCap(const JobSample& s) { return s.mainLevel >= kLevelCap; }

        // Around a zone change the game empties your level first, then your job and EXP. The level, the EXP and the
        // merits come in packets of their own (0x01B, 0x061, 0x063), and the most merits you can hold is never 0 once sent.
        bool Unread(const JobSample& s)
        {
            return s.mainJob == 0 || s.mainLevel == 0 || s.expNeeded == 0 || (AtCap(s) && s.meritsMax == 0);
        }

        std::string OutOf(uint32_t value, uint32_t whole) { return Grouped(value) + " / " + Grouped(whole); }

        Span PerHourText(const std::optional<RateRange>& rate, const std::string& unit = "")
        {
            return rate ? Text(RateText(*rate) + unit) : Text("-", Tone::Dim);
        }

        // "3 (1:20)", with a ~ before a time the mob's level did not set.
        std::string ChainText(const ChainNow& chain)
        {
            return std::to_string(chain.number) + " (" + (chain.rough ? "~" : "") + Countdown(chain.secondsLeft) + ")";
        }

        Span ChainSpan(const std::optional<ChainNow>& chain) { return chain ? Text(ChainText(*chain)) : Text("-", Tone::Dim); }

        std::string Jobs(const JobSample& s) { return JobsText(s.mainJob, s.mainLevel, s.subJob, s.subLevel); }

        uint32_t ToNext(const JobSample& s) { return s.expNeeded > s.exp ? s.expNeeded - s.exp : 0; }

        constexpr int kWholePercent    = 100;

        // What one text says of points earned out of whole, in unit (EXP or LP); a percent is never above what is
        // earned.
        std::string ExpPart(uint32_t earned, uint32_t whole, const char* unit, ExpText text)
        {
            switch (text)
            {
            case ExpText::Earned: return OutOf(earned, whole) + " " + unit;
            case ExpText::ToNext: return Grouped(whole > earned ? whole - earned : 0) + " til next level";
            case ExpText::Percent:
                return std::to_string(whole > 0 ? static_cast<uint64_t>(std::min(earned, whole)) * kWholePercent / whole : 0) + "%";
            case ExpText::Jobs: break;
            }
            return {};
        }

        std::string JobsAs(const JobSample& s, JobText text)
        {
            const std::string main = JobName(s.mainJob), sub = s.subLevel > 0 ? JobName(s.subJob) : "";
            if (main.empty()) return "-";
            const std::string level = std::to_string(s.mainLevel);
            switch (text)
            {
            case JobText::MainSub: return Jobs(s);
            case JobText::Main: return main + " " + level;
            case JobText::LevelFirst: return level + " " + main + (sub.empty() ? "" : " / " + sub);
            }
            return {};
        }

        // What a text says of the EXP, or the jobs as job writes them; at the cap the points are limit points and the
        // merits stand for what is left to the next.
        std::string ExpSaid(const JobSample& s, ExpText text, JobText job = JobText::MainSub)
        {
            if (text == ExpText::Jobs) return JobsAs(s, job);
            if (!AtCap(s)) return ExpPart(s.exp, s.expNeeded, "EXP", text);
            if (text == ExpText::ToNext) return std::to_string(s.merits) + (s.merits == 1 ? " merit" : " merits");
            return ExpPart(std::min(s.limitPoints, kLimitPointsPerMerit), kLimitPointsPerMerit, "LP", text);
        }

        // How full the bar is: of the level, or of the next merit at the cap; nothing without a level's worth.
        std::optional<float> ExpDone(const JobSample& s)
        {
            if (AtCap(s)) return static_cast<float>(std::min(s.limitPoints, kLimitPointsPerMerit)) / kLimitPointsPerMerit;
            if (s.expNeeded == 0) return std::nullopt;
            return static_cast<float>(std::min(s.exp, s.expNeeded)) / static_cast<float>(s.expNeeded);
        }
    }

    static_assert(std::size(kJobNames) == kJobSlots);
    const char* JobName(uint8_t job) { return job < std::size(kJobNames) ? kJobNames[job] : ""; }

    std::string JobsText(uint8_t mainJob, uint8_t mainLevel, uint8_t subJob, uint8_t subLevel)
    {
        const std::string main = JobName(mainJob);
        if (main.empty()) return "-";
        std::string text = main + " " + std::to_string(mainLevel);
        if (const std::string sub = JobName(subJob); !sub.empty() && subLevel > 0)
            text += " / " + sub + " " + std::to_string(subLevel);
        return text;
    }

    uint8_t SubLevelUnder(uint8_t mainLevel, uint8_t subLevel)
    {
        return std::min(subLevel, static_cast<uint8_t>(std::max(1, mainLevel / 2)));
    }

    uint32_t Gained(const JobSample& before, const JobSample& after)
    {
        if (before.mainJob != after.mainJob) return 0;
        if (AtCap(before) && AtCap(after))
        {
            // The server sends merits and limit points apart, so a merit can arrive a frame after its points wrapped.
            const uint32_t points = Rise(LimitTotal(before), LimitTotal(after));
            return (points < kLimitPointsPerMerit ? points : 0) + Rise(before.exp, after.exp);
        }
        // The level is 0x01B's and can come a server tick before 0x061's EXP, so a level-up is told by the EXP needed,
        // which rises with every level.
        if (after.expNeeded == before.expNeeded) return Rise(before.exp, after.exp);
        if (after.expNeeded > before.expNeeded && after.mainLevel <= before.mainLevel + 1 && before.expNeeded >= before.exp)
            return before.expNeeded - before.exp + after.exp;
        return 0;
    }

    void ExpTracker::Update(double now, const JobSample& sample, uint32_t who)
    {
        if (now - m_SeenAt > kExpMaxGap || now < m_SeenAt) m_Last.reset();
        m_SeenAt = now;
        if (Unread(sample)) return;
        if (!m_Last || m_Last->mainJob != sample.mainJob || m_Who != who || now - m_LastAt > kExpMaxUnread)
        {
            m_Gains.clear();
            m_Estimates.clear();
        }
        else if (const uint32_t points = Gained(*m_Last, sample); points > 0)
        {
            m_Gains.push_front(Gain{now, points});
            DropOld(now);
            Estimate();
        }
        else if (now - m_CheckedAt >= kExpCheckEvery)
        {
            const size_t before = m_Gains.size();
            DropOld(now);
            if (m_Gains.size() != before) Estimate();
        }
        m_Last   = sample;
        m_Who    = who;
        m_LastAt = now;
    }

    void ExpTracker::DropOld(double now)
    {
        m_CheckedAt = now;
        while (!m_Gains.empty() && now - m_Gains.back().at > kExpOldest) m_Gains.pop_back();
        const auto before = std::ranges::adjacent_find(m_Gains,
            [](const Gain& newer, const Gain& older) { return newer.at - older.at > kExpMaxBreak; });
        if (before != m_Gains.end()) m_Gains.erase(std::next(before), m_Gains.end());
    }

    void ExpTracker::Estimate()
    {
        m_Estimates.clear();
        if (m_Gains.empty()) return;
        const double newest = m_Gains.front().at;
        double used = newest, since = 0.0;
        for (const Gain& gain : m_Gains)
        {
            if (used - gain.at >= kExpJoined)
            {
                const double span = newest - gain.at;
                m_Estimates.push_back(RateEstimate{since * kHour / span,
                    span < kFullWeightUnder ? kFullWeight : span <= kMostWeightUpTo ? kMostWeight : kHalfWeight});
                used = gain.at;
            }
            since += gain.points;
        }
    }

    std::optional<RateRange> RangeOf(std::span<const RateEstimate> estimates)
    {
        if (estimates.empty()) return std::nullopt;
        const double first = estimates.front().amount;
        if (estimates.size() == 1) return RateRange{first * (1.0 - kLoneSpread), first * (1.0 + kLoneSpread), first};
        if (estimates.size() == 2)
        {
            const double second = estimates.back().amount;
            return RateRange{std::min(first, second), std::max(first, second), std::midpoint(first, second)};
        }
        double weight = 0.0, sum = 0.0, squares = 0.0;
        for (const RateEstimate& e : estimates)
        {
            weight += e.weight;
            sum += e.weight * e.amount;
        }
        const double mean = sum / weight;
        for (const RateEstimate& e : estimates) squares += e.weight * (e.amount - mean) * (e.amount - mean);
        const double deviation = std::sqrt(squares / weight);
        return RateRange{std::max(0.0, mean - deviation), mean + deviation, mean};
    }

    std::string RateText(const RateRange& range)
    {
        if (range.high - range.low < 1.0) return "~" + Thousands(std::round(range.middle / kRateStep) * kRateStep);
        // To whole EXP first: 4,000 may have been added up to a hair under it.
        return Thousands(std::floor(std::round(range.low) / kRateStep) * kRateStep) + " - " +
               Thousands(std::ceil(std::round(range.high) / kRateStep) * kRateStep);
    }

    Graph GraphOf(std::span<const RateEstimate> estimates, const RateRange& range)
    {
        double from = range.low, to = range.high;
        for (const RateEstimate& e : estimates)
        {
            from = std::min(from, e.amount);
            to   = std::max(to, e.amount);
        }
        const double span = std::max((to - from) * (1.0 + 2.0 * kGraphRoom), kGraphLeastSpan);
        from              = std::max(0.0, std::midpoint(from, to) - span / 2.0);
        const auto across = [&](double amount) { return static_cast<float>((amount - from) / span); };
        Graph graph{.middle = across(range.middle), .low = across(range.low), .high = across(range.high)};
        for (const RateEstimate& e : estimates) graph.points.push_back(PlotPoint{across(e.amount), static_cast<float>(e.weight)});
        // 100, 200, 500, 1,000, 2,000 and so on.
        double step = kRateStep;
        for (int i = 0; span / step > kGraphMostSteps; ++i) step *= i % 3 == 1 ? 2.5 : 2.0;
        for (double at = std::ceil(from / step) * step; at <= from + span; at += step)
            graph.ticks.push_back(GraphTick{across(at), Thousands(at)});
        return graph;
    }

    std::vector<PartContent> JobParts(const std::optional<JobReport>& job, const WidgetOptions& o, WidgetContent& base)
    {
        if (!job) return {};
        const JobSample& s = job->sample;
        JobSample said     = s;
        if (o.syncedLevel)
        {
            said.mainLevel = s.syncedMainLevel;
            said.subLevel  = s.syncedSubLevel;
        }
        std::vector<PartContent> parts{{WidgetPart::JobJobs, ListOf(Text(JobsAs(said, o.jobText))), o.jobInfoAlign},
            {WidgetPart::JobEarned, ListOf(Text(ExpSaid(s, ExpText::Earned))), o.earnedAlign},
            {WidgetPart::JobToNext, ListOf(Text(ExpSaid(s, ExpText::ToNext))), o.toNextAlign},
            {WidgetPart::JobPercent, ListOf(Text(ExpSaid(s, ExpText::Percent))), o.percentAlign},
            {WidgetPart::JobPerHour, ListOf(PerHourText(RangeOf(job->estimates), "/hr")), o.perHourAlign},
            {WidgetPart::JobChain, job->chain ? ListOf(Text("Chain " + ChainText(*job->chain))) : std::vector<Span>{},
                o.chainAlign},
            {WidgetPart::JobBar, {}}};
        if (const std::optional<float> done = ExpDone(s))
        {
            Span bar = Text("");
            bar.bar  = InlineBar{*done, o.expBarWidth, o.expBarHeight, o.expBarText ? ExpSaid(*o.expBarText == ExpText::Jobs ? said : s, *o.expBarText, o.jobText) : "",
                 o.expBarTextAlign, o.expBarBack, o.expBarFill};
            parts.back().spans.push_back(bar);
        }
        base.hasPopup = true;
        base.figures  = true;
        return parts;
    }

    PopupContent JobPopup(const std::optional<JobReport>& job)
    {
        PopupContent popup;
        if (!job) return popup;
        const JobSample& s = job->sample;
        const std::optional<RateRange> rate = RangeOf(job->estimates);
        popup.title = ListOf(Text("Job and EXP")); // the jobs and levels are on the bar, in the detail font
        PopupSection rows = Section(CardKind::JobExp, "");
        PopupSection efficiency = Section(CardKind::JobEfficiency, "EXP Efficiency");
        efficiency.rows.push_back(Labeled(AtCap(s) ? "Per Hour" : "EXP Per Hour", PerHourText(rate)));
        efficiency.rows.push_back(Labeled("Chain", ChainSpan(job->chain)));
        if (job->estimates.size() >= kGraphLeast)
        {
            PopupRow plot{RowKind::Plot, 0, {}};
            plot.graph = GraphOf(job->estimates, *rate);
            efficiency.rows.push_back(std::move(plot));
        }
        if (AtCap(s))
        {
            rows.rows.push_back(Labeled("Merits", Text(std::to_string(s.merits) + " / " + std::to_string(s.meritsMax))));
            rows.rows.push_back(Labeled("Limit Points", Text(OutOf(s.limitPoints, kLimitPointsPerMerit))));
            if (rate && s.limitMode && s.merits < s.meritsMax)
                rows.rows.push_back(Labeled("Next Merit in",
                    Text(SpanText((kLimitPointsPerMerit - std::min(s.limitPoints, kLimitPointsPerMerit)) * kHour /
                                  rate->middle))));
            if (!s.limitMode) rows.rows.push_back(LineOf("Limit Mode is off, so EXP does not become merits.", Tone::Dim));
        }
        else
        {
            rows.rows.push_back(Labeled("Earned EXP", Text(OutOf(s.exp, s.expNeeded))));
            rows.rows.push_back(Labeled("Til Next Level", Text(Grouped(ToNext(s)))));
            if (rate)
                rows.rows.push_back(Labeled("Next Level in", Text(SpanText(ToNext(s) * kHour / rate->middle))));
            rows.rows.push_back(Labeled("Limit Points", Text(OutOf(s.limitPoints, kLimitPointsPerMerit))));
        }
        popup.sections = ListOf(std::move(rows), std::move(efficiency));
        return popup;
    }
}
