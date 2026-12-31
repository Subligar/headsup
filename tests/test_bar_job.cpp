#include "bar_job.h"
#include "test.h"

#include <cmath>

using namespace headsup;

namespace
{
    constexpr uint8_t kWar = 1, kWhm = 3, kNin = 13;
    constexpr uint32_t kMe = 0x1234, kAnother = 0x5678; // server ids

    JobSample Sample(uint8_t level, uint32_t exp, uint32_t needed)
    {
        JobSample s;
        s.mainJob   = kWar;
        s.mainLevel = level;
        s.subJob    = kNin;
        s.subLevel  = static_cast<uint8_t>(level / 2);
        s.exp       = exp;
        s.expNeeded = needed;
        return s;
    }

    // The plugin updates every frame while the widget shows; a second apart is as sparse as the tests need.
    void Run(ExpTracker& t, double from, double to, const JobSample& s)
    {
        for (double at = from; at <= to; at += 1.0)
            t.Update(at, s, kMe);
    }

    JobSample AtCap(uint32_t merits, uint32_t limitPoints)
    {
        JobSample s   = Sample(kLevelCap, 0, 0);
        s.merits      = merits;
        s.meritsMax   = 10;
        s.limitPoints = limitPoints;
        s.limitMode   = true;
        return s;
    }
}

TEST(jobs_read_as_the_game_abbreviates_them)
{
    CHECK_EQ(JobsText(kWar, 75, kNin, 37), std::string("WAR 75 / NIN 37"));
    CHECK_EQ(JobsText(16, 70, 0, 0), std::string("BLU 70")); // no subjob
    CHECK_EQ(JobsText(18, 60, 7, 0), std::string("PUP 60")); // a subjob not yet leveled
    CHECK_EQ(JobsText(0, 0, 0, 0), std::string("-"));
    CHECK_EQ(JobName(22), "RUN");
    CHECK_EQ(JobName(23), "");
}

TEST(exp_gained_counts_within_a_level_and_across_a_level_up)
{
    CHECK_EQ(Gained(Sample(30, 1000, 7600), Sample(30, 1300, 7600)), 300u);
    CHECK_EQ(Gained(Sample(30, 7400, 7600), Sample(31, 150, 8000)), 350u); // 200 to finish 30, then 150 into 31
}

TEST(nothing_counts_for_a_death_a_job_change_a_level_lost_or_two_levels_at_once)
{
    CHECK_EQ(Gained(Sample(30, 1300, 7600), Sample(30, 1000, 7600)), 0u);
    JobSample whm = Sample(30, 1300, 7600);
    whm.mainJob   = kWhm;
    CHECK_EQ(Gained(Sample(30, 1000, 7600), whm), 0u);
    CHECK_EQ(Gained(Sample(31, 100, 8000), Sample(30, 7500, 7600)), 0u);
    CHECK_EQ(Gained(Sample(30, 1000, 7600), Sample(32, 100, 8400)), 0u);
}

// The level comes from 0x01B and the EXP from 0x061, which the server sends last on a level-up or a level lost, at
// times a tick later. Levels 30, 31, 74 and 75 need 5,700, 5,800, 40,000 and 42,000 EXP (Phoenix's exp_base).
TEST(a_level_that_arrives_before_its_exp_counts_only_the_exp_earned)
{
    CHECK_EQ(Gained(Sample(30, 5600, 5700), Sample(31, 5600, 5700)) + Gained(Sample(31, 5600, 5700), Sample(31, 100, 5800)),
        200u);
    CHECK_EQ(Gained(Sample(74, 39900, 40000), Sample(75, 39900, 40000)) +
                 Gained(Sample(75, 39900, 40000), Sample(75, 100, 42000)),
        0u); // limit points take over at the cap, so the 200 is not seen
    CHECK_EQ(Gained(Sample(31, 100, 5800), Sample(30, 100, 5800)) + Gained(Sample(30, 100, 5800), Sample(30, 5300, 5700)),
        0u); // a death that takes a level
}

