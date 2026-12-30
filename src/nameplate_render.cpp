#include "nameplate_render.h"

#include "argb.h"
#include "cursor_picture.h"
#include "entity_state.h"
#include "plate_compose.h"

#include <cstring>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <span>
#include <utility>

namespace headsup
{
    namespace
    {
        constexpr float kOutlinePerHeight = 0.1f; // a badge's outline width, per pixel of its height
        constexpr int kVanillaRaster      = -1;   // the height in the key of a text made of the game's own letters
        constexpr float kStackGap         = 2.0f; // screen pixels between plates stacked over one another
        constexpr float kStackLineWidth   = 1.0f; // screen pixels: the line from a risen plate to where it stood
        constexpr const char* kLineSample = "H"; // GDI gives a line's height with it, and a capital's top and baseline
        // From the mockup's CSS: a 22 px name's shadows blur 2 and 3 px, 1 px lower, and its glow 14 px.
        constexpr float kShadowDropPerHeight = 0.05f;
        constexpr float kGlowPerHeight       = 0.64f; // the glow's blur radius, per pixel of name height
        constexpr float kOrnamentShadowPerHeight = 0.3f; // the diamond's shadow blur: 3 px on a 9 px ornament

        // What a cursor's colors are read from: the entity it is over, as the target it is to you.
        EntityState CursorState(EntityState of, TargetState target)
        {
            of.target = target;
            return of;
        }

        LineStyle StyleOf(const LineLook& look)
        {
            return LineStyle{look.font, look.style, look.shadowColor, look.shadow};
        }

        // Adds the time from its making to its end to spent.
        class Stopwatch
        {
        public:
            explicit Stopwatch(double& spentMs) : m_Spent(spentMs), m_Start(std::chrono::steady_clock::now()) {}
            ~Stopwatch() { m_Spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_Start).count(); }
            Stopwatch(const Stopwatch&)            = delete;
            Stopwatch& operator=(const Stopwatch&) = delete;

        private:
            double& m_Spent;
            std::chrono::steady_clock::time_point m_Start;
        };

        // A texture is scaled from the height it was drawn at, which lags a size step while it waits to be redrawn.
        float FitOf(float shown, int drawnHeight)
        {
            return drawnHeight > 0 ? shown / static_cast<float>(drawnHeight) : 0.0f;
        }

