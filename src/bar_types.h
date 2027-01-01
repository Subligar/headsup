#pragma once

#include <array>
#include <cstdint>

namespace headsup
{
    enum class BarTheme : uint8_t
    {
        PhoenixGold,
        UmbraDark,
        PhoenixRed,
        Aurora,  // glass, and a line of light under the strip
        Custom,  // one of the player's own, Settings::customPalette, saved in the themes folder
        Vanilla, // the game's own window art, of the Window Type the game is set to, and colors from it
    };
    constexpr int kBarThemeCount   = static_cast<int>(BarTheme::Vanilla) + 1;
    constexpr int kFixedThemeCount = static_cast<int>(BarTheme::Custom); // those with a palette of their own

    // Where the panel shows separators, a bit each: between neighbouring widgets, and at its two ends.
    enum class Separator : uint8_t { Between, EndCaps };
    constexpr int kSeparatorCount = static_cast<int>(Separator::EndCaps) + 1;
    constexpr uint8_t SeparatorBit(Separator part) { return static_cast<uint8_t>(1u << static_cast<int>(part)); }
    constexpr uint8_t kAllSeparators = (1u << kSeparatorCount) - 1;

    // Which side of the screen the help bar keeps to, and where its text sits in a bar wider than it.
    enum class HelpAnchor : uint8_t
    {
        Left,
        Center,
        Right,
    };
    constexpr int kHelpAnchorCount = static_cast<int>(HelpAnchor::Right) + 1;

    // Tables by BarWidget (settings keys, menu labels, defaults) hold one entry each; kDefaultLeft, kDefaultCenter and
    // kDefaultRight in bar_placement.cpp give the bar's first order; the player's is Settings::barSections.
    enum class BarWidget : uint8_t
    {
        Zone,
        Weather,
        Target,
        Currency,
        Bags,
        EarthTime,
        GameHelp,
        Performance,
        Job,
        Party,
        StatusTimers,
        World,
        Settings, // the cog alone, which opens the settings window: no popup, settings or copies
        HomePoint, // the zone your home point is in: no popup
        PhTimers,  // the placeholder and NM respawn timers shown over your name: no popup
        Dps,       // your party's damage per second
        Update,    // a newer HeadsUp release's version, which a click opens on GitHub: no popup
        Skills,    // two skills' levels and caps, and every skill in its popup
        Fishing,   // the best skill-up and the fish where you stand
        Custom,   // the widgets the player creates, each a copy, shown only once made: any widget's parts and cards
    };
    constexpr int kBarWidgetCount = static_cast<int>(BarWidget::Custom) + 1;
    // Which widgets a new settings file shows, by BarWidget. to_array takes its size from the list, so a widget added
    // to BarWidget without a default here fails the assert.
    constexpr auto kBarWidgetDefaults =
        std::to_array<bool>({true, true, true, true, true, true, true, true, true, false, false, false, false, false, false, false, true, false, false, false});
    static_assert(kBarWidgetDefaults.size() == kBarWidgetCount);

    // What the Performance widget shows on the panel, a bit each, in this order on its line.
    enum class PerfPart : uint8_t { Fps, Sent, Received, Percent, Memory, Messages };
    constexpr int kPerfPartCount = static_cast<int>(PerfPart::Messages) + 1;
    constexpr uint8_t PerfBit(PerfPart part) { return static_cast<uint8_t>(1u << static_cast<int>(part)); }
    constexpr uint8_t kDefaultPerfParts = PerfBit(PerfPart::Sent) | PerfBit(PerfPart::Received) |
                                          PerfBit(PerfPart::Percent) | PerfBit(PerfPart::Messages);
    constexpr int kMogSatchel = 5; // Ashita's container number
    constexpr int kContainerCount = 17; // Ashita's containers 0 (inventory) to 16 (wardrobe 8), the bags a widget can show