TEST(at_the_cap_limit_points_count_and_a_merit_is_ten_thousand_of_them)
{
    CHECK_EQ(Gained(AtCap(3, 9800), AtCap(4, 200)), 400u);
    CHECK_EQ(Gained(AtCap(4, 200), AtCap(4, 650)), 450u);
    CHECK_EQ(Gained(AtCap(4, 650), AtCap(3, 650)), 0u);     // a merit spent
    CHECK_EQ(Gained(AtCap(10, 9999), AtCap(10, 9999)), 0u); // at the merit cap
}

TEST(exp_per_hour_is_taken_over_the_last_hour_after_a_minute_of_it)
{
    ExpTracker t;
    Run(t, 0.0, 29.0, Sample(30, 1000, 7600));
    Run(t, 30.0, 89.0, Sample(30, 1300, 7600));
    CHECK(!t.PerHour(50.0).has_value()); // under a minute tracked
    Run(t, 90.0, 700.0, Sample(30, 1600, 7600));
    CHECK_EQ(*t.PerHour(120.0), 600.0 * 3600.0 / 120.0); // under an hour, the time tracked divides
    CHECK_EQ(*t.PerHour(700.0), 600.0 * 3600.0 / 700.0); // the gain at 30 s, 11 minutes old, still counts
    Run(t, 701.0, 3690.0, Sample(30, 1600, 7600));
    CHECK_EQ(*t.PerHour(3690.0), 300.0 * 3600.0 / 3600.0); // the gain at 30 s, 61 minutes old, does not
    Run(t, 3691.0, 3700.0, Sample(30, 1600, 7600));
    CHECK(!t.PerHour(3700.0).has_value()); // nothing in the last hour
}

TEST(exp_per_hour_is_rounded_to_tens_under_600_to_fifties_under_1200_and_to_hundreds_from_there)
{
    CHECK_EQ(RoundedRate(594.0), 590u);
    CHECK_EQ(RoundedRate(595.0), 600u);
    CHECK_EQ(RoundedRate(600.0), 600u);
    CHECK_EQ(RoundedRate(1174.0), 1150u);
    CHECK_EQ(RoundedRate(1175.0), 1200u);
    CHECK_EQ(RoundedRate(1249.0), 1200u);
    CHECK_EQ(RoundedRate(1250.0), 1300u);
}

TEST(a_job_change_starts_the_rate_again)
{
    ExpTracker t;
    Run(t, 0.0, 99.0, Sample(30, 1000, 7600));
    Run(t, 100.0, 199.0, Sample(30, 2000, 7600));
    JobSample whm = Sample(20, 500, 3000);
    whm.mainJob   = kWhm;
    Run(t, 200.0, 249.0, whm);
    CHECK(!t.PerHour(230.0).has_value());
    whm.exp = 800;
    Run(t, 250.0, 300.0, whm);
    CHECK_EQ(*t.PerHour(300.0), 300.0 * 3600.0 / 100.0);
}

TEST(a_gap_between_updates_counts_for_nothing)
{
    ExpTracker t;
    t.Update(0.0, Sample(30, 1000, 7600), kMe);
    t.Update(1.0, Sample(30, 1100, 7600), kMe);
    t.Update(2.0, Sample(30, 1200, 7600), kMe);
    CHECK_EQ(*t.PerHour(60.0), 200.0 * 3600.0 / 60.0); // gains come a second apart
    t.Update(500.0, Sample(30, 5200, 7600), kMe);      // the widget was off: 4,000 EXP are not a spike
    CHECK(!t.PerHour(500.0).has_value());
    CHECK(!t.PerHour(570.0).has_value());
    t.Update(501.0, Sample(30, 5300, 7600), kMe);
    CHECK_EQ(*t.PerHour(560.0), 100.0 * 3600.0 / 60.0);
}

TEST(another_character_on_the_same_job_and_level_starts_the_rate_again)
{
    ExpTracker t;
    t.Update(0.0, Sample(30, 1000, 7600), kMe);
    t.Update(1.0, Sample(30, 1500, 7600), kMe);
    t.Update(2.0, Sample(30, 6000, 7600), kAnother);
    CHECK(!t.PerHour(70.0).has_value());
}

// What the tracker gets through a zone change: the job with nothing read, then no job at all (the frames the plugin
// is not in game for send that with no id), then the job with nothing read again.
void Unread(ExpTracker& t, double from, double to, const JobSample& last = Sample(0, 0, 0))
{
    JobSample none;
    for (double at = from; at < to; at += 1.0)
        at < from + 3.0 ? t.Update(at, Sample(0, 0, 0), kMe) : t.Update(at, none, 0);
    t.Update(to, last, kMe);
}

