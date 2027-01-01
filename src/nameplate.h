#pragma once

#include "game_cursor.h"
#include "name_frame.h"
#include "pose.h"
#include "screen_box.h"
#include "settings.h"
#include "tracker.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace headsup
{
    // Some of a name is enough: a replaced name must show whenever the game's would, as the game's is hidden.
    bool NameOnScreen(const ScreenBox& plate, float screenWidth, float screenHeight);

    // A posed player's name comes down to their head.
    ScreenBox PlaceName(const ScreenBox& name, const Camera* camera, const WorldPoint& feet, Pose pose);

    // Your name as the game last drew it: yalms over your feet, its letters' height at full size and its color.
    struct NameMemory
    {
        float height, fullLetters;
        uint32_t color;
    };
    std::optional<NameMemory> RememberName(const DrawnName& name, const Camera& camera, const WorldPoint& feet);
    // Where the game would draw your name while it draws none (you are invisible, or hid it); none behind the camera.
    std::optional<DrawnName> StandInName(const NameMemory& memory, const Camera& camera, const WorldPoint& feet,
        float screenWidth);
    // Whether your respawn timers show where your name would be while the game draws none for you.
    bool TimersWithoutName(const Settings& settings, const PlayerState& player);

    // Whether HeadsUp draws a cursor for this entity: your target or the one you are picking, with the cursor on, the
    // game's own arrows hooked away and nothing hidden for a conversation.
    bool CursorShown(uint16_t index, const Settings& settings, const PlayerState& player, const CursorTargets& targets);

    // A target with no game name to hang a cursor on, such as a Telepoint, gets its cursor at the game's arrow anchor.
    struct LoneCursor
    {
        uint16_t index;
        TargetState target;
        float x, y;
        bool under = false; // the target's own cursor, under the candidate's on the same entity
    };
    std::vector<LoneCursor> LoneCursors(const CursorTargets& targets, const Settings& settings, const PlayerState& player,
        const std::vector<uint16_t>& withNameplateCursor);

    // Whether the game's own arrow would show at this anchor: only inside the screen. A target behind the camera has
    // its anchor left at the corner, (0,0), and one off to a side far outside.
    bool AnchorOnScreen(float x, float y, float screenWidth, float screenHeight);
    ScreenPoint CursorAtAnchor(float anchorX, float anchorY, float width, float height, float tip, float raise = 0.0f);
    // The width in pixels of a cursor drawn pixelHeight tall, whose settings give it width by height.
    int CursorPixelWidth(int pixelHeight, int width, int height);
    // The cursor's edge in pixels, at least one: 100 percent is a twentieth of its height.
    int CursorEdgePixels(int pixelHeight, int percent);
    // The game's arrow over a candidate sits 10 of its 32 pixels above the one over the target: on a nameplate the
    // candidate's cursor rises this share of its height over the target's own.
    constexpr float kPickedCursorRise = 10.0f / 32.0f;
    // A cursor box moved the least that keeps all of it inside a screen this size.
    // top: what of the screen's top is covered, as by the widget panel, which the cursor stays below.
    ScreenPoint KeepOnScreen(ScreenPoint spot, float width, float height, float screenWidth, float screenHeight, float top = 0.0f);

    // How many icons a row of a run holds; the rest wrap onto rows above.
    constexpr int kIconsPerRow = 8;
    // A badge's text height, and how far its box reaches past its icon's right and bottom edges, as shares of the icon size.
    constexpr float kBadgeShare = 0.65f, kBadgeOverhang = 0.35f, kBadgeHang = 0.3f;

    // Where a badge of this size goes on its icon.
    ScreenPoint BadgeAt(ScreenPoint icon, float iconSize, float width, float height);

    // A texture drawn with square pixels (text, the ornament, the cursor) as a quad in the scene image: its corner in
    // screen pixels, halo included, and its size in the image's. The image is toX by toY times the screen and these
    // are sized by toY, so the width takes toX / toY: the game's copy to the screen then gives the letters their shape
    // back whatever the image's shape (a 2048 x 2048 scene on a 1920 x 1080 screen drew them 1.78 times too wide).
    struct SquareQuad
    {
        float x, y, width, height;
        bool operator==(const SquareQuad&) const = default;
    };
    SquareQuad PlaceSquarePixels(float x, float y, float width, float height, float halo, float fit, float toX,
        float toY);

    // A plate's outline on screen: its lines with their icons and the ornament.
    struct PlateBox
    {
        float left, top, right, bottom;
    };
    // How far up each plate goes so none covers another: in order, the first keeping its place, each that would cover
    // a plate already placed rises until its bottom is gap pixels over every one it would touch. Plates side by side
    // are left alone.
    std::vector<float> StackRises(const std::vector<PlateBox>& boxes, float gap);
    // A plate's rise seconds later, on its way to where it should be: most of the way in a fraction of a second, and
    // there once within half a pixel.
    float EaseRise(float shown, float target, double seconds);
    // The line from a risen plate's bottom down to where it stood, width wide around the plate's center: none for a
    // plate that rose less than a pixel.
    std::optional<PlateBox> StackLeader(float centerX, float bottom, float rise, float width);

    float CursorBob(double seconds, float height, bool floating);

    // The size of a game's name this many yalms from the camera, against letters a 180th of the screen tall, without
    // the game's steps (it sizes its names in eightieths, by its depth from the camera, so they change in jumps and as
    // the camera turns): 1 for a distance that is not a number.
    float ScaleAtDistance(float yalms, float minScale, float maxScale);
    // A plate sized by its own name, yours or any without the scene camera (shadows off): ScaleAtDistance of the
    // name's yalms from the camera, which its depth gives, so neither the game's steps nor a frame it draws a name at
    // another size move it. Where the depth says nothing, the name's height against letters a 180th of the screen
    // tall, unrounded so it changes as smoothly as the game's names. Both within the two limits.
    float NameScale(float depth, float letterHeight, float screenHeight, float minScale, float maxScale);
    // A plate around a name the game draws itself: a line at the Base Font Size is as tall as the name's letters, as
    // the game steps them, within no limits. 1 for a base size of nothing.
    float VanillaScale(float nameHeight, float baseSize);
    // How far under where the game asked for it the game's own name is to be drawn, before its plate's rise over
    // the plates it would cover: down with a seated player's head and up by the Vertical Offset.
    float NameMove(float drop, float raise);
    // How far the camera sits behind you, in yalms, which every other plate adds to its owner's distance from you:
    // your own name's distance from the camera, which its depth gives and which the game draws every frame, else the
    // scene camera's distance to your feet; nothing without either. The shadows' camera comes and goes with shadows
    // off, and the two measures differ, so the name wins whenever it is there.
    std::optional<float> CameraBehind(float ownNameDepth, const Camera* camera, const WorldPoint& yourFeet);
    // The game steps its name size, by 5% at a time far away; a plate eases toward each step. A plate with no size yet
    // (0) takes the size at once.
    float EaseScale(float shown, float target, double seconds);
    // The growth a plate shows this frame, from the shown one toward grown: at once for the candidate with Snap When in
    // Range on, and on the frame after it snapped, so a pick leaving it shows too; else eased.
    float ShownGrowth(float shown, float grown, double seconds, bool candidate, bool snapInRange, bool snapped);
    // A frame's time for redrawing textures whose look changed, at a size step or a menu change; the rest keep their old
    // texture a frame longer. One with nothing to show yet is always drawn.
    constexpr double kRedrawBudgetMs = 3.0;
    bool RedrawNow(bool drawn, double spentMs);
    // Plates of a higher rank draw over every plate of a lower one: your target's, and over it the one you are picking.
    constexpr int kPlainRank = 0, kTargetRank = 1, kPickedRank = 2;
    int PlateRank(uint16_t index, const CursorTargets& targets);
    // A plate's alpha, out of kOpaqueAlpha: its kind's opacity for no target, not targeted or targeted (rank:
    // PlateRank's), and fainter with distance where the kind fades in, which your target's and pick's never are.
    uint32_t PlateAlpha(const OpacitySettings& opacity, int rank, bool hasTarget, float distance);
    // Within a rank, farther plates first, so nearer ones cover them.
    bool DrawnBefore(int rankA, float depthA, int rankB, float depthB);
    // Heights come in steps, and current (the height drawn now) is kept until the shown size falls a step below it or
    // rises a little above it, so text is redrawn only when its size really changes and never flickers between two.
    // The steps end at a tallest one, which text shown taller is stretched from.
    int RasterHeight(float pixels, int current);
    // The height text that keeps its size is drawn at: the size in whole pixels, to RasterHeight's tallest.
    int FixedRasterHeight(float pixels);
    // The height the target cursor's picture is drawn at, shown pixels tall: RasterHeight's (current, the one drawn
    // now) when it scales with distance, else FixedRasterHeight's, and never below its height setting, so that each
    // step of its width is a pixel of the picture and none rounds to the width before it.
    int CursorRaster(float shown, int current, bool scales, int height);
    // An image as measured at one height: its ink box and the halo around it.
    struct ImageSize
    {
        int width = 0, height = 0, halo = 0;
    };
    // The tallest height, raster at most, at which the image (its ink and the halo around it) fits a texture of this
    // side, or nothing when it fits at none. Too large, it is scaled down by what it is over, in whole pixels, not
    // below the smallest step; letters are whole pixels wide at every height, so a scaled-down image is measured and
    // scaled again.
    std::optional<int> RasterThatFits(int raster, int side, const std::function<ImageSize(int)>& measure);
}
