#include "bar_look.h"
#include "fish_bar.h"
#include "plate_template.h"
#include "rml_session.h"
#include "test.h"

#include <RmlUi/Core.h>

#include <cmath>

using namespace headsup;

TEST(a_hooked_fish_shows_the_bar_as_the_game_draws_it_against_its_full_stamina)
{
    // Read from the game during a fight (2026-10-31): full 2277, a hit took it to 1445 and the drawn bar eased down.
    CHECK(FishShare(FishStamina{2277, 1445, 1710}) == std::optional<float>{1710.0f / 2277.0f});
    CHECK(FishShare(FishStamina{2277, 2277, 2277}) == std::optional<float>{1.0f});
    // Landed: what is left of the record after the catch draws nothing left.
    CHECK(FishShare(FishStamina{2277, 0, 0}) == std::optional<float>{0.0f});
    CHECK(FishShare(FishStamina{2277, 2500, 2400}) == std::optional<float>{1.0f});
    CHECK(!FishShare(FishStamina{0, 100, 100}).has_value());
}

TEST(a_fish_with_no_stamina_left_is_spent_before_its_bar_eases_down)
{
    // The record holds the real stamina beside the bar the game eases down to it (LESSONS.md, the fishing fight).
    CHECK(!FishSpent(FishStamina{2277, 1445, 1710}));
    CHECK(FishSpent(FishStamina{2277, 0, 300}));
    CHECK(!FishSpent(FishStamina{2277, 1, 1}));
    CHECK(!FishSpent(FishStamina{0, 0, 0}));
}

TEST(only_a_fish_on_the_line_counts_as_hooked)
{
    CHECK(FishHooked(57) && FishHooked(38));
    for (const uint32_t status : {0u, 56u, 58u, 62u, 43u, 50u})
        CHECK(!FishHooked(status));
}

TEST(a_hook_and_then_a_feeling_say_what_is_on_the_line)
{
    // Phoenix's FISHMESSAGEOFFSET_ numbers past the zone's first fishing message (fishingutils.h).
    FishCatch fish;
    ReadFishMessage(fish, 0x08);
    CHECK(fish.size == FishSize::Small && !fish.feeling);
    ReadFishMessage(fish, 0x2A);
    CHECK(fish.size == FishSize::Small && fish.feeling == FishFeeling::Bad);
    // The next bite starts again.
    ReadFishMessage(fish, 0x32);
    CHECK(fish.size == FishSize::Large && !fish.feeling);
    ReadFishMessage(fish, 0x2B);
    CHECK(fish.feeling == FishFeeling::Terrible);
    const std::pair<uint16_t, FishSize> sizes[] = {{0x08, FishSize::Small}, {0x32, FishSize::Large},
        {0x33, FishSize::Item}, {0x34, FishSize::Monster}};
    for (const auto& [message, size] : sizes)
    {
        ReadFishMessage(fish, message);
        CHECK(fish.size == size);
    }
    const std::pair<uint16_t, FishFeeling> feelings[] = {{0x29, FishFeeling::Good}, {0x2A, FishFeeling::Bad},
        {0x2B, FishFeeling::Terrible}, {0x2C, FishFeeling::LowSkill}, {0x2D, FishFeeling::VeryLowSkill},
        {0x2E, FishFeeling::ExtremelyLowSkill}, {0x36, FishFeeling::Epic},
        {0x35, FishFeeling::Good}}; // the keen angler's sense comes only in place of a good feeling, and names the fish
    for (const auto& [message, feeling] : feelings)
    {
        ReadFishMessage(fish, message);
        CHECK(fish.feeling == feeling);
    }
    // The catch's own messages and the rest leave it as it is.
    const FishCatch before = fish;
    for (const uint16_t message : {0x00, 0x04, 0x06, 0x07, 0x27, 0x28, 0x40, 0x3FF})
        ReadFishMessage(fish, message);
    CHECK(fish == before);
}