    // A widget on the panel: which, and which of its copies. Copy 0 is the one every settings file has; the others are
    // there while the player keeps them on the panel. Every created widget is a copy of the kind there while kept.
    constexpr int kMostCopies = 4; // of one widget
    // shortcut: a fixed slot per created widget caps them at 20; give PanelWidget a slot table if players want more.
    constexpr int kMostCreatedWidgets = 20;
    constexpr int CopiesOf(BarWidget widget) { return widget == BarWidget::Custom ? kMostCreatedWidgets : kMostCopies; }
    struct PanelWidget
    {
        BarWidget kind = BarWidget::Zone;
        int copy       = 0;
        constexpr PanelWidget() = default;
        constexpr PanelWidget(BarWidget widget, int number = 0) // a widget alone is its first copy
            : kind(widget), copy(number)
        {}
        bool operator==(const PanelWidget&) const = default;
    };
    // The copy every settings file has: a widget's first, for every widget but the created ones.
    constexpr bool IsFirstCopy(PanelWidget widget) { return widget.copy == 0 && widget.kind != BarWidget::Custom; }
    // Tables by PanelWidget hold a slot for every copy of every widget, the created widgets' last.
    constexpr int kFirstCreatedSlot = static_cast<int>(BarWidget::Custom) * kMostCopies;
    constexpr int kPanelSlots       = kFirstCreatedSlot + kMostCreatedWidgets;
    constexpr int SlotOf(PanelWidget widget) { return static_cast<int>(widget.kind) * kMostCopies + widget.copy; }
    constexpr PanelWidget WidgetInSlot(int slot)
    {
        return slot >= kFirstCreatedSlot ? PanelWidget{BarWidget::Custom, slot - kFirstCreatedSlot}
                                         : PanelWidget{static_cast<BarWidget>(slot / kMostCopies), slot % kMostCopies};
    }
    // The target has one frame the bar gives way around, and game help a bar of its own: neither has copies.
    constexpr bool HasCopies(BarWidget widget)
    {
        return widget != BarWidget::Target && widget != BarWidget::GameHelp && widget != BarWidget::Settings;
    }
    // Game help's text is the help bar's, placed by its Anchor; the Settings widget is its cog alone.
    constexpr bool Aligns(BarWidget widget) { return widget != BarWidget::GameHelp && widget != BarWidget::Settings; }
    // The widgets with their own of the Widget Panel's looks: the same ones, as the help bar has looks of its own and
    // the Settings widget no settings.
    constexpr bool HasOwnLooks(BarWidget widget) { return Aligns(widget); }

    // What an EXP text says: what is earned of the level, what is left to the next, or the share earned as a percent;
    // the EXP bar's can say the jobs too, as Job Text writes them.
    enum class ExpText : uint8_t
    {
        Earned,
        ToNext,
        Percent,
        Jobs,
    };
    constexpr int kExpTextCount = static_cast<int>(ExpText::Jobs) + 1;
    // How the Job & EXP widget's Job Info says the jobs: "WAR 75 / NIN 37", "WAR 75" or "75 WAR / NIN".
    enum class JobText : uint8_t
    {
        MainSub,
        Main,
        LevelFirst,
    };
    constexpr int kJobTextCount = static_cast<int>(JobText::LevelFirst) + 1;
    // How the Status Timers widget shows a pinned status: its name, its icon, or its icon then its name.
    enum class StatusDisplay : uint8_t
    {
        Name,
        Icon,
        Both,
    };
    constexpr int kStatusDisplayCount = static_cast<int>(StatusDisplay::Both) + 1;
    // How the Status Timers widget writes a pinned status's time left (TimerText).
    enum class TimerFormat : uint8_t
    {
        Full,
        Simple,
        Short,
    };
    constexpr int kTimerFormatCount = static_cast<int>(TimerFormat::Short) + 1;
    // Which of a fish's baits the Fishing widget lists: every one, those tied at the strongest, or the first few.
    enum class FishBaits : uint8_t { All, Strongest, Top3 };
    constexpr int kFishBaitsCount = static_cast<int>(FishBaits::Top3) + 1;
    // Which skills the Skills widget's pop-out lists and in what order.
    enum class SkillOrder : uint8_t { Basic, RelevantFirst, RelevantOnly, Condensed };
    constexpr int kSkillOrderCount = static_cast<int>(SkillOrder::Condensed) + 1;
    // Its pop-out's cards, each sorted by its own clicks on its column titles.
    enum class FishCard : uint8_t { Find, Here, SkillUps };
    constexpr int kFishCardCount = static_cast<int>(FishCard::SkillUps) + 1;
    // The columns a card sorts by.
    enum class FishColumn : uint8_t { Level, Chance, Sell, Ah, Others };
    constexpr int kFishColumnCount = static_cast<int>(FishColumn::Others) + 1;
    // One column of a card's sort: best first (the lowest level, the highest chance and prices, the fewest others), or
    // flipped.
    struct FishSortKey
    {
        FishColumn column;
        bool flipped = false;
        bool operator==(const FishSortKey&) const = default;
    };
    constexpr int kMinExpBarWidth = 40, kMaxExpBarWidth = 400, kDefaultExpBarWidth = 100;  // pixels
    constexpr int kMinExpBarHeight = 2, kMaxExpBarHeight = 16, kDefaultExpBarHeight = 6;   // pixels