TEST(a_zone_change_keeps_the_rate)
{
    ExpTracker t;
    Run(t, 0.0, 29.0, Sample(30, 1000, 7600));
    Run(t, 30.0, 99.0, Sample(30, 1300, 7600));
    Unread(t, 100.0, 115.0);
    Run(t, 116.0, 149.0, Sample(30, 1300, 7600));
    Run(t, 150.0, 200.0, Sample(30, 1600, 7600));
    CHECK_EQ(t.PerHour(200.0).value_or(0.0), 600.0 * 3600.0 / 200.0);
}

TEST(a_zone_change_is_not_a_gain)
{
    ExpTracker t;
    Run(t, 0.0, 9.0, Sample(1, 300, 500));
    Unread(t, 10.0, 25.0);
    Run(t, 26.0, 120.0, Sample(1, 300, 500));
    CHECK(!t.PerHour(120.0).has_value());
}

TEST(a_level_with_its_exp_emptied_is_not_a_gain)
{
    ExpTracker t;
    Run(t, 0.0, 9.0, Sample(20, 3000, 5000));
    Unread(t, 10.0, 25.0, Sample(20, 0, 0));
    Run(t, 26.0, 120.0, Sample(20, 3000, 5000));
    CHECK(!t.PerHour(120.0).has_value());
}

TEST(exp_gained_while_unread_counts_once)
{
    ExpTracker t;
    Run(t, 0.0, 29.0, Sample(30, 1000, 7600));
    Unread(t, 30.0, 45.0);
    Run(t, 46.0, 120.0, Sample(30, 1250, 7600));
    CHECK_EQ(t.PerHour(120.0).value_or(0.0), 250.0 * 3600.0 / 120.0);
}

TEST(unread_for_too_long_starts_the_rate_again)
{
    ExpTracker t;
    Run(t, 0.0, 9.0, Sample(30, 1000, 7600));
    Run(t, 10.0, 29.0, Sample(30, 1200, 7600));
    const double back = 30.0 + kExpMaxUnread + 1.0;
    Run(t, 30.0, back - 1.0, Sample(0, 0, 0)); // the title screen, or a load that never ends
    Run(t, back, back + 100.0, Sample(30, 1500, 7600));
    CHECK(!t.PerHour(back + 100.0).has_value());
}

TEST(limit_points_emptied_at_the_cap_are_not_a_gain)
{
    JobSample capped  = AtCap(0, 5000);
    capped.expNeeded  = 42000;
    JobSample emptied = Sample(kLevelCap, 0, 42000); // 0x061 has come and 0x063, with the merits, has not
    ExpTracker t;
    Run(t, 0.0, 9.0, capped);
    Run(t, 10.0, 12.0, emptied);
    Run(t, 13.0, 120.0, capped);
    CHECK(!t.PerHour(120.0).has_value());
}

// The zone-out's first frames, as logged on the test client: the level reads 0 while everything else still reads.
TEST(a_level_emptied_before_the_rest_is_skipped)
{
    JobSample capped = AtCap(0, 5000);
    capped.expNeeded = 42000;
    JobSample noLevel = capped;
    noLevel.mainLevel = 0;
    ExpTracker t;
    Run(t, 0.0, 9.0, capped);
    Run(t, 10.0, 12.0, noLevel);
    capped.limitPoints = 5400;
    Run(t, 13.0, 120.0, capped);
    CHECK_EQ(t.PerHour(120.0).value_or(0.0), 400.0 * 3600.0 / 120.0);
}

TEST(the_widget_off_and_then_a_zone_change_starts_again)
{
    ExpTracker t;
    Run(t, 0.0, 10.0, Sample(30, 1000, 7600));
    t.Update(100.0, Sample(0, 0, 0), kMe);
    Run(t, 101.0, 200.0, Sample(30, 2000, 7600));
    CHECK(!t.PerHour(200.0).has_value());
}