TEST(the_fish_line_shows_what_is_known_of_the_catch)
{
    CHECK_EQ(FishLine("${size|fish} $feeling", FishCatch{}), "Fish ");
    CHECK_EQ(FishLine("${size|fish} $feeling", FishCatch{FishSize::Small, FishFeeling::Good}), "Small Fish Good Feeling");
    CHECK_EQ(FishLine("$size", FishCatch{FishSize::Large, std::nullopt}), "Large Fish");
    CHECK_EQ(FishLine("$size", FishCatch{FishSize::Item, std::nullopt}), "Item");
    CHECK_EQ(FishLine("$size", FishCatch{FishSize::Monster, std::nullopt}), "Monster");
    CHECK_EQ(FishLine("$feeling", FishCatch{FishSize::Small, FishFeeling::ExtremelyLowSkill}), "Extremely Low Skill");
    // A bad feeling is the only warning of a line about to snap, a terrible one of a rod about to break.
    const FishCatch bad{FishSize::Large, FishFeeling::Bad}, terrible{FishSize::Large, FishFeeling::Terrible};
    CHECK_EQ(FishLine("$linesnap$rodbreak", bad), "Line Break");
    CHECK_EQ(FishLine("$linesnap$rodbreak", terrible), "Rod Break");
    CHECK_EQ(FishLine("$linesnap$rodbreak", FishCatch{FishSize::Large, FishFeeling::Good}), "");
    CHECK_EQ(FishLine("$fish!", bad), "Fish!");
    // A nameplate's tags show nothing here.
    CHECK_EQ(FishLine("$name $fish", bad), " Fish");
    CHECK(FishBarTags() == (std::vector<Tag>{Tag::Fish, Tag::FishSize, Tag::Feeling, Tag::LineSnap, Tag::RodBreak}));
}

TEST(the_bar_takes_the_color_of_the_catch_its_rod_and_line_first)
{
    Settings s;
    CHECK(!FishFill(s, FishCatch{}));
    CHECK(FishFill(s, FishCatch{FishSize::Small, FishFeeling::Good}) == ToArgb(s.fishSmallColor));
    CHECK(FishFill(s, FishCatch{FishSize::Large, std::nullopt}) == ToArgb(s.fishLargeColor));
    CHECK(FishFill(s, FishCatch{FishSize::Item, std::nullopt}) == ToArgb(s.fishItemColor));
    CHECK(FishFill(s, FishCatch{FishSize::Monster, FishFeeling::Good}) == ToArgb(s.fishMonsterColor));
    CHECK(FishFill(s, FishCatch{FishSize::Monster, FishFeeling::Bad}) == ToArgb(s.fishLineColor));
    CHECK(FishFill(s, FishCatch{FishSize::Small, FishFeeling::Terrible}) == ToArgb(s.fishRodColor));
    // Line snaps orange, rod breaks red and monsters purple, by default.
    CHECK(Channel(ToArgb(s.fishLineColor), kRedShift) > Channel(ToArgb(s.fishLineColor), kGreenShift) &&
          Channel(ToArgb(s.fishLineColor), kGreenShift) > Channel(ToArgb(s.fishLineColor), kBlueShift));
    CHECK(Channel(ToArgb(s.fishRodColor), kRedShift) > 2 * Channel(ToArgb(s.fishRodColor), kGreenShift));
    CHECK(Channel(ToArgb(s.fishMonsterColor), kBlueShift) > Channel(ToArgb(s.fishMonsterColor), kGreenShift) &&
          Channel(ToArgb(s.fishMonsterColor), kRedShift) > Channel(ToArgb(s.fishMonsterColor), kGreenShift));
    s.fishColorByCatch = false;
    CHECK(!FishFill(s, FishCatch{FishSize::Small, FishFeeling::Terrible}));
}

namespace
{
    constexpr float kWide = 1920.0f, kTall = 1080.0f;
}

TEST(the_fishing_bar_starts_centered_low_and_keeps_its_bottom_edge_whatever_its_height)
{
    const FishPlace start = FishBarAsked(kFishBarUnplaced, kFishBarUnplaced, 300, kDefaultFishBarHeight, kWide, kTall);
    CHECK_EQ(start.x, 810.0f); // (1920 - 300) / 2
    CHECK_EQ(start.y, 756.0f); // 70% of 1080
    CHECK_EQ(FishBarAsked(kFishBarUnplaced, kFishBarUnplaced, 300, 40, kWide, kTall).y, 734.0f); // 756 + 18 - 40
    const FishPlace placed = FishBarAsked(100, 200, 300, 40, kWide, kTall);
    CHECK(placed.x == 100.0f && placed.y == 200.0f);
}

