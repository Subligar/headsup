#pragma once

#include "bar_theme.h"
#include "fish_catch.h"
#include "fish_pool.h"
#include "native_locate.h"
#include "screen_box.h"
#include "settings.h"
#include "skin_frame.h"

#include <RmlUi/Core.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace headsup
{
    // A hooked fish as the game keeps it while you fight it (LocateFish): its stamina when full and now, and its bar
    // as the game draws it, which eases down to now after each hit.
    struct FishStamina
    {
        int32_t full = 0, now = 0, drawn = 0;
    };
    // The share of its bar the game draws, 0 to 1; nothing for a fish of no stamina.
    std::optional<float> FishShare(const FishStamina& fish);
    // Out of stamina and safe to reel in, though the bar the game eases down may still show a sliver.
    bool FishSpent(const FishStamina& fish);
    // Your status while a fish is on the line, in today's fishing and in the old: the record stays a few seconds past it.
    constexpr uint32_t kHookedStatus = 57, kOldHookedStatus = 38;
    bool FishHooked(uint32_t status);

    // The game draws its own fish bar inside the party window's draw, at the top middle of the screen, far above the
    // window itself: a draw of the window's that lies wholly above the window's rectangle is the bar's.
    // The box of count pretransformed vertices, stride bytes apart, each starting with its x and y.
    ScreenBox VerticesBox(const void* vertices, uint32_t count, uint32_t stride);
    bool AboveWindow(const ScreenBox& box, const WindowRect& window);

    constexpr float kFishBarStartDown    = 0.7f; // of the screen's height, until it is dragged somewhere
    constexpr const char* kFishBarDocument = "fishing";
    constexpr const char* kFishBarId     = "fishbar";
    constexpr const char* kFishFillId    = "fishfill";
    constexpr const char* kFishNameId    = "fishname";
    constexpr const char* kFishCatchesId = "fishcatches";
    constexpr const char* kFishBackId    = "fishback";
    // The line over its top left, as the game's bar has its name: as tall as its text and a little more.
    int FishNameHeight(int textSize);

    struct FishPlace
    {
        float x = 0.0f, y = 0.0f;
    };
    // Its top left as the settings ask for it: where it was dragged, or for kFishBarUnplaced in the middle low on the
    // screen, its foot where a bar of the default height has it.
    FishPlace FishBarAsked(int x, int y, int width, int height, float screenWidth, float screenHeight);
    // How far what hangs off the bar (its line, list and background) goes past it on each side.
    struct FishReach
    {
        float left = 0.0f, up = 0.0f, right = 0.0f, down = 0.0f;
    };
    // The asked place, moved as little as keeps all of it on the screen; the bar alone where all of it cannot be.
    FishPlace FishBarPlace(FishPlace asked, float width, float height, const FishReach& reach, float screenWidth,
        float screenHeight);
    // The left or top of a bar whose width or height went from was to now: in the screen's right or bottom half its far
    // edge stays where it is, so it grows toward the middle.
    int KeptEdge(int at, int was, int now, int screen);

    // What it shows of a hooked fish: the share of its bar, the line over it (FishLine), and its fill (FishFill) in
    // the font given, which RmlUi has.
    // A catch the bite could be, as the list by the bar shows it: "75%", or a dash where it has none.
    struct FishBarRow
    {
        std::string name, odds, skillUp;
        bool operator==(const FishBarRow&) const = default;
    };
    FishBarRow CatchRow(std::string name, const HookOdds& odds);
    FishBarRow MonsterRow(const FishMonster& monster); // NM or Quest where its odds go
    struct FishBarView
    {
        float share = 0.0f;
        std::string line;
        std::optional<uint32_t> fill;
        const char* font = kDetailFont;
        bool spent = false; // FishSpent
        std::vector<FishBarRow> catches = {};
    };

    // HeadsUp's own fishing bar, which the game draws in its party window: a document of the overlay's that drags to
    // its place.
    class FishBar : private Rml::EventListener
    {
    public:
        ~FishBar() override { Close(); }
        // Each frame: shows the view while a fish is hooked, else hides. True when it was dragged somewhere new, which
        // settings then hold. skin: what its background is drawn with in a theme of the game's art.
        bool Update(Rml::Context* context, const BarPalette& palette, const std::optional<SkinFrame>& skin,
            Settings& settings, const std::optional<FishBarView>& view);
        // Before the context goes.
        void Close();

    private:
        // What its elements are placed by: the top left asked for, before it is kept on the screen.
        struct Placed
        {
            float x = 0.0f, y = 0.0f, width = 0.0f, share = 0.0f, opacity = 1.0f, textWidth = 0.0f, listHeight = 0.0f;
            Rml::Vector2f screen{};
            bool operator==(const Placed&) const = default;
        };
        void ProcessEvent(Rml::Event& event) override;
        FishPlace Place(const Placed& placed); // where the bar then is

        Rml::ElementDocument* m_Document = nullptr;
        Rml::Element* m_Bar  = nullptr;
        Rml::Element* m_Fill = nullptr;
        Rml::Element* m_Name = nullptr;
        Rml::Element* m_Catches = nullptr;
        Rml::Element* m_Back    = nullptr; // none with Show Background off
        // What the document was built from: a change builds it again.
        struct Look
        {
            BarPalette palette{};
            int height = 0, textSize = 0;
            std::string font;
            std::optional<uint32_t> fill;
            bool draggable = false, background = false;
            int rounding = 0; // the background's
            std::optional<SkinFrame> skin;
            bool operator==(const Look&) const = default;
        };
        Look m_Look;
        std::string m_Line;
        std::vector<FishBarRow> m_Rows;
        float m_TextWidth = 0.0f, m_ListHeight = 0.0f; // the line's and the shown list's
        std::optional<Placed> m_Placed;
        Rml::Vector2f m_Grab{};  // the pointer from the bar's corner as the drag began
        std::optional<FishPlace> m_Dragged; // where the drag left it, not yet in the settings
        bool m_Dragging = false;
    };
}