        int OutlineRadius(int pixelHeight)
        {
            return WholePixels(static_cast<float>(pixelHeight) * kOutlinePerHeight);
        }
    }

    void NameplateRenderer::FailNames(std::string what)
    {
        m_NamesFailed = true;
        m_NameFailure = std::move(what);
    }

    void NameplateRenderer::SetDevice(IDirect3DDevice8* device)
    {
        m_Device = device;
        D3DCAPS8 caps{};
        if (device == nullptr || FAILED(device->GetDeviceCaps(&caps))) caps = D3DCAPS8{};
        m_LargestSide = TextTextureSide(caps.MaxTextureWidth, caps.MaxTextureHeight);
    }

    void NameplateRenderer::LeaveOut(PlateTexture& t, TextureKey key)
    {
        ReleaseTexture(t.texture);
        t       = PlateTexture{};
        t.key   = std::move(key);
        t.unfit = true;
    }

    bool NameplateRenderer::Prepare(PlateTexture& t, const char* text, const TextLook& look, int pixelHeight)
    {
        // Compared before the key is made: a key copies the text and its font.
        const bool same = t.key.text == text && t.key.height == pixelHeight && t.key.width == 0 && t.key.look == look;
        if (same && (t.texture != nullptr || t.unfit)) return true;
        // A strip of the game's letters has no height to be shown at meanwhile.
        if (!RedrawNow(t.texture != nullptr && t.raster != kVanillaRaster, m_RedrawMs)) return true;
        // A name new in a busy frame is drawn at once without its glow, which costs the most: a later frame adds it.
        if (t.texture == nullptr && look.glow != 0 && !RedrawNow(true, m_RedrawMs))
        {
            TextLook plain = look;
            plain.glow     = 0;
            return Prepare(t, text, plain, pixelHeight);
        }
        const Stopwatch stopwatch(m_RedrawMs);
        TextureKey key{text, pixelHeight, 0, look};
        // What a height's shadow, glow and edge measure.
        struct Style
        {
            float shadow = 0.0f, glowBlur = 0.0f;
            int drop = 0, edge = 0, margin = 0;
        };
        auto styleAt = [&](int height) {
            const auto size = static_cast<float>(height);
            Style style;
            style.shadow   = size * kShadowPerHeight;
            style.drop     = static_cast<int>(std::lround(size * kShadowDropPerHeight));
            style.glowBlur = look.glow != 0 ? size * kGlowPerHeight * look.glowSize : 0.0f;
            style.edge     = OutlineRadius(height);
            style.margin =
                look.line.outline ? style.edge : BlurMargin(std::max(style.glowBlur, style.shadow + static_cast<float>(style.drop)));
            return style;
        };
        // A text with dashes drawn as marks is its stretches of letters and the marks, side by side.
        const std::vector<TextPiece> pieces = SplitMarks(text);
        const bool marked = std::ranges::any_of(pieces, [](const TextPiece& piece) { return piece.mark != DashMark::None; });
        const char* font  = look.line.font.c_str();
        // The height of a line of this font, which a mark is sized by: 0 when GDI cannot say.
        auto lineHeight = [&](int at) {
            int width = 0, line = 0;
            return m_Gdi.Extent(kLineSample, font, at, look.line.style, width, line) ? line : 0;
        };
        // What of each piece's width the next may stand in: a stretch of italic letters is measured and drawn with
        // room for its last letter's lean, which a mark after it would otherwise stand clear of.
        std::vector<int> widths(pieces.size()), room(pieces.size());
        auto extent = [&](int at, int& width, int& height) {
            if (!marked) return m_Gdi.Extent(text, font, at, look.line.style, width, height);
            height = lineHeight(at);
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const bool letters = pieces[i].mark == DashMark::None;
                int pieceHeight    = 0;
                if (!letters)
                    widths[i] = MarkWidth(pieces[i].mark, height);
                else if (!m_Gdi.Extent(pieces[i].text.c_str(), font, at, look.line.style, widths[i], pieceHeight))
                    return false;
                room[i] = letters ? ItalicLean(at, look.line.style) : 0;
            }
            width = JoinedWidth(widths, room);
            return height > 0;
        };
        // Measured before it is drawn: a long line at a tall height is more than GDI has the memory to draw at all.
        bool sized = true;
        const std::optional<int> height = RasterThatFits(pixelHeight, m_LargestSide, [&](int at) {
            ImageSize image{0, 0, styleAt(at).margin};
            sized = sized && extent(at, image.width, image.height);
            return sized ? image : ImageSize{};
        });
        // Too long at any height is the design's to shorten: failing here would turn every nameplate off.
        if (!height)
        {
            LeaveOut(t, std::move(key));
            return true;
        }
        // Wanted taller than fits, a text is the same pixels at every such height: the texture it has serves.
        if (sized && t.texture != nullptr && t.raster == *height && t.key.text == key.text && t.key.look == key.look)
        {
            t.key = std::move(key);
            return true;
        }
        const Style style = styleAt(*height);
        Coverage coverage;
        auto rasterize = [&] {
            // GDI's underline is the font's one row, which comes and goes as the text is drawn a little smaller or
            // larger than its image, and it underlines each stretch of letters apart, knowing nothing of the marks
            // between them: where the font says where its underline goes, the letters are drawn without and one line
            // thick enough to hold is drawn under them all.
            int under = 0, thick = 0;
            const bool underlined = HasStyle(look.line.style, FontStyle::Underline) &&
                                    m_Gdi.UnderlineBand(font, *height, look.line.style, under, thick);
            const uint8_t letterStyle = underlined ? look.line.style & ~StyleBit(FontStyle::Underline) : look.line.style;
            const auto underline = [&] {
                if (underlined) Underline(coverage, style.margin + under, UnderlineThickness(*height, thick), style.margin);
            };
            if (!marked)
            {
                if (!m_Gdi.Rasterize(text, font, *height, letterStyle, 0, style.margin, coverage)) return false;
                underline();
                return true;
            }
            const int line = lineHeight(*height);
            std::vector<Coverage> drawn(pieces.size());
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                if (pieces[i].mark != DashMark::None)
                    drawn[i] = MarkCoverage(pieces[i].mark, line, style.margin);
                else if (!m_Gdi.Rasterize(pieces[i].text.c_str(), font, *height, letterStyle, 0, style.margin, drawn[i]))
                    return false;
                room[i] = pieces[i].mark == DashMark::None ? ItalicLean(*height, look.line.style) : 0;
            }
            coverage = Joined(drawn, room, style.margin);
            underline();
            return line > 0;
        };
        if (!sized || !rasterize())
        {
            FailNames("GDI could not draw text in " + look.line.font + " at " + std::to_string(*height) + " px");
            return false;
        }
        const Layers layers{style.shadow, style.drop, style.glowBlur, look.color, look.line.shadowColor, look.glow,
            look.glowStrength, look.line.shadowStrength};
        Image image =
            look.line.outline ? Outlined(coverage, style.edge, look.color, look.line.shadowColor) : Styled(coverage, layers);
        if (!Upload(t, image, *height)) return false;
        t.key             = std::move(key);
        const LineInk ink = m_Gdi.FontInk(font, *height, kLineSample);
        t.halo            = static_cast<float>(style.margin);
        t.inkTop          = ink.top;
        t.inkBottom       = ink.baseline;
        return true;
    }

    bool NameplateRenderer::PrepareVanilla(PlateTexture& t, const char* text, const GameFontFace& face)
    {
        if (t.key.text == text && t.key.height == kVanillaRaster && (t.texture != nullptr || t.unfit)) return true;
        // A texture of HeadsUp's own text has no letters to show meanwhile.
        if (!RedrawNow(t.texture != nullptr && t.raster == kVanillaRaster, m_RedrawMs)) return true;
        const Stopwatch stopwatch(m_RedrawMs);
        TextureKey key{text, kVanillaRaster, 0, {}};
        // The game's font has no marks: a design's dashes are its own.
        VanillaText strip = VanillaStrip(face, WithDashes(text));
        if (strip.glyphs.empty() || strip.width > m_LargestSide)
        {
            LeaveOut(t, std::move(key));
            return true;
        }
        Image image{strip.width, strip.height, std::vector<uint32_t>(strip.bgra.size() / sizeof(uint32_t))};
        std::memcpy(image.argb.data(), strip.bgra.data(), strip.bgra.size());
        if (!Upload(t, image, kVanillaRaster)) return false;
        t.key     = std::move(key);
        t.glyphs  = std::move(strip.glyphs);
        t.advance = strip.advance;
        return true;
    }

    const NameplateRenderer::PlateTexture* NameplateRenderer::PrepareBadge(const IconDraw& icon, const LineStyle& line, int pixelHeight)
    {
        if (!HasBadge(icon) || m_NamesFailed) return nullptr;
        PlateTexture& badge = m_Badges.Use(BadgeKey{icon.badge, icon.badgeColor, pixelHeight}, m_Frame);
        return Prepare(badge, icon.badge.c_str(), TextLook{line, icon.badgeColor}, pixelHeight) ? &badge : nullptr;
    }

    bool NameplateRenderer::PrepareOrnament(PlateTexture& t, uint32_t color, int pixelHeight, int width, const LineStyle& shadowLine)
    {
        TextureKey key{"", pixelHeight, width, TextLook{shadowLine, color}};
        if (t.key == key && (t.texture != nullptr || t.unfit)) return true;
        if (!RedrawNow(t.texture != nullptr, m_RedrawMs)) return true;
        const Stopwatch stopwatch(m_RedrawMs);
        auto shadowAt = [](int height) { return static_cast<float>(height) * kOrnamentShadowPerHeight; };
        auto widthAt  = [&](int height) {
            return WholePixels(static_cast<float>(width) * static_cast<float>(height) / static_cast<float>(pixelHeight));
        };
        const std::optional<int> height = RasterThatFits(pixelHeight, m_LargestSide,
            [&](int at) { return ImageSize{widthAt(at), at, BlurMargin(shadowAt(at))}; });
        if (!height)
        {
            LeaveOut(t, std::move(key));
            return true;
        }
        const float shadow = shadowAt(*height);
        if (!Upload(t, Ornament(widthAt(*height), *height, shadow, shadowLine.shadowStrength, color, shadowLine.shadowColor),
                *height))
            return false;
        t.key  = std::move(key);
        t.halo = static_cast<float>(BlurMargin(shadow));
        return true;
    }

    bool NameplateRenderer::PrepareCursor(PlateTexture& t, const EntityState& over, int pixelHeight, const Settings& settings)
    {
        const uint32_t color = CursorColorOf(settings.cursorColor, over, settings.palette);
        const uint32_t edge  = CursorColorOf(settings.cursorEdgeColor, over, settings.palette);
        const int pixelWidth = CursorPixelWidth(pixelHeight, settings.cursorWidth, settings.cursorHeight);
        const int radius     = CursorEdgePixels(pixelHeight, settings.cursorOutlineThickness);
        const CursorStyle style = settings.cursorStyle;
        if (style == CursorStyle::Chocobo && m_Chocobo.argb.empty()) m_Chocobo = ChocoboPicture();
        const Image* picture = style == CursorStyle::Chocobo ? &m_Chocobo : style == CursorStyle::File && m_CursorFile ? &*m_CursorFile : nullptr;
        const CursorKey key{style, style == CursorStyle::File ? m_CursorFileSerial : 0, pixelHeight, pixelWidth, radius, color, edge};
        if (t.texture != nullptr && t.cursorKey == key) return true;
        if (!RedrawNow(t.texture != nullptr, m_RedrawMs)) return true;
        const Stopwatch stopwatch(m_RedrawMs);
        const CursorDrawing drawing = DrawCursor(style, picture, pixelWidth, pixelHeight, radius, color, edge);
        if (!Upload(t, drawing.image, pixelHeight)) return false;
        t.cursorKey = key;
        t.tip       = drawing.tip;
        return true;
    }

    void NameplateRenderer::SetCursorFile(std::optional<Image> picture)
    {
        m_CursorFile = std::move(picture);
        ++m_CursorFileSerial;
    }

    void NameplateRenderer::SetGameFont(std::optional<GameFontFace> face)
    {
        ReleasePlates();
        m_Gdi.SetGameFont(std::move(face));
    }

    bool NameplateRenderer::Upload(PlateTexture& t, const Image& image, int raster)
    {
        float u = 0.0f, v = 0.0f;
        IDirect3DTexture8* texture = CreateTexture(m_Device, image.argb.data(), image.width, image.height, u, v);
        if (texture == nullptr)
        {
            FailNames("Direct3D could not make a " + std::to_string(image.width) + "x" + std::to_string(image.height) + " texture");
            return false;
        }
        ReleaseTexture(t.texture);
        t = PlateTexture{texture, {}, {}, static_cast<float>(image.width), static_cast<float>(image.height), u, v};
        t.raster = raster;
        return true;
    }

    struct NameplateRenderer::PlateFrame
    {
        const Tracker& tracker;
        const PlateScene& scene;
        const Settings& settings;
        float toX, toY;
        const CursorTargets& targets;
        double now;
        uint16_t selfIndex;
        const std::vector<TimerLine>& selfTimers;
        const ActorInfo* you;
        const ActorInfo* candidate; // a pick's
        std::optional<SpellArea> pickedArea;
        std::optional<float> cameraBack;
        float minScale, maxScale;
        LineLook timerLook;
        LineStyle timerLine;
        uint32_t timerUpColor;
        LineStyle badgeLine;
        // The plates whose names HeadsUp draws, to stack: each one's box and which quads are its.
        struct Stacked
        {
            Plate* plate;
            PlateBox box;
            int rank;
            float depth;
            uint16_t index;
            size_t quads, quadsEnd, cursors, cursorsEnd, shown;
            float centerX;     // where its line down to where it stood goes
            uint32_t color;    // its bottom line's text color, the line's
            uint32_t alpha;    // and its opacity
            bool gamesName;    // around a name the game draws, which the hook moves: none of its quads are
        };
        std::vector<Stacked> stacked{};
        // Cursors are drawn after every nameplate, so another name never covers one.
        std::vector<Quad> cursorQuads{};
        // m_Shown's entries are filled in place, so their lines' text keeps its room from frame to frame.
        size_t shownCount = 0;

        void AddQuad(std::vector<Quad>& into, IDirect3DTexture8* texture, float x, float y, float width, float height, float u,
            float v, float depth, uint32_t tint, int rank, uint32_t alpha) const
        {
            // Whole pixels in the target keep the text as sharp as it was drawn.
            const GpuQuad quad{texture, std::round(x * toX), std::round(y * toY), width, height, 0.0f, u, v, depth,
                WithAlpha(tint, alpha)};
            into.push_back(Quad{quad, rank});
        }
        // Text, the ornament and the cursor, whose textures have square pixels.
        void AddSquare(std::vector<Quad>& into, const PlateTexture& t, float x, float y, float fit, float depth, int rank,
            uint32_t alpha) const
        {
            if (t.unfit) return;
            const SquareQuad q = PlaceSquarePixels(x, y, t.width, t.height, t.halo, fit, toX, toY);
            AddQuad(into, t.texture, q.x, q.y, q.width, q.height, t.u, t.v, depth, kWhite, rank, alpha);
        }
        // A texture shown at this height as the layout places it: on screen, without its halo.
        ItemSize BoxOf(const PlateTexture& t, float shown) const
        {
            const float scale = FitOf(shown, t.raster) / toY;
            return ItemSize{(t.width - 2.0f * t.halo) * scale, (t.height - 2.0f * t.halo) * scale, t.inkTop * scale,
                t.inkBottom * scale};
        }
    };

    void NameplateRenderer::Update(const Tracker& tracker, const PlateScene& scene, const Settings& settings, float toX,
        float toY, const CursorTargets& targets, double now, uint16_t selfIndex, const std::vector<TimerLine>& selfTimers,
        std::optional<SpellArea> pickedArea)
    {
        ++m_Frame;
        m_RedrawMs = 0.0;
        m_Quads.clear();
        m_CursorNames.clear();
        // Every plate but yours is sized by how far its owner is from you, with the camera's own distance behind you
        // added: unlike the game's name size, that changes smoothly as you walk and not at all as the camera turns.
        const ActorInfo* you                   = tracker.FindIndex(selfIndex);
        const std::optional<DrawnName> ownName = scene.nameOf(selfIndex, false);
        const float ownDepth                   = ownName ? ownName->depth : 0.0f;
        const LineLook timerLook               = TimerLook(settings);
        PlateFrame frame{.tracker = tracker,
            .scene                = scene,
            .settings             = settings,
            .toX                  = toX,
            .toY                  = toY,
            .targets              = targets,
            .now                  = now,
            .selfIndex            = selfIndex,
            .selfTimers           = selfTimers,
            .you                  = you,
            .candidate            = tracker.FindIndex(targets.subTarget),
            .pickedArea           = pickedArea,
            .cameraBack           = you != nullptr ? CameraBehind(ownDepth, scene.camera, you->feet) : std::nullopt,
            .minScale             = static_cast<float>(settings.scaleMin) / kPercent,
            .maxScale             = static_cast<float>(settings.scaleMax) / kPercent,
            .timerLook            = timerLook,
            .timerLine            = StyleOf(timerLook),
            .timerUpColor         = ToArgb(settings.palette.aggression[static_cast<int>(Nature::Placeholder)]),
            .badgeLine            = BadgeLineStyle(settings)};
        if (NameplatesOn(settings) && !m_NamesFailed && m_Device != nullptr)
            for (const ActorPtr actor : tracker.Actors())
                if (const ActorInfo* info = tracker.Find(actor); info != nullptr && !UpdatePlate(*info, frame)) break;
        m_Shown.resize(frame.shownCount);
        StackPlates(frame);

        m_PlateCursors = m_CursorNames.size();
        std::stable_sort(m_Quads.begin(), m_Quads.end(),
            [](const Quad& a, const Quad& b) { return DrawnBefore(a.rank, a.gpu.depth, b.rank, b.gpu.depth); });
        m_Quads.insert(m_Quads.end(), frame.cursorQuads.begin(), frame.cursorQuads.end());

        for (auto it = m_Plates.begin(); it != m_Plates.end();)
        {
            if (it->second.frame == m_Frame)
            {
                ++it;
                continue;
            }
            ReleasePlate(it->second);
            it = m_Plates.erase(it);
        }
        for (PlateTexture& badge : m_Badges.TakeIdle(m_Frame, kIdleFrames))
            ReleaseTexture(badge.texture);
        m_Gdi.Sweep();
    }

    bool NameplateRenderer::UpdatePlate(const ActorInfo& info, PlateFrame& f)
    {
        const Settings& settings     = f.settings;
        const CursorTargets& targets = f.targets;
        const PlateScene& scene      = f.scene;

        const bool self                = info.index == f.selfIndex;
        // The game's own name is left at the size the game gives it, a pick's candidate included.
        const bool gamesNames          = settings.forceVanillaText;
        std::optional<DrawnName> drawn = scene.nameOf(info.index, info.index == targets.subTarget && !gamesNames);
        if (self && drawn && scene.camera != nullptr)
            if (const std::optional<NameMemory> seen = RememberName(*drawn, *scene.camera, info.feet)) m_OwnName = seen;
        // Your timers alone, where your name would be, while the game draws none for you.
        const bool timersOnly = self && !drawn && m_OwnName && scene.camera != nullptr && !f.selfTimers.empty() &&
                                TimersWithoutName(settings, f.tracker.Player());
        if (timersOnly) drawn = StandInName(*m_OwnName, *scene.camera, info.feet, scene.width);
        if (!drawn) return true;
        const DrawnName& gameName = *drawn;
        // Checked where our name goes: a seated player's head can be in view with the game's name above the screen.
        const ScreenBox placed = PlaceName(gameName.box, scene.camera, info.feet, info.pose);
        if (!NameOnScreen(placed, scene.width, scene.height)) return true;
        // The game drawing the name this frame is all a plate's lines wait for.
        ComposedPlate composed = timersOnly ? ComposedPlate{} : ComposePlate(info, f.tracker.Player(), settings, gameName.color);
        if (m_Icons.Failed()) DropIcons(composed);
        const auto hasBar = [](const ComposedLine& line) {
            return std::ranges::any_of(line.items, [](const PlateItem& item) { return item.kind == ItemKind::Bar; });
        };
        if (std::ranges::any_of(composed.lines, hasBar) && !SolidReady()) DropBars(composed);
        // A plate around a name the game draws has the hook move that name: no Vanilla row's, nor your timers alone.
        const bool movesName = gamesNames && !composed.lines.empty();
        // Such a name is where the hook had the game draw it, a frame behind where its plate now belongs.
        ScreenBox anchor = placed;
        if (movesName)
        {
            anchor = gameName.box;
            anchor.minY += gameName.moved;
            anchor.maxY += gameName.moved;
        }
        const TargetState target = TargetStateOf(info.index, targets);
        const bool showCursor    = !timersOnly && CursorShown(info.index, settings, f.tracker.Player(), targets);
        const TargetState under  = showCursor ? TargetUnderPick(info.index, targets) : TargetState::None;
        const bool timersHere =
            self && !f.selfTimers.empty() && !HiddenInEvent(settings, f.tracker.Player());
        if (composed.lines.empty() && !showCursor && !timersHere) return true;
        Plate& p = m_Plates[info.index];
        const int rank       = PlateRank(info.index, targets);
        const uint32_t alpha = PlateAlpha(settings.opacity, rank, targets.target != 0, info.distance);
        p.frame              = m_Frame;

        // Yours, and any plate while the camera or you are not known, is sized by its name's distance.
        const float sized = f.cameraBack && !self
                                ? ScaleAtDistance(*f.cameraBack + Distance(info.feet, f.you->feet), f.minScale, f.maxScale)
                                : NameScale(gameName.depth, gameName.box.Height(), scene.height, f.minScale, f.maxScale);
        // With no spell known, the game's growth says who is in reach.
        float grown          = 1.0f;
        const bool candidate = targets.subTarget != 0 && info.index == targets.subTarget;
        if (candidate)
            grown = CandidateGrowth(settings.spellReachScale, info.state, targets.inRange);
        else if (targets.subTarget != 0)
            grown = ReachGrowth(settings.spellReachScale, gameName.grown, f.pickedArea && f.candidate != nullptr
                                                    ? std::optional(InSpellReach(*f.pickedArea, f.candidate->feet,
                                                          info.feet, info.state))
                                                    : std::nullopt);
        p.scale                 = EaseScale(p.scale, sized, f.now - p.scaleTime);
        p.grown                 = ShownGrowth(p.grown, grown, f.now - p.scaleTime, candidate, settings.snapInRange, p.snapped);
        p.snapped               = candidate && settings.snapInRange;
        p.scaleTime             = f.now;
        const bool scales       = settings.scaleWithDistance || gamesNames;
        // Around the game's own name a plate is as big as the game draws that name, growth and all, at once. The
        // cursor keeps its own size.
        const float scale       = gamesNames ? VanillaScale(gameName.box.Height(), static_cast<float>(settings.baseSize))
                                             : (scales ? p.scale : 1.0f) * p.grown;
        const float timerShown  = f.timerLook.textSize * scale * f.toY;
        const float cursorScale = settings.scaleCursor ? p.scale * p.grown : 1.0f;
        const float cursorShown = static_cast<float>(settings.cursorHeight) * cursorScale * f.toY;
        auto raster             = [&](float shown, int current) {
            return scales ? RasterHeight(shown, current) : FixedRasterHeight(shown);
        };
        // A line's text height and a run's badge text height, in the image.
        auto textShown  = [&](const ComposedLine& line) { return line.look.textSize * scale * f.toY; };
        auto badgeShown = [&](const RunShape& run) { return run.iconSize * kBadgeShare * f.toY; };
        p.cursorRaster = CursorRaster(cursorShown, p.cursorRaster, settings.scaleCursor, settings.cursorHeight);
        const OrnamentSettings& ornament = settings.Kind(PlateKindOf(info.state)).ornament;
        const float ornamentShown        = static_cast<float>(ornament.height) * scale * f.toY;

        // With the game drawing the names, the other lines' text is the game's own letters, as long as its font was read.
        const GameFontFace* letters = gamesNames ? m_Gdi.GameFont() : nullptr;
        // A name unit of a line: the name's own, by the line's height against the name's.
        auto unitsOf = [&](const ComposedLine& line) {
            const float share = gameName.box.Height() > 0.0f ? textShown(line) / f.toY / gameName.box.Height() : 0.0f;
            return ScreenPoint{gameName.unitX * share, gameName.unitY * share};
        };
        bool lineUsed[kPlateLines] = {};
        m_LeftOut.clear();
        // Each design line's text textures, its rows' one after another. False once GDI or Direct3D refused one.
        size_t textsUsed[kPlateLines] = {};
        auto prepareTexts = [&]() {
            for (const ComposedLine& line : composed.lines)
            {
                LineTextures& lt      = p.lines[line.source];
                lineUsed[line.source] = true;
                lt.raster             = raster(textShown(line), lt.raster);
                TextLook look{StyleOf(line.look), line.look.color};
                if (line.look.glow > 0.0f)
                {
                    look.glow         = line.look.glowColor;
                    look.glowStrength = line.look.glow;
                    look.glowSize     = line.look.glowSize;
                }
                size_t& texts = textsUsed[line.source];
                for (const PlateItem& item : line.items)
                {
                    if (item.kind != ItemKind::Text) continue;
                    if (texts == lt.texts.size()) lt.texts.emplace_back();
                    PlateTexture& text = lt.texts[texts++];
                    if (!(letters != nullptr ? PrepareVanilla(text, item.text.c_str(), *letters)
                                             : Prepare(text, item.text.c_str(), look, lt.raster)))
                        return false;
                    m_LeftOut.push_back(text.unfit);
                }
            }
            for (int source = 0; source < kPlateLines; ++source)
            {
                LineTextures& lt = p.lines[source];
                for (size_t extra = textsUsed[source]; extra < lt.texts.size(); ++extra)
                    ReleaseTexture(lt.texts[extra].texture);
                lt.texts.resize(textsUsed[source]);
            }
            return true;
        };
        if (!prepareTexts()) return false;
        // A text that fits no texture leaves the plate before it is measured, so nothing keeps room for it.
        if (std::ranges::any_of(m_LeftOut, [](uint8_t leftOut) { return leftOut != 0; })) DropTexts(composed, m_LeftOut);
        const size_t lineCount      = composed.lines.size();
        const OrnamentAt ornamentAt = OrnamentLineOf(composed);
        // The plate's texts are its lines' textures in order, less the ones left out.
        auto nextText = [](const LineTextures& lt, size_t& at) -> const PlateTexture& {
            while (lt.texts[at].unfit)
                ++at;
            return lt.texts[at++];
        };
        bool anyBadge = false;
        m_IconBadges.clear();
        if (m_Inputs.size() < lineCount) m_Inputs.resize(lineCount);
        m_TextStart.resize(lineCount);
        size_t textAt[kPlateLines] = {};
        // Each line's sizes for the layout, with its badges and the ornament over it. False as above.
        auto measureLines = [&]() {
            for (size_t i = 0; i < lineCount; ++i)
            {
                const ComposedLine& line = composed.lines[i];
                LineTextures& lt         = p.lines[line.source];
                m_TextStart[i]           = textAt[line.source];
                size_t& text             = textAt[line.source];
                m_TextSizes.clear();
                for (size_t j = 0; j < line.items.size(); ++j)
                {
                    const PlateItem& item = line.items[j];
                    if (item.kind == ItemKind::Text)
                    {
                        const PlateTexture& t = nextText(lt, text);
                        const ScreenPoint unit = unitsOf(line);
                        m_TextSizes.push_back(letters != nullptr ? ItemSize{t.advance * unit.x, kLetterUnits * unit.y, 0.0f,
                                                                       kLetterUnits * unit.y}
                                                                 : f.BoxOf(t, textShown(line)));
                    }
                    if (item.kind == ItemKind::GameName)
                        m_TextSizes.push_back(ItemSize{gameName.width, gameName.box.Height(), 0.0f, gameName.box.Height()});
                    if (std::ranges::any_of(item.icons, HasBadge))
                    {
                        p.badgeRaster = raster(badgeShown(ShapeOfRun(line, j, scale)), p.badgeRaster);
                        anyBadge      = true;
                    }
                    for (const IconDraw& draw : item.icons)
                        m_IconBadges.push_back(PrepareBadge(draw, f.badgeLine, p.badgeRaster));
                }
                MeasureLine(line, m_TextSizes, scale, m_Inputs[i]);
                // Without the name's width there are no edges to align a line against.
                if (gamesNames && gameName.width <= 0.0f) m_Inputs[i].align = Align::Center;
                if (static_cast<int>(i) != ornamentAt.line) continue;
                lt.ornamentRaster = raster(ornamentShown, lt.ornamentRaster);
                const int width   = WholePixels(static_cast<float>(lt.ornamentRaster) * static_cast<float>(ornament.width) /
                                                static_cast<float>(ornament.height));
                if (!PrepareOrnament(lt.ornament, composed.ornamentColor, lt.ornamentRaster, width, StyleOf(line.look)))
                    return false;
                const ItemSize box         = f.BoxOf(lt.ornament, ornamentShown);
                m_Inputs[i].ornamentWidth  = box.width;
                m_Inputs[i].ornamentHeight = box.height;
                m_Inputs[i].ornamentUnder  = ornamentAt.under;
            }
            return true;
        };
        if (!measureLines() ||
            (showCursor && !PrepareCursor(p.cursor, CursorState(info.state, target), p.cursorRaster, settings)) ||
            (under != TargetState::None &&
                !PrepareCursor(p.cursorUnder, CursorState(info.state, under), p.cursorRaster, settings)))
            return false;
        const int ornamentSource =
            ornamentAt.line != kNoOrnament ? composed.lines[static_cast<size_t>(ornamentAt.line)].source : kNoOrnament;
        for (int source = 0; source < kPlateLines; ++source)
        {
            LineTextures& lt = p.lines[source];
            if (!lineUsed[source])
                ReleaseLine(lt);
            else if (source != ornamentSource)
            {
                ReleaseTexture(lt.ornament.texture);
                lt.ornamentRaster = 0;
            }
        }
        if (!anyBadge) p.badgeRaster = 0;
        for (size_t i = timersHere ? f.selfTimers.size() : 0; i < p.timers.size(); ++i)
            ReleaseTexture(p.timers[i].texture);
        p.timers.resize(timersHere ? f.selfTimers.size() : 0);
        p.timerRaster   = timersHere ? raster(timerShown, p.timerRaster) : 0;
        int timersReady = 0;
        for (; timersReady < static_cast<int>(p.timers.size()); ++timersReady)
        {
            const TimerLine& line = f.selfTimers[timersReady];
            const TextLook look{f.timerLine, line.up ? f.timerUpColor : f.timerLook.color};
            if (!Prepare(p.timers[timersReady], line.text.c_str(), look, p.timerRaster)) break;
        }

        const ItemSize cursorBox = showCursor ? f.BoxOf(p.cursor, cursorShown) : ItemSize{};
        float timerHeight        = 0.0f;
        for (int i = 0; i < timersReady; ++i)
            timerHeight = std::max(timerHeight, f.BoxOf(p.timers[i], timerShown).height);
        const float raise = lineCount > 0 ? static_cast<float>(settings.nameRaise) * scale : 0.0f;
        if (!movesName)
        {
            anchor.minY -= raise;
            anchor.maxY -= raise;
        }
        // Where the plate belongs this frame without its rise, under where its lines are drawn.
        const float settle = movesName ? placed.minY - gameName.box.minY - raise - gameName.moved : 0.0f;
        const PlateLayout layout = LayoutPlate(anchor, std::span<const LineInput>(m_Inputs.data(), lineCount),
            cursorBox.width, cursorBox.height, p.cursor.tip, timersReady, timerHeight,
            static_cast<float>(settings.cursorRaise) * cursorScale);
        const float depth      = gameName.depth;
        const size_t firstQuad = m_Quads.size(), firstCursor = f.cursorQuads.size();
        auto addText = [&](const PlateTexture& t, float x, float y, float shown) {
            f.AddSquare(m_Quads, t, x, y, FitOf(shown, t.raster), depth, rank, alpha);
        };
        // One quad a letter, where and how the name routine would draw it: no whole pixels.
        auto addLetters = [&](const PlateTexture& t, float x, float y, const ComposedLine& line) {
            const ScreenPoint unit = unitsOf(line);
            const uint32_t tint    = DiffuseFor(line.look.color, kNameModulate, alpha);
            for (const StripGlyph& g : t.glyphs)
            {
                GpuQuad quad{t.texture, (x + g.left * unit.x) * f.toX, (y + g.top * unit.y) * f.toY, (g.right - g.left) * unit.x * f.toX,
                    (g.bottom - g.top) * unit.y * f.toY, static_cast<float>(g.u) / t.width * t.u,
                    static_cast<float>(g.u + g.width) / t.width * t.u, static_cast<float>(g.v + g.height) / t.height * t.v, depth, tint};
                quad.vanilla = true;
                quad.v0      = static_cast<float>(g.v) / t.height * t.v;
                m_Quads.push_back(Quad{quad, rank});
            }
        };
        // The lowest line first: each line and ornament above lies over the glow of the name under it.
        for (size_t i = lineCount; i-- > 0;)
        {
            const ComposedLine& line = composed.lines[i];
            const LineTextures& lt   = p.lines[line.source];
            const LinePlace& place   = layout.lines[i];
            size_t text              = m_TextStart[i];
            for (size_t j = 0; j < line.items.size(); ++j)
                if (line.items[j].kind == ItemKind::Text)
                {
                    const PlateTexture& t = nextText(lt, text);
                    if (letters != nullptr)
                        addLetters(t, place.items[j].x, place.items[j].y, line);
                    else
                        addText(t, place.items[j].x, place.items[j].y, textShown(line));
                }
            if (place.ornamentHeight > 0.0f) addText(lt.ornament, place.ornament.x, place.ornament.y, ornamentShown);
        }
        if (f.shownCount == m_Shown.size()) m_Shown.emplace_back();
        Shown& shown     = m_Shown[f.shownCount++];
        shown.index      = info.index;
        shown.nameX      = 0.0f;
        shown.nameY      = 0.0f;
        shown.nameHeight = 0;
        shown.nameColor  = kWhite;
        shown.lines.resize(lineCount);
        bool named       = false;
        // Icons after every text, over the shadows beside them, in the order their badges were prepared in.
        size_t firstBadge = 0;
        for (size_t i = 0; i < lineCount; ++i)
        {
            const ComposedLine& line = composed.lines[i];
            const LinePlace& place   = layout.lines[i];
            float iconSize           = 0.0f;
            int drawn                = 0;
            for (size_t j = 0; j < line.items.size(); ++j)
            {
                const PlateItem& item = line.items[j];
                const ScreenPoint at  = place.items[j];
                const bool gamesName = item.kind == ItemKind::GameName;
                if ((item.name || gamesName) && !named)
                {
                    named            = true;
                    shown.nameX      = at.x;
                    shown.nameY      = at.y;
                    shown.nameHeight = static_cast<int>(std::lround(gamesName ? gameName.box.Height() : textShown(line) / f.toY));
                    shown.nameColor  = line.look.color;
                }
                if (item.kind == ItemKind::Bar)
                {
                    const ItemSize& bar = m_Inputs[i].items[j];
                    const float width   = std::max(1.0f, std::round(bar.width * f.toX));
                    const float height  = std::max(1.0f, std::round(bar.height * f.toY));
                    // Side by side, never the back under the fill: a faded plate would darken its color.
                    const float filled = std::round(width * item.fill);
                    if (filled > 0.0f)
                        f.AddQuad(m_Quads, m_Solid, at.x, at.y, filled, height, m_SolidU, m_SolidV, depth, item.barColor, rank, alpha);
                    if (filled < width)
                        f.AddQuad(m_Quads, m_Solid, at.x + filled / f.toX, at.y, width - filled, height, m_SolidU, m_SolidV, depth,
                            kPlateBarBack, rank, alpha);
                    continue;
                }
                if (item.icons.empty()) continue;
                const RunShape run = ShapeOfRun(line, j, scale);
                iconSize           = run.iconSize;
                for (size_t k = 0; k < item.icons.size(); ++k)
                {
                    const IconDraw& draw    = item.icons[k];
                    const IconTexture* icon = draw.status ? m_Icons.ForStatus(m_Device, OwnPalette(settings).statusIcons,
                                                                *draw.status, m_GameStatusIcon)
                                                          : m_Icons.For(m_Device, draw.icon, draw.paint);
                    if (icon == nullptr) break;
                    const ScreenPoint in = IconInRun(run, item, k);
                    const ScreenPoint spot{at.x + in.x, at.y + in.y};
                    if (draw.status && draw.back)
                    {
                        const StatusBack back = StatusBackBox(*draw.status);
                        if (const IconTexture* picture = m_Icons.For(m_Device, back.icon, std::nullopt))
                            f.AddQuad(m_Quads, picture->texture, spot.x + back.left * run.iconSize * f.toX,
                                spot.y + back.top * run.iconSize * f.toY, back.side * run.iconSize * f.toX,
                                back.side * run.iconSize * f.toY, picture->u, picture->v, depth, kWhite, rank, alpha);
                    }
                    f.AddQuad(m_Quads, icon->texture, spot.x, spot.y, run.iconSize * f.toX, run.iconSize * f.toY, icon->u, icon->v, depth,
                        kWhite, rank, alpha);
                    ++drawn;
                    const PlateTexture* badge = m_IconBadges[firstBadge + k];
                    if (badge == nullptr) continue;
                    const ItemSize box       = f.BoxOf(*badge, badgeShown(run));
                    const ScreenPoint corner = BadgeAt(spot, run.iconSize, box.width, box.height);
                    addText(*badge, corner.x, corner.y, badgeShown(run));
                }
                firstBadge += item.icons.size();
            }
            ShownLine& shownLine = shown.lines[i];
            JoinTexts(line, shownLine.text);
            shownLine.x      = place.left;
            shownLine.y      = place.top;
            shownLine.height = static_cast<int>(std::lround(m_Inputs[i].textHeight > 0.0f ? textShown(line) / f.toY : iconSize));
            shownLine.icons  = drawn;
        }
        if (showCursor)
        {
            // Over everything, as the game's own arrow is: at the name's depth, the target's own model, a
            // door its name sits inside or anything the game has faded out near the camera would hide it.
            const float fit = FitOf(cursorShown, p.cursor.raster);
            float top       = layout.cursor.y + CursorBob(f.now, cursorBox.height, settings.cursorFloat);
            auto addCursor  = [&](const PlateTexture& cursor) {
                const ScreenPoint spot{layout.cursor.x, top};
                const ScreenPoint kept = m_KeepCursors ? KeepOnScreen(spot, cursorBox.width, cursorBox.height, scene.width,
                                                            scene.height, m_CoveredTop)
                                                      : spot;
                // The cursor is no part of the nameplate: it stays whole however faint the plate is.
                f.AddSquare(f.cursorQuads, cursor, kept.x, kept.y, fit, 0.0f, rank, kOpaqueAlpha);
            };
            if (under != TargetState::None)
            {
                addCursor(p.cursorUnder);
                top -= cursorBox.height * kPickedCursorRise;
            }
            addCursor(p.cursor);
            m_CursorNames.push_back(CursorName{info.index, gameName.box});
        }
        for (int i = 0; i < timersReady; ++i)
        {
            const PlateTexture& t = p.timers[i];
            addText(t, layout.centerX - f.BoxOf(t, timerShown).width / 2.0f,
                layout.timersY + static_cast<float>(i) * layout.timerStep, timerShown);
        }
        // Only a name HeadsUp draws can move, or one the game draws under Force Vanilla Text, which the hook moves a
        // frame later: its lines stay with it, so its box is stacked from where it belongs and nothing of it is shifted.
        if (settings.stackNames && lineCount > 0)
        {
            PlateBox box = BoxOf(layout);
            box.top += settle;
            box.bottom += settle;
            f.stacked.push_back(PlateFrame::Stacked{&p, box, rank, depth, info.index, firstQuad, m_Quads.size(), firstCursor,
                f.cursorQuads.size(), f.shownCount - 1, layout.centerX, composed.lines.back().look.color, alpha, movesName});
        }
        else
            p.rise = 0.0f;
        p.move = movesName ? NameMove(placed.minY - gameName.box.minY, raise) : 0.0f;
        return true;
    }

    bool NameplateRenderer::SolidReady()
    {
        if (m_Solid == nullptr && !m_SolidRefused)
        {
            m_Solid        = CreateTexture(m_Device, &kWhite, 1, 1, m_SolidU, m_SolidV);
            m_SolidRefused = m_Solid == nullptr;
        }
        return m_Solid != nullptr;
    }

    void NameplateRenderer::StackPlates(PlateFrame& f)
    {
        // Your target's plate first, then nearer ones, keep their places, and each plate another would cover rises
        // over it, by whole pixels of the image so its text stays sharp.
        std::ranges::sort(f.stacked, [](const PlateFrame::Stacked& a, const PlateFrame::Stacked& b) {
            if (a.rank != b.rank) return a.rank > b.rank;
            return a.depth != b.depth ? a.depth < b.depth : a.index < b.index;
        });
        std::vector<PlateBox> boxes;
        for (const PlateFrame::Stacked& s : f.stacked)
            boxes.push_back(s.box);
        const std::vector<float> rises = StackRises(boxes, kStackGap);
        if (f.settings.stackLine && !f.stacked.empty()) SolidReady();
        for (size_t i = 0; i < f.stacked.size(); ++i)
        {
            const PlateFrame::Stacked& s = f.stacked[i];
            Plate& p                     = *s.plate;
            p.rise                       = EaseRise(p.rise, rises[i], f.now - p.riseTime);
            p.riseTime                   = f.now;
            const float up               = s.gamesName ? 0.0f : std::round(p.rise * f.toY);
            if (s.gamesName) p.move -= p.rise;
            for (size_t q = s.quads; q < s.quadsEnd; ++q)
                m_Quads[q].gpu.y -= up;
            // A cursor kept on screen must not rise back over the top edge with its plate.
            for (size_t q = s.cursors; q < s.cursorsEnd; ++q)
            {
                GpuQuad& cursor = f.cursorQuads[q].gpu;
                cursor.y -= up;
                if (m_KeepCursors)
                    cursor.y = KeepOnScreen(ScreenPoint{cursor.x, cursor.y}, cursor.width, cursor.height, f.scene.width * f.toX,
                        f.scene.height * f.toY, m_CoveredTop * f.toY).y;
            }
            // Drawn after the plate it belongs to, in the plate's rank and at its depth.
            if (const std::optional<PlateBox> line = StackLeader(s.centerX, s.box.bottom, p.rise, kStackLineWidth);
                line && f.settings.stackLine && m_Solid != nullptr)
                f.AddQuad(m_Quads, m_Solid, line->left, line->top, std::max(1.0f, std::round((line->right - line->left) * f.toX)),
                    (line->bottom - line->top) * f.toY, m_SolidU, m_SolidV, s.depth, s.color, s.rank, s.alpha);
            if (s.gamesName) continue;
            Shown& shown = m_Shown[s.shown];
            if (shown.nameHeight > 0) shown.nameY -= p.rise;
            for (ShownLine& line : shown.lines)
                line.y -= p.rise;
        }
    }

    std::vector<LoneCursor> NameplateRenderer::LoneCursorsDue(const Settings& settings, const PlayerState& player,
        const CursorTargets& targets, float screenWidth, float screenHeight) const
    {
        if (!NameplatesOn(settings) || m_NamesFailed || m_Device == nullptr) return {};
        std::vector<uint16_t> withNameplateCursor;
        for (size_t i = 0; i < m_PlateCursors; ++i)
            withNameplateCursor.push_back(m_CursorNames[i].index);
        std::vector<LoneCursor> lone = LoneCursors(targets, settings, player, withNameplateCursor);
        std::erase_if(lone, [&](const LoneCursor& c) { return !AnchorOnScreen(c.x, c.y, screenWidth, screenHeight); });
        return lone;
    }

    void NameplateRenderer::DrawLoneCursors(const std::vector<LoneCursor>& lone, const Settings& settings, double now,
        float screenWidth, float screenHeight)
    {
        m_CursorNames.resize(m_PlateCursors);
        const float shown = static_cast<float>(settings.cursorHeight);
        std::vector<GpuQuad> quads;
        // Each its own texture: one cursor's picture redrawn for another's colors would release the one a quad holds.
        if (m_LoneCursors.size() < lone.size()) m_LoneCursors.resize(lone.size());
        for (size_t i = 0; i < lone.size(); ++i)
        {
            const LoneCursor& cursor = lone[i];
            PlateTexture& t          = m_LoneCursors[i];
            // A target with no name is no entity HeadsUp knows: a door, read as the NPC or object it is.
            if (!PrepareCursor(t, CursorState(EntityState{}, cursor.target), CursorRaster(shown, 0, false, settings.cursorHeight), settings))
                break;
            const float fit       = FitOf(shown, t.raster);
            const float width     = t.width * fit, height = t.height * fit;
            const ScreenPoint at = CursorAtAnchor(cursor.x, cursor.y, width, height, t.tip, static_cast<float>(settings.cursorRaise));
            const ScreenPoint kept = KeepOnScreen(ScreenPoint{at.x, at.y + CursorBob(now, height, settings.cursorFloat)}, width,
                height, screenWidth, screenHeight, m_CoveredTop);
            const SquareQuad q = PlaceSquarePixels(kept.x, kept.y, t.width, t.height, t.halo, fit, 1.0f, 1.0f);
            quads.push_back(GpuQuad{t.texture, std::round(q.x), std::round(q.y), q.width, q.height, 0.0f, t.u, t.v, 0.0f, kWhite});
            m_CursorNames.push_back(CursorName{cursor.index, ScreenBox{}});
        }
        if (quads.empty()) return;
        SetQuadStates(m_Device, false);
        for (const GpuQuad& quad : quads)
            DrawQuad(m_Device, quad, false);
        m_Device->SetTexture(0, nullptr);
    }

    void NameplateRenderer::ReleaseLine(LineTextures& line)
    {
        for (PlateTexture& text : line.texts)
            ReleaseTexture(text.texture);
        line.texts.clear();
        ReleaseTexture(line.ornament.texture);
        line.raster         = 0;
        line.ornamentRaster = 0;
    }

    void NameplateRenderer::ReleasePlate(Plate& plate)
    {
        for (LineTextures& line : plate.lines)
            ReleaseLine(line);
        ReleaseTexture(plate.cursor.texture);
        ReleaseTexture(plate.cursorUnder.texture);
        for (PlateTexture& timer : plate.timers)
            ReleaseTexture(timer.texture);
        plate.timers.clear();
    }

    void NameplateRenderer::Clear()
    {
        m_Quads.clear();
        m_Shown.clear();
        m_CursorNames.clear();
        m_PlateCursors = 0;
        // No plate is drawn, so no name the game draws is moved for one.
        for (auto& [index, plate] : m_Plates)
            plate.move = 0.0f;
    }

    float NameplateRenderer::NameMoveOf(uint16_t index) const
    {
        const auto plate = m_Plates.find(index);
        return plate != m_Plates.end() && plate->second.frame == m_Frame ? plate->second.move : 0.0f;
    }

    void NameplateRenderer::ReleasePlates()
    {
        for (auto& [index, plate] : m_Plates)
            ReleasePlate(plate);
        m_Plates.clear();
        for (PlateTexture& cursor : m_LoneCursors)
            ReleaseTexture(cursor.texture);
        m_LoneCursors.clear();
        for (PlateTexture& badge : m_Badges.TakeAll())
            ReleaseTexture(badge.texture);
        ReleaseTexture(m_Solid);
        m_SolidRefused = false;
        m_Gdi.Release();
    }

    void NameplateRenderer::Draw(bool depthTest)
    {
        if (m_Quads.empty() || m_Device == nullptr) return;
        SetQuadStates(m_Device, depthTest);
        bool vanilla = false;
        for (const Quad& q : m_Quads)
        {
            if (std::exchange(vanilla, q.gpu.vanilla) != q.gpu.vanilla) SetQuadStage(m_Device, q.gpu.vanilla);
            DrawQuad(m_Device, q.gpu, depthTest);
        }
        m_Device->SetTexture(0, nullptr); // the plates' textures may be released before the game binds its own
    }

    void NameplateRenderer::Release()
    {
        ReleasePlates();
        m_Icons.Release();
        Clear();
    }

    std::string NameplateRenderer::TakeNameFailure() { return std::exchange(m_NameFailure, std::string()); }

    std::string NameplateRenderer::TakeIconFailure() { return m_Icons.TakeFailure(); }
}