TEST(the_fishing_bar_stays_on_the_screen_with_all_that_hangs_off_it)
{
    const auto at = [](float x, float y, const FishReach& reach) { return FishBarPlace(FishPlace{x, y}, 300.0f, 20.0f, reach, kWide, kTall); };
    CHECK_EQ(at(100.0f, 0.0f, FishReach{.up = 18.0f}).y, 18.0f);
    CHECK(at(100.0f, 200.0f, FishReach{5.0f, 18.0f, 5.0f, 90.0f}).x == 100.0f && at(100.0f, 200.0f, FishReach{5.0f, 18.0f, 5.0f, 90.0f}).y == 200.0f);
    // A place kept from a larger screen comes back onto this one.
    CHECK(at(2500.0f, 1400.0f, FishReach{}).x == 1620.0f && at(2500.0f, 1400.0f, FishReach{}).y == 1060.0f);
    CHECK(at(2500.0f, 1400.0f, FishReach{.right = 50.0f, .down = 100.0f}).x == 1570.0f);
    CHECK(at(2500.0f, 1400.0f, FishReach{.right = 50.0f, .down = 100.0f}).y == 960.0f);
    CHECK_EQ(at(0.0f, 500.0f, FishReach{.left = 30.0f}).x, 30.0f);
    // More than the screen can hold, either way: the bar itself is still on it.
    CHECK_EQ(at(0.0f, 900.0f, FishReach{.up = 2000.0f}).y, 1060.0f);
    CHECK_EQ(at(0.0f, 100.0f, FishReach{.up = 18.0f, .down = 2000.0f}).y, 18.0f);
    // 15 px text, the game's own size, on an 18 px line.
    CHECK_EQ(FishNameHeight(kDefaultFishTextSize), 18);
}

TEST(a_bar_resized_in_the_far_half_of_the_screen_keeps_its_far_edge)
{
    CHECK_EQ(KeptEdge(1400, 300, 400, 1920), 1300); // its right edge still at 1700
    CHECK_EQ(KeptEdge(1400, 300, 200, 1920), 1500);
    CHECK_EQ(KeptEdge(900, 300, 400, 1920), 800); // its left is in the left half, its middle is not
    CHECK_EQ(KeptEdge(200, 300, 400, 1920), 200);
    CHECK_EQ(KeptEdge(810, 300, 400, 1920), 810); // its middle on the screen's
    CHECK_EQ(KeptEdge(kFishBarUnplaced, 300, 400, 1920), kFishBarUnplaced);
    CHECK_EQ(KeptEdge(1400, 300, 400, 0), 1400); // the screen's size not known yet
    CHECK_EQ(KeptEdge(50, 300, 900, 320), 0);
}

namespace
{
    Rml::Element* Fill(test::RmlSession& rml) { return rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishFillId); }
    Rml::Element* Bar(test::RmlSession& rml) { return rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishBarId); }
    Rml::Element* Name(test::RmlSession& rml) { return rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishNameId); }
    FishBarView Showing(float share) { return FishBarView{share, "Small Fish", std::nullopt, kDetailFont}; }
}

TEST(the_fishing_bar_shows_only_while_a_fish_is_on_the_line)
{
    for (int t = 0; t < kFixedThemeCount; ++t)
    {
        test::RmlSession rml;
        Settings settings;
        FishBar bar;
        const BarPalette& palette = PaletteOf(static_cast<BarTheme>(t));
        bar.Update(rml.context, palette, std::nullopt, settings, std::nullopt);
        rml.context->Update();
        CHECK(rml.context->GetDocument(kFishBarDocument) == nullptr);
        bar.Update(rml.context, palette, std::nullopt, settings, Showing(0.25f));
        rml.context->Update();
        rml.context->Render();
        CHECK(Bar(rml) != nullptr && Bar(rml)->IsVisible());
        const float inside = Fill(rml)->GetParentNode()->GetBox().GetSize(Rml::BoxArea::Content).x;
        CHECK(std::abs(Fill(rml)->GetBox().GetSize(Rml::BoxArea::Border).x - inside / 4.0f) < 1.0f);
        CHECK_EQ(Bar(rml)->GetBox().GetSize(Rml::BoxArea::Border).x, static_cast<float>(settings.fishBarWidth));
        // Its name sits over its top left, clear of the bar.
        Rml::Element* name = rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishNameId);
        const Rml::Vector2f corner = Bar(rml)->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f at  = name->GetAbsoluteOffset(Rml::BoxArea::Border);
        CHECK(name->GetInnerRML() == "Small Fish" && name->IsVisible());
        CHECK(std::abs(at.x - corner.x) < 4.0f);
        CHECK(at.y + name->GetBox().GetSize(Rml::BoxArea::Border).y <= corner.y + 1.0f && at.y >= 0.0f);
        bar.Update(rml.context, palette, std::nullopt, settings, std::nullopt);
        rml.context->Update();
        CHECK(!Bar(rml)->IsVisible());
        CHECK_EQ(rml.Said(), "");
        bar.Close();
    }
}