TEST(another_character_after_a_zone_change_starts_again)
{
    ExpTracker t;
    Run(t, 0.0, 9.0, Sample(30, 1000, 7600));
    Run(t, 10.0, 29.0, Sample(30, 1200, 7600));
    Unread(t, 30.0, 45.0);
    for (double at = 46.0; at <= 146.0; at += 1.0)
        t.Update(at, Sample(30, 1200, 7600), kAnother);
    CHECK(!t.PerHour(146.0).has_value());
}

TEST(another_job_after_a_zone_change_starts_again)
{
    ExpTracker t;
    Run(t, 0.0, 9.0, Sample(30, 1000, 7600));
    Run(t, 10.0, 29.0, Sample(30, 1200, 7600));
    Unread(t, 30.0, 45.0);
    JobSample whm = Sample(30, 1200, 7600);
    whm.mainJob   = kWhm;
    Run(t, 46.0, 146.0, whm);
    CHECK(!t.PerHour(146.0).has_value());
}

TEST(a_merit_arriving_after_its_limit_points_wrapped_is_not_a_gain)
{
    CHECK_EQ(Gained(AtCap(3, 200), AtCap(4, 200)), 0u);
}

TEST(reaching_the_cap_counts_the_last_levels_exp)
{
    CHECK_EQ(Gained(Sample(74, 37400, 40000), Sample(kLevelCap, 100, 42000)), 2700u);
}

TEST(the_cap_counts_limit_points_with_limit_mode_off)
{
    JobSample off = AtCap(1, 100);
    off.limitMode = false;
    JobSample later = off;
    later.limitPoints = 600;
    CHECK_EQ(Gained(off, later), 500u);
}

TEST(exp_per_hour_is_taken_at_the_last_whole_second_so_its_figure_changes_once_a_second)
{
    ExpTracker t;
    Run(t, 0.0, 29.0, Sample(30, 1000, 7600));
    Run(t, 30.0, 130.0, Sample(30, 1300, 7600));
    for (const double now : {130.0, 130.25, 130.5, 130.99})
        CHECK_EQ(*t.PerHour(now), 300.0 * 3600.0 / 130.0);
    CHECK_EQ(*t.PerHour(131.0), 300.0 * 3600.0 / 131.0);
    // A gain inside the second counts from the next one, and the gain at 30 s leaves the window a whole second late.
    t.Update(130.5, Sample(30, 1400, 7600), kMe);
    CHECK_EQ(*t.PerHour(130.75), 300.0 * 3600.0 / 130.0);
    CHECK_EQ(*t.PerHour(131.0), 400.0 * 3600.0 / 131.0);
    Run(t, 131.0, 3630.0, Sample(30, 1400, 7600));
    t.Update(3630.5, Sample(30, 1400, 7600), kMe);
    CHECK_EQ(*t.PerHour(3630.5), 400.0 * 3600.0 / 3600.0);
}

TEST(each_exp_button_says_its_own_text_and_at_the_cap_the_limit_points_and_merits)
{
    // What a part says, with the widget's defaults.
    const auto said = [](const JobReport& job, WidgetPart which) {
        WidgetContent base;
        for (const PartContent& part : JobParts(job, WidgetOptions{}, base))
            if (part.part == which) return part.spans.empty() ? std::string() : part.spans.front().text;
        return std::string("no such part");
    };
    const JobReport level30{Sample(30, 12345, 20000), std::nullopt};
    CHECK_EQ(said(level30, WidgetPart::JobEarned), "12,345 / 20,000 EXP");
    CHECK_EQ(said(level30, WidgetPart::JobToNext), "7,655 til next level");
    CHECK_EQ(said(level30, WidgetPart::JobPercent), "61%");
    // At the cap the points are limit points, and what is left to the next is the merits.
    const JobReport capped{AtCap(3, 4000), std::nullopt};
    CHECK_EQ(said(capped, WidgetPart::JobEarned), "4,000 / 10,000 LP");
    CHECK_EQ(said(capped, WidgetPart::JobToNext), "3 merits");
    CHECK_EQ(said(capped, WidgetPart::JobPercent), "40%");
    // A percent is never rounded up to a level not reached.
    CHECK_EQ(said(JobReport{Sample(30, 19999, 20000), std::nullopt}, WidgetPart::JobPercent), "99%");
}