    constexpr int kMinBarHeight = 24, kMaxBarHeight = 128; // pixels
    // A bar or popup text size setting's leftmost position, Auto: the size follows the bar height. Set sizes run from
    // the next pixel, the fonts' readable floor and the bar's smallest detail line.
    constexpr int kAutoBarTextSize = 8, kMaxBarTextSize = 64; // pixels
    // Use Custom Icons: when the Forecast widget shows HeadsUp's own weather pictures in place of the game's element
    // icons.
    enum class CustomIcons : uint8_t { Never, NoVanilla, Always };
    constexpr int kCustomIconsCount = static_cast<int>(CustomIcons::Always) + 1;
    // Where the player dragged a pinned pop-out, kept by its edges nearest the screen's sides: its left edge from the
    // screen's left or its right edge from the right, and its top from the top or its bottom from the bottom. It grows
    // away from those edges as its content does.
    struct PopupSpot
    {
        int x = 0, y = 0;
        bool fromRight = false, fromBottom = false;
        bool operator==(const PopupSpot&) const = default;
    };
    // Where a widget's icon goes: nowhere, before its text or after it.
    enum class IconSide : uint8_t { Hide, Left, Right };
    constexpr int kIconSideCount = static_cast<int>(IconSide::Right) + 1;
    // Which side of its box a widget's content and lines go against: its section's, or one of its own.
    enum class WidgetAlign : uint8_t { Location, Left, Center, Right };
    constexpr int kWidgetAlignCount = static_cast<int>(WidgetAlign::Right) + 1;

    // Font Size Ratio: the Main line's size over the Secondary's. Its slider has 1 at its middle, steps of
    // kFontRatioStepBelow under it and kFontRatioStepAbove over it.
    constexpr float kMinFontRatio = 0.2f, kMaxFontRatio = 2.0f, kDefaultFontRatio = 1.2f;
    constexpr int kFontRatioSteps = 20; // a side
    // A widget's own Font Size, pixels: about the sizes the panel's least and greatest heights give.
    constexpr int kMinWidgetFontSize = 8, kMaxWidgetFontSize = 52;
    constexpr float kFontRatioStepBelow = (1.0f - kMinFontRatio) / kFontRatioSteps;
    constexpr float kFontRatioStepAbove = (kMaxFontRatio - 1.0f) / kFontRatioSteps;
    // Its slider's positions, 0 to 2 * kFontRatioSteps: the ratio at one, and the nearest to a ratio.
    constexpr float FontRatioAt(int position)
    {
        return position <= kFontRatioSteps ? kMinFontRatio + kFontRatioStepBelow * static_cast<float>(position)
                                           : 1.0f + kFontRatioStepAbove * static_cast<float>(position - kFontRatioSteps);
    }
    constexpr int FontRatioPosition(float ratio)
    {
        const float steps = ratio <= 1.0f ? (ratio - kMinFontRatio) / kFontRatioStepBelow
                                          : static_cast<float>(kFontRatioSteps) + (ratio - 1.0f) / kFontRatioStepAbove;
        const int position = static_cast<int>(steps + 0.5f);
        return position < 0 ? 0 : position > 2 * kFontRatioSteps ? 2 * kFontRatioSteps : position;
    }
    // A pop-out's Text Scale, times its own sizes; Width and Height have their own bounds below.
    constexpr float kMinPopupScale = 0.2f, kMaxPopupScale = 4.0f, kDefaultPopupScale = 1.0f;
    constexpr float kPopupScaleStep = 0.1f; // what a widget's own Pop-out Text Scale moves by, as the Widget Panel's "%.1fx" slider does
    constexpr float kMinPopupBoxScale = kDefaultPopupScale; // Width and Height: never smaller than a pop-out's own
    constexpr float kMaxPopupBoxScale = 2.0f;
    // Icon Scale: a widget's icons, in percent of the most its widget holds, and an icon in a line of its line's size.
    constexpr int kMinIconScale = 20, kMaxIconScale = 150, kDefaultIconScale = 85;
    // Line Separation: the clear space between a widget's two lines, times what the panel's height gives it.
    constexpr float kMinLineSeparation = 0.5f, kMaxLineSeparation = 2.0f, kDefaultLineSeparation = 1.0f;
    constexpr float kLineSeparationStep = 0.1f; // a widget's own moves by this, as the Widget Panel's "%.1fx" slider does
}