TEST(the_fishing_bar_is_dragged_to_a_place_of_its_own)
{
    test::RmlSession rml;
    Settings settings;
    FishBar bar;
    const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
    CHECK(!bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f)));
    rml.context->Update();
    const Rml::Vector2f at = Bar(rml)->GetAbsoluteOffset(Rml::BoxArea::Border);
    const int x = static_cast<int>(at.x) + 20, y = static_cast<int>(at.y) + settings.fishBarHeight / 2;
    rml.context->ProcessMouseMove(x, y, 0);
    rml.context->ProcessMouseButtonDown(0, 0);
    for (int step = 1; step <= 4; ++step)
    {
        rml.context->ProcessMouseMove(x + 25 * step, y - 10 * step, 0);
        rml.context->Update();
    }
    rml.context->ProcessMouseButtonUp(0, 0);
    CHECK(bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f)));
    CHECK_EQ(settings.fishBarX, static_cast<int>(at.x) + 100);
    CHECK_EQ(settings.fishBarY, static_cast<int>(at.y) - 40);
    rml.context->Update();
    CHECK_EQ(Bar(rml)->GetAbsoluteOffset(Rml::BoxArea::Border).x, static_cast<float>(settings.fishBarX));
    CHECK(!bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f)));
    // Not draggable, the same drag leaves it where it is.
    settings.fishBarDraggable = false;
    bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f));
    rml.context->Update();
    const Rml::Vector2f kept = Bar(rml)->GetAbsoluteOffset(Rml::BoxArea::Border);
    rml.context->ProcessMouseMove(static_cast<int>(kept.x) + 20, static_cast<int>(kept.y) + settings.fishBarHeight / 2, 0);
    rml.context->ProcessMouseButtonDown(0, 0);
    for (int step = 1; step <= 4; ++step)
    {
        rml.context->ProcessMouseMove(static_cast<int>(kept.x) + 20 + 25 * step, static_cast<int>(kept.y), 0);
        rml.context->Update();
    }
    rml.context->ProcessMouseButtonUp(0, 0);
    CHECK(!bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f)));
    CHECK_EQ(settings.fishBarX, static_cast<int>(at.x) + 100);
    bar.Close();
}

TEST(the_fishing_bar_takes_its_height_text_line_and_the_catchs_color)
{
    test::RmlSession rml;
    Settings settings;
    settings.fishBarHeight   = 30;
    settings.fishBarTextSize = 22;
    FishBar bar;
    const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
    bar.Update(rml.context, palette, std::nullopt, settings, FishBarView{0.5f, "Large Fish <Bad>", 0xFFFF8C1Au, kDetailFont});
    rml.context->Update();
    CHECK_EQ(Bar(rml)->GetBox().GetSize(Rml::BoxArea::Border).y, 30.0f);
    CHECK_EQ(Name(rml)->GetInnerRML(), "Large Fish &lt;Bad&gt;");
    CHECK_EQ(Name(rml)->GetComputedValues().font_size(), 22.0f);
    CHECK(Fill(rml)->GetProperty(Rml::PropertyId::Decorator)->ToString().find("#ff8c1a") != std::string::npos);
    // Its line changes with the catch, and its fill back to the theme's.
    bar.Update(rml.context, palette, std::nullopt, settings, FishBarView{0.5f, "Item", std::nullopt, kDetailFont});
    rml.context->Update();
    CHECK_EQ(Name(rml)->GetInnerRML(), "Item");
    CHECK(Fill(rml)->GetProperty(Rml::PropertyId::Decorator)->ToString().find("#ff8c1a") == std::string::npos);
    CHECK_EQ(rml.Said(), "");
    bar.Close();
}