TEST(exp_per_hour_says_the_rate_or_a_dash_until_there_is_one)
{
    const auto said = [](const JobReport& job) {
        WidgetContent base;
        for (const PartContent& part : JobParts(job, WidgetOptions{}, base))
            if (part.part == WidgetPart::JobPerHour) return part.spans.front().text;
        return std::string("no such part");
    };
    CHECK_EQ(said(JobReport{Sample(30, 12345, 20000), 1840.4, std::nullopt}), "1,800/hr");
    CHECK_EQ(said(JobReport{Sample(30, 12345, 20000), std::nullopt, std::nullopt}), "-");
}

TEST(the_chain_part_says_its_number_and_time_left_and_nothing_without_one)
{
    const auto said = [](std::optional<ChainNow> chain) {
        WidgetContent base;
        for (const PartContent& part : JobParts(JobReport{Sample(30, 12345, 20000), std::nullopt, chain}, WidgetOptions{}, base))
            if (part.part == WidgetPart::JobChain) return part.spans.empty() ? std::string() : part.spans.front().text;
        return std::string("no such part");
    };
    CHECK_EQ(said(ChainNow{3, 80, false}), "Chain 3 (1:20)");
    CHECK_EQ(said(ChainNow{3, 80, true}), "Chain 3 (~1:20)");
    CHECK_EQ(said(ChainNow{0, 200, false}), "Chain 0 (3:20)");
    CHECK_EQ(said(ChainNow{5, 9, false}), "Chain 5 (0:09)");
    CHECK_EQ(said(std::nullopt), "");
}

TEST(the_pop_out_puts_the_rate_and_chain_in_an_exp_efficiency_card_under_the_first_below_the_cap_and_at_it)
{
    // A card's labeled rows as label and value.
    const auto pairs = [](const PopupSection& card) {
        std::vector<std::pair<std::string, std::string>> rows;
        for (const PopupRow& row : card.rows)
            if (row.kind == RowKind::Pair) rows.emplace_back(row.cells.front().text.front().text, row.cells.back().text.front().text);
        return rows;
    };
    const std::optional<ChainNow> chain = ChainNow{3, 80, false};
    for (const JobSample& sample : {Sample(30, 12345, 20000), AtCap(3, 4000)})
    {
        const PopupContent popup = JobPopup(JobReport{sample, 1840.4, chain});
        CHECK_EQ(popup.sections.size(), static_cast<size_t>(2));
        CHECK(popup.sections[0].card == CardKind::JobExp && popup.sections[1].card == CardKind::JobEfficiency);
        const auto efficiency = pairs(popup.sections[1]);
        CHECK_EQ(efficiency.size(), static_cast<size_t>(2));
        CHECK_EQ(efficiency[0].second, std::string("1,800")); // as the panel's part says it
        CHECK((efficiency[1] == std::pair{std::string("Chain "), std::string("3 (1:20)")}));
        for (const auto& [label, value] : pairs(popup.sections[0]))
            CHECK(label.find("Per Hour") == std::string::npos && label != "Chain ");
    }
    const PopupContent none = JobPopup(JobReport{Sample(30, 12345, 20000), std::nullopt, std::nullopt});
    CHECK((pairs(none.sections[1]).back() == std::pair{std::string("Chain "), std::string("-")}));
}

TEST(next_level_in_goes_by_the_rate_before_it_is_rounded)
{
    const PopupContent popup = JobPopup(JobReport{Sample(30, 12345, 20000), 1840.4, std::nullopt});
    std::string said = "none";
    for (const PopupRow& row : popup.sections[0].rows)
        if (row.kind == RowKind::Pair && row.cells.front().text.front().text == "Next Level in ") said = row.cells.back().text.front().text;
    // 7,655 EXP at 1,840.4 an hour is 14,974 seconds; at the 1,800 shown it would be 4h 15m.
    CHECK_EQ(said, std::string("4h 09m"));
}

namespace
{
    // Gains of 100, 200 and 100 EXP at minutes 0, 10 and 20, the samples running on to now.
    ExpTracker ThreeGains(double now)
    {
        ExpTracker t;
        Run(t, -60.0, -1.0, Sample(30, 1000, 7600));
        Run(t, 0.0, 599.0, Sample(30, 1100, 7600));
        Run(t, 600.0, 1199.0, Sample(30, 1300, 7600));
        Run(t, 1200.0, now, Sample(30, 1400, 7600));
        return t;
    }