TEST(the_fishing_bar_fades_to_the_picked_opacity_while_the_fish_has_no_stamina_left)
{
    test::RmlSession rml;
    Settings settings;
    settings.fishSpentOpacity = 30;
    FishBar bar;
    const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
    FishBarView view = Showing(0.0f);
    const auto opacity = [&] {
        bar.Update(rml.context, palette, std::nullopt, settings, view);
        rml.context->Update();
        CHECK(Bar(rml)->IsVisible());
        // All of it fades: what is in the bar takes the bar's own.
        CHECK_EQ(Name(rml)->GetComputedValues().opacity(), Bar(rml)->GetComputedValues().opacity());
        return Bar(rml)->GetComputedValues().opacity();
    };
    CHECK_EQ(opacity(), 1.0f);
    // The same place and share: only the fish running out changes.
    view.spent = true;
    CHECK_EQ(opacity(), 0.3f);
    settings.fishSpentOpacity = 80;
    CHECK_EQ(opacity(), 0.8f);
    view.spent = false;
    CHECK_EQ(opacity(), 1.0f);
    CHECK_EQ(rml.Said(), "");
    bar.Close();
}

namespace
{
    struct Edges
    {
        float left, top, right, bottom;
    };
    Edges On(Rml::Element* e)
    {
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
        return Edges{at.x, at.y, at.x + size.x, at.y + size.y};
    }
    bool Holds(const Edges& box, const Edges& inner)
    {
        return inner.left >= box.left && inner.top >= box.top && inner.right <= box.right && inner.bottom <= box.bottom;
    }
    // The text as it is drawn, whatever box RmlUi gave it.
    Edges TextOn(Rml::Element* name)
    {
        Edges edges = On(name);
        edges.right = edges.left + static_cast<float>(Rml::ElementUtilities::GetStringWidth(name, name->GetInnerRML()));
        return edges;
    }
    Rml::Element* Back(test::RmlSession& rml) { return rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishBackId); }
    Rml::Element* Catches(test::RmlSession& rml) { return rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishCatchesId); }
}

TEST(the_fishing_bars_background_holds_the_bar_its_text_and_its_list_in_any_theme)
{
    for (const std::optional<SkinFrame>& skin : {std::optional<SkinFrame>{}, std::optional(SkinFrame{.type = 2, .edge = 0xFFFFFFFFu})})
    {
        test::RmlSession rml;
        Settings settings;
        FishBar bar;
        const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
        FishBarView view = Showing(1.0f);
        view.catches = {{"Moat Carp", "75%", "42%"}, {"Crayfish", "25%", "0%"}};
        const auto show = [&] {
            bar.Update(rml.context, palette, skin, settings, view);
            rml.context->Update();
            rml.context->Render();
        };
        show();
        CHECK(Back(rml) == nullptr || !Back(rml)->IsVisible());
        const Edges plain = On(Bar(rml));
        settings.fishBarBackground = true;
        const auto held = [&] {
            show();
            const Edges box = On(Back(rml));
            CHECK(Back(rml)->IsVisible());
            CHECK(Holds(box, On(Bar(rml))) && Holds(box, TextOn(Name(rml))));
            if (!view.catches.empty()) CHECK(Holds(box, On(Catches(rml))));
            return box;
        };
        const Edges first = held();
        CHECK(On(Bar(rml)).left == plain.left && On(Bar(rml)).top == plain.top); // the bar stays put
        // In the game's art the box is clipped to it, and holds it.
        CHECK_EQ(Back(rml)->GetNumChildren(), skin ? 1 : 0);
        // The bar's own frame is drawn over it.
        CHECK(rml.context->GetElementAtPoint({plain.left + 1.0f, plain.top + 9.0f}) == Bar(rml));
        settings.fishBarWidth = 500;
        const Edges wider = held();
        CHECK(wider.right - wider.left == first.right - first.left + 200.0f);
        view.line = "A line that is a good deal longer than the bar itself";
        settings.fishBarWidth = kMinFishBarWidth;
        held();
        view.line = "Fish";
        view.catches.clear();
        const Edges least = held();
        CHECK(least.bottom - least.top < first.bottom - first.top);
        CHECK_EQ(rml.Said(), "");
        bar.Close();
    }
}

TEST(the_fishing_bar_is_dragged_by_its_background_and_by_the_bar_over_it)
{
    for (const bool byBar : {false, true})
    {
        test::RmlSession rml;
        Settings settings;
        settings.fishBarBackground = true;
        FishBar bar;
        const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
        bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f));
        rml.context->Update();
        const Edges at = On(Bar(rml)), box = On(Back(rml));
        const int x = static_cast<int>(byBar ? at.left + 20.0f : box.left + 3.0f), y = static_cast<int>(byBar ? at.top + 9.0f : box.bottom - 3.0f);
        rml.context->ProcessMouseMove(x, y, 0);
        rml.context->ProcessMouseButtonDown(0, 0);
        for (int step = 1; step <= 4; ++step)
        {
            rml.context->ProcessMouseMove(x + 10 * step, y - 10 * step, 0);
            rml.context->Update();
        }
        rml.context->ProcessMouseButtonUp(0, 0);
        CHECK(bar.Update(rml.context, palette, std::nullopt, settings, Showing(1.0f)));
        CHECK_EQ(settings.fishBarX, static_cast<int>(at.left) + 40);
        CHECK_EQ(settings.fishBarY, static_cast<int>(at.top) - 40);
        bar.Close();
    }
}

namespace
{
    // The bar and what hangs off it, as they are drawn.
    struct Hung
    {
        Edges bar, text, list;
        std::optional<Edges> back;
    };
    Hung Hang(test::RmlSession& rml, FishBar& bar, Settings& settings, const FishBarView& view)
    {
        bar.Update(rml.context, PaletteOf(BarTheme::PhoenixGold), std::nullopt, settings, view);
        rml.context->Update();
        Hung hung{On(Bar(rml)), TextOn(Name(rml)), On(Catches(rml)), {}};
        if (Back(rml) != nullptr) hung.back = On(Back(rml));
        return hung;
    }
    FishBarView WithCatches(size_t rows, const std::string& line = "Small Fish")
    {
        FishBarView view = Showing(1.0f);
        view.line = line;
        view.catches.assign(rows, FishBarRow{"Moat Carp", "75%", "42%"});
        return view;
    }
    const std::string kLongLine = "A line that is a good deal longer than the fishing bar it is over";
    bool OnScreen(const Edges& e, Rml::Vector2i screen)
    {
        return Holds(Edges{0.0f, 0.0f, static_cast<float>(screen.x), static_cast<float>(screen.y)}, e);
    }
}

TEST(the_fishing_bars_list_and_text_run_toward_the_middle_of_the_screen_and_the_bar_stays_put)
{
    test::RmlSession rml;
    rml.context->SetDimensions({1920, 1080});
    for (const bool background : {false, true})
        for (const bool right : {false, true})
            for (const bool low : {false, true})
            {
                Settings settings;
                settings.fishBarBackground = background;
                settings.fishBarX = right ? 1500 : 120;
                settings.fishBarY = low ? 850 : 150;
                FishBar bar;
                const Hung plain = Hang(rml, bar, settings, Showing(1.0f));
                const Hung hung  = Hang(rml, bar, settings, WithCatches(4, kLongLine));
                CHECK(hung.bar.left == static_cast<float>(settings.fishBarX) && hung.bar.top == static_cast<float>(settings.fishBarY));
                CHECK(plain.bar.left == hung.bar.left && plain.bar.top == hung.bar.top);
                CHECK(hung.text.right - hung.text.left > 300.0f); // longer than the bar, or it says nothing
                CHECK(low ? hung.list.bottom <= hung.text.top : hung.list.top >= hung.bar.bottom);
                CHECK(hung.text.bottom <= hung.bar.top + 1.0f);
                CHECK(std::abs(right ? hung.text.right - hung.bar.right : hung.text.left - hung.bar.left) <= 1.0f);
                // A short line too ends, or starts, where the bar does.
                CHECK(std::abs(right ? plain.text.right - plain.bar.right : plain.text.left - plain.bar.left) <= 1.0f);
                CHECK(hung.back.has_value() == background);
                if (hung.back) CHECK(Holds(*hung.back, hung.bar) && Holds(*hung.back, hung.text) && Holds(*hung.back, hung.list));
                bar.Close();
            }
    CHECK_EQ(rml.Said(), "");
}