    bool Near(const PlotPoint& p, double x, double y) { return std::fabs(p.x - x) < 1e-5 && std::fabs(p.y - y) < 1e-5; }
}

TEST(the_plot_puts_each_gain_along_the_time_since_the_first_and_up_the_total_earned)
{
    const std::vector<PlotPoint> points = ThreeGains(1800.0).Plot(1800.0);
    CHECK_EQ(points.size(), static_cast<size_t>(3));
    CHECK(Near(points[0], 0.0, 1.0 / 4.0) && Near(points[1], 1.0 / 3.0, 3.0 / 4.0) && Near(points[2], 2.0 / 3.0, 1.0));
    // Read again within the same 15 seconds, it is the same, so the pop-out is not built again.
    CHECK(ThreeGains(1810.0).Plot(1810.0) == points);
}

TEST(the_plot_leaves_out_a_gain_over_an_hour_old_and_starts_an_hour_ago)
{
    const std::vector<PlotPoint> points = ThreeGains(3660.0).Plot(3660.0);
    CHECK_EQ(points.size(), static_cast<size_t>(2));
    // From minute 1: the gains at minutes 10 and 20, 200 of the 300 EXP, then all of it.
    CHECK(Near(points[0], 540.0 / 3600.0, 2.0 / 3.0) && Near(points[1], 1140.0 / 3600.0, 1.0));
}

TEST(the_plot_of_one_gain_is_one_point_and_of_none_nothing)
{
    ExpTracker t;
    Run(t, 0.0, 59.0, Sample(30, 1000, 7600));
    CHECK(t.Plot(59.0).empty());
    Run(t, 60.0, 120.0, Sample(30, 1100, 7600));
    CHECK_EQ(t.Plot(120.0).size(), static_cast<size_t>(1));
}

TEST(a_gain_just_after_the_plots_step_ends_it_and_the_rest_move_left)
{
    ExpTracker t = ThreeGains(1804.0);
    Run(t, 1805.0, 1810.0, Sample(30, 1500, 7600)); // 100 more 5 seconds into the step that starts at 1800
    const std::vector<PlotPoint> points = t.Plot(1810.0);
    CHECK_EQ(points.size(), static_cast<size_t>(4));
    CHECK(Near(points[3], 1.0, 1.0) && Near(points[1], 600.0 / 1805.0, 3.0 / 5.0));
}

TEST(job_text_puts_the_jobs_and_levels_in_the_order_it_names)
{
    const auto said = [](JobSample sample, JobText text) {
        WidgetOptions o;
        o.jobText = text;
        WidgetContent base;
        for (const PartContent& part : JobParts(JobReport{sample, std::nullopt}, o, base))
            if (part.part == WidgetPart::JobJobs) return part.spans.front().text;
        return std::string("no jobs part");
    };
    const JobSample s = Sample(30, 0, 1000); // WAR 30 / NIN 15
    CHECK_EQ(said(s, JobText::MainSub), "WAR 30 / NIN 15");
    CHECK_EQ(said(s, JobText::Main), "WAR 30");
    CHECK_EQ(said(s, JobText::LevelFirst), "30 WAR / NIN");
    // Without a subjob, the main job alone.
    JobSample alone = s;
    alone.subLevel  = 0;
    CHECK_EQ(said(alone, JobText::LevelFirst), "30 WAR");
    CHECK_EQ(said(alone, JobText::MainSub), "WAR 30");
}

TEST(the_exp_bar_is_its_set_size_filled_with_the_text_bar_text_picks_in_its_middle)
{
    const JobReport level30{Sample(30, 12345, 20000), std::nullopt};
    const auto bar = [&](std::optional<ExpText> text) {
        WidgetOptions o;
        o.expBarWidth  = 150;
        o.expBarHeight = 12;
        o.expBarText   = text;
        WidgetContent base;
        for (const PartContent& part : JobParts(level30, o, base))
            if (part.part == WidgetPart::JobBar) return *part.spans.front().bar;
        return InlineBar{};
    };
    const InlineBar none = bar(std::nullopt);
    CHECK(none.width == 150 && none.height == 12 && none.text.empty());
    CHECK(std::fabs(none.done - 12345.0f / 20000.0f) < 1e-6f);
    CHECK_EQ(bar(ExpText::Earned).text, "12,345 / 20,000 EXP");
    CHECK_EQ(bar(ExpText::ToNext).text, "7,655 til next level");
    CHECK_EQ(bar(ExpText::Percent).text, "61%");
    // Job Text on the bar: the jobs as Job Text says them, whatever Job Info shows.
    CHECK_EQ(bar(ExpText::Jobs).text, "WAR 30 / NIN 15");
}

TEST(the_exp_bars_text_says_the_jobs_as_job_text_writes_them_and_lines_up_as_bar_text_alignment_says)
{
    const JobReport level30{Sample(30, 12345, 20000), std::nullopt};
    WidgetOptions o;
    o.expBarText = ExpText::Jobs;
    o.jobText    = JobText::LevelFirst;
    const auto bar = [&] {
        WidgetContent base;
        for (const PartContent& part : JobParts(level30, o, base))
            if (part.part == WidgetPart::JobBar) return *part.spans.front().bar;
        return InlineBar{};
    };
    CHECK_EQ(bar().text, "30 WAR / NIN");
    CHECK(bar().align == Align::Center);
    o.expBarTextAlign = Align::Left;
    CHECK(bar().align == Align::Left);
}

TEST(the_job_widget_lays_out_its_jobs_exp_and_bar_as_its_design_says)
{
    const JobReport level30{Sample(30, 12345, 20000), std::nullopt};
    const auto shown = [&](std::string_view design) {
        WidgetContent base;
        base.shown = true;
        std::vector<PartContent> parts = JobParts(level30, WidgetOptions{}, base);
        return ComposeContent(DesignFrom(BarWidget::Job, design), std::move(parts), base);
    };
    // The default: the jobs over the EXP to the next level, the bar after it.
    const WidgetContent w = shown("");
    CHECK(w.title.size() == 1 && w.title[0].text == "WAR 30 / NIN 15");
    CHECK(w.subtitle.size() == 3 && w.subtitle[0].text == "7,655 til next level" && w.subtitle[2].bar);
    CHECK(w.hasPopup && w.figures);
    // The bar first, then the percent and the earned EXP, on one line.
    const WidgetContent first = shown("bar percent earned | -jobs");
    std::string line;
    for (const Span& span : first.title)
        line += span.text;
    CHECK(first.title.front().bar && line.find("61%") < line.find("12,345 / 20,000 EXP") && line.ends_with("EXP"));
    CHECK(first.subtitle.empty());
}

TEST(each_job_widget_text_lines_up_on_its_own_and_texts_of_one_alignment_on_a_line_are_one_run)
{
    const JobReport level30{Sample(30, 12345, 20000), 1200.0, ChainNow{2, 40, false}};
    const auto shown = [&](std::string_view design, Align jobs, Align earned, Align toNext, Align percent,
                           Align perHour = Align::Left, Align chain = Align::Left) {
        WidgetOptions o;
        o.jobInfoAlign = jobs;
        o.earnedAlign  = earned;
        o.toNextAlign  = toNext;
        o.percentAlign = percent;
        o.perHourAlign = perHour;
        o.chainAlign   = chain;
        WidgetContent base;
        base.shown = true;
        return ComposeContent(DesignFrom(BarWidget::Job, design), JobParts(level30, o, base), base);
    };
    // Each run of a line: where it starts, its alignment and its text, its two-space gap left on.
    const auto runs = [](const std::vector<Span>& line) {
        std::string said;
        for (const Span& span : line)
        {
            if (span.align) said += std::string("[") + "LCR"[static_cast<int>(*span.align)] + "]";
            said += span.bar ? "<bar>" : span.text;
        }
        return said;
    };
    // The default: every text at the left, one run a line, the bar with the text before it.
    const WidgetContent plain = shown("jobs | tonext bar", Align::Left, Align::Left, Align::Left, Align::Left);
    CHECK_EQ(runs(plain.title), "[L]WAR 30 / NIN 15");
    CHECK_EQ(runs(plain.subtitle), "[L]7,655 til next level  <bar>");
    // Left, right and left again: the two at the left one run, in the design's order, two spaces apart.
    const WidgetContent split = shown("jobs percent earned | tonext", Align::Left, Align::Left, Align::Left, Align::Right);
    CHECK_EQ(runs(split.title), "[L]WAR 30 / NIN 15  12,345 / 20,000 EXP[R]  61%");
    // A bar with no text before it goes with the text after it; one of each alignment makes three runs.
    const WidgetContent three = shown("bar earned tonext percent | jobs", Align::Left, Align::Right, Align::Center, Align::Left);
    CHECK_EQ(runs(three.title), "[L]61%[C]  7,655 til next level[R]  <bar>  12,345 / 20,000 EXP");
    CHECK_EQ(runs(three.subtitle), "[L]WAR 30 / NIN 15");
    // The rate and the chain line up on their own too.
    const WidgetContent rate = shown("jobs perhour chain | tonext", Align::Left, Align::Left, Align::Left, Align::Left,
                                     Align::Right, Align::Center);
    CHECK_EQ(runs(rate.title), "[L]WAR 30 / NIN 15[C]  Chain 2 (0:40)[R]  1,200/hr");
    // A line of the bar alone has no alignment of its own: the widget's lines it up.
    CHECK_EQ(runs(shown("jobs | bar", Align::Right, Align::Left, Align::Left, Align::Left).subtitle), "<bar>");
}