TEST(the_list_hangs_right_by_the_text_as_the_bite_first_shows_it_and_as_the_bar_gets_narrower)
{
    test::RmlSession rml;
    rml.context->SetDimensions({1920, 1080});
    Settings settings;
    settings.fishBarTextSize = 24;
    settings.fishBarX = 120;
    settings.fishBarY = 850;
    FishBar bar;
    const Hung first = Hang(rml, bar, settings, WithCatches(4));
    CHECK_EQ(first.text.top - first.list.bottom, 4.0f);
    settings.fishBarWidth = kMinFishBarWidth; // the list's head wraps
    const Hung narrow = Hang(rml, bar, settings, WithCatches(4));
    CHECK(narrow.list.bottom - narrow.list.top > first.list.bottom - first.list.top);
    CHECK_EQ(narrow.text.top - narrow.list.bottom, 4.0f);
    CHECK_EQ(rml.Said(), "");
    bar.Close();
}

TEST(a_fishing_bar_whose_list_or_text_cannot_fit_moves_onto_the_screen_and_its_saved_place_stays)
{
    test::RmlSession rml;
    const Rml::Vector2i screen{1920, 1080};
    rml.context->SetDimensions(screen);
    for (const int y : {500, 560})
    {
        Settings settings;
        settings.fishBarBackground = true;
        settings.fishBarTextSize   = 40;
        settings.fishBarX = 1000;
        settings.fishBarY = y;
        FishBar bar;
        const Hung hung = Hang(rml, bar, settings, WithCatches(12));
        CHECK(OnScreen(*hung.back, screen) && OnScreen(hung.list, screen) && hung.bar.top != static_cast<float>(y));
        CHECK(Holds(*hung.back, hung.list));
        CHECK(settings.fishBarX == 1000 && settings.fishBarY == y);
        bar.Close();
    }
    for (const int x : {700, 960})
    {
        Settings settings;
        settings.fishBarWidth = kMinFishBarWidth;
        settings.fishBarX = x;
        settings.fishBarY = 300;
        FishBar bar;
        const Hung hung = Hang(rml, bar, settings, WithCatches(0, kLongLine + kLongLine + kLongLine + kLongLine));
        CHECK(hung.text.right - hung.text.left > 1260.0f && OnScreen(hung.text, screen));
        CHECK_EQ(settings.fishBarX, x);
        bar.Close();
    }
}

TEST(a_dragged_fishing_bar_turns_its_list_and_text_over_as_it_crosses_the_middle_both_ways)
{
    // 12 rows at 40 px are taller than half the screen.
    for (const auto& [rows, size] : {std::pair<size_t, int>{3, 15}, {12, 40}})
    {
        test::RmlSession rml;
        rml.context->SetDimensions({1920, 1080});
        Settings settings;
        settings.fishBarTextSize = size;
        settings.fishBarX = 200;
        settings.fishBarY = 100;
        FishBar bar;
        const FishBarView view = WithCatches(rows);
        const auto below = [&] {
            const Hung hung = Hang(rml, bar, settings, view);
            const bool under = hung.list.top >= hung.bar.bottom;
            CHECK(under || hung.list.bottom <= hung.text.top);
            return under;
        };
        CHECK(below());
        Edges at = On(Bar(rml));
        const int x = static_cast<int>(at.left) + 10, y = static_cast<int>(at.top) + 9;
        rml.context->ProcessMouseMove(x, y, 0);
        rml.context->ProcessMouseButtonDown(0, 0);
        const auto drag = [&](int dx, int dy) {
            rml.context->ProcessMouseMove(x + dx, y + dy, 0);
            rml.context->Update();
            return Hang(rml, bar, settings, view);
        };
        drag(10, 10);
        Hung far = drag(1300, 800);
        CHECK(far.list.bottom <= far.text.top && std::abs(far.text.right - far.bar.right) <= 1.0f);
        Hung near = drag(20, 20);
        CHECK(near.list.top >= near.bar.bottom && std::abs(near.text.left - near.bar.left) <= 1.0f);
        far = drag(1900, 1200); // past the screen's corner
        rml.context->ProcessMouseButtonUp(0, 0);
        CHECK(!below());
        // Where it was shown as it was let go is what is saved.
        CHECK(On(Bar(rml)).top == far.bar.top && settings.fishBarY == static_cast<int>(std::lround(far.bar.top)));
        CHECK(On(Bar(rml)).left == far.bar.left && settings.fishBarX == static_cast<int>(std::lround(far.bar.left)));
        bar.Close();
    }
}