TEST(the_exp_bar_takes_its_custom_background_and_fill_colors_and_the_themes_without_them)
{
    const JobReport level30{Sample(30, 12345, 20000), std::nullopt};
    WidgetOptions o;
    const auto bar = [&] {
        WidgetContent base;
        for (const PartContent& part : JobParts(level30, o, base))
            if (part.part == WidgetPart::JobBar) return *part.spans.front().bar;
        return InlineBar{};
    };
    CHECK(!bar().back && !bar().fill);
    o.expBarBack = 0x40FFFFFFu;
    o.expBarFill = 0xFF20C040u;
    CHECK(bar().back == 0x40FFFFFFu && bar().fill == 0xFF20C040u);
}

// Phoenix's SUBJOB_RATIO 1 (battle_entity.cpp SetSLevel): the subjob at most half the main job, and 1 under a level 1.
TEST(a_subjobs_level_is_its_own_up_to_half_the_main_jobs)
{
    CHECK_EQ(SubLevelUnder(30, 10), 10);
    CHECK_EQ(SubLevelUnder(30, 29), 15);
    CHECK_EQ(SubLevelUnder(75, 75), 37);
    CHECK_EQ(SubLevelUnder(1, 5), 1);
    CHECK_EQ(SubLevelUnder(30, 0), 0); // no subjob
}

TEST(use_synced_level_says_the_levels_you_play_at_and_off_your_jobs_own)
{
    // WAR 30 / NIN 15, synced to 20.
    JobSample s       = Sample(30, 12345, 20000);
    s.syncedMainLevel = 20;
    s.syncedSubLevel  = 10;
    WidgetOptions o;
    o.expBarText = ExpText::Jobs;
    const auto said = [&](WidgetPart which) {
        WidgetContent base;
        for (const PartContent& part : JobParts(JobReport{s, std::nullopt}, o, base))
            if (part.part == which) return which == WidgetPart::JobBar ? part.spans.front().bar->text : part.spans.front().text;
        return std::string("no such part");
    };
    CHECK_EQ(said(WidgetPart::JobJobs), "WAR 30 / NIN 15");
    CHECK_EQ(said(WidgetPart::JobBar), "WAR 30 / NIN 15");
    o.syncedLevel = true;
    CHECK_EQ(said(WidgetPart::JobJobs), "WAR 20 / NIN 10");
    CHECK_EQ(said(WidgetPart::JobBar), "WAR 20 / NIN 10");
    // The EXP is your job's own, whichever levels are said.
    CHECK_EQ(said(WidgetPart::JobEarned), "12,345 / 20,000 EXP");
    // A capped job synced down still earns limit points.
    JobSample capped       = AtCap(3, 4000);
    capped.syncedMainLevel = 30;
    s                      = capped;
    CHECK_EQ(said(WidgetPart::JobEarned), "4,000 / 10,000 LP");
}