TEST(each_kind_of_bite_says_its_odds_and_skill_up_its_own_way)
{
    CHECK(CatchRow("Moat Carp", HookOdds{kMoatCarp, 75, 42}) == (FishBarRow{"Moat Carp", "75%", "42%"}));
    CHECK(CatchRow("Rusty Bucket", HookOdds{90, 25, std::nullopt}) == (FishBarRow{"Rusty Bucket", "25%", "-"}));
    CHECK(MonsterRow(FishMonster{"Snipper", false, false}) == (FishBarRow{"Snipper", "-", "-"}));
    CHECK(MonsterRow(FishMonster{"Aipaloovik", true, false}) == (FishBarRow{"Aipaloovik", "NM", "-"}));
    CHECK(MonsterRow(FishMonster{"Lancet Jagil", true, true}) == (FishBarRow{"Lancet Jagil", "Quest", "-"}));
}

TEST(the_fish_a_bite_could_be_are_listed_under_the_bar)
{
    test::RmlSession rml;
    Settings settings;
    FishBar bar;
    const BarPalette& palette = PaletteOf(BarTheme::PhoenixGold);
    settings.fishBarY = 40; // in the screen's top half
    FishBarView view = Showing(1.0f);
    bar.Update(rml.context, palette, std::nullopt, settings, view);
    rml.context->Update();
    Rml::Element* list = rml.context->GetDocument(kFishBarDocument)->GetElementById(kFishCatchesId);
    CHECK(list != nullptr && !list->IsVisible());
    view.catches = {{"Moat Carp", "75%", "42%"}, {"Crayfish", "25%", "0%"}};
    bar.Update(rml.context, palette, std::nullopt, settings, view);
    rml.context->Update();
    CHECK(list->IsVisible());
    const std::string text = list->GetInnerRML();
    CHECK(text.find("Moat Carp") != std::string::npos && text.find("75%") != std::string::npos &&
          text.find("42%") != std::string::npos);
    CHECK(text.find("Crayfish") > text.find("Moat Carp") && text.find("0%") != std::string::npos);
    const float barBottom = Bar(rml)->GetAbsoluteOffset(Rml::BoxArea::Border).y + Bar(rml)->GetBox().GetSize(Rml::BoxArea::Border).y;
    CHECK(list->GetAbsoluteOffset(Rml::BoxArea::Border).y >= barBottom);
    view.catches.clear();
    bar.Update(rml.context, palette, std::nullopt, settings, view);
    rml.context->Update();
    CHECK(!list->IsVisible());
    CHECK_EQ(rml.Said(), "");
    bar.Close();
}

TEST(the_games_fish_bar_is_the_party_windows_draws_above_the_party_window)
{
    // From a draw dump during a fight (2026-10-31, menu 1920x1080): the bar's fill and a letter of its "Fish", and a
    // draw of the party window in its own rectangle at the bottom right.
    const WindowRect party{1792, 1030, 1906, 1066};
    const auto box = [](float x0, float y0, float x1, float y1) {
        const float corners[] = {x0, y0, 0.0f, 1.0f, x1, y0, 0.0f, 1.0f, x0, y1, 0.0f, 1.0f, x1, y1, 0.0f, 1.0f};
        return VerticesBox(corners, 4, 4 * sizeof(float));
    };
    CHECK(AboveWindow(box(905.5f, 223.5f, 987.4f, 229.5f), party));
    CHECK(AboveWindow(box(901.5f, 215.5f, 910.5f, 226.5f), party));
    CHECK(!AboveWindow(box(1800.0f, 1035.0f, 1880.0f, 1050.0f), party));
    // Its empty rows run on below it, past the screen's bottom: still the window's.
    CHECK(!AboveWindow(box(1794.5f, 1076.5f, 1900.5f, 1078.5f), party));
    // One reaching into the window is the window's own.
    CHECK(!AboveWindow(box(1700.0f, 1020.0f, 1795.0f, 1045.0f), party));
    CHECK(!AboveWindow(ScreenBox{}, party));
}
