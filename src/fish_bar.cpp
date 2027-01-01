#include "fish_bar.h"

#include "bar_document.h"
#include "markup.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace headsup
{
    namespace
    {
        constexpr float kFramePad   = 3.0f; // pixels between its frame and its socket
        constexpr float kFrameRound = 4.0f;

        constexpr float kNameLineShare = 1.2f; // of its text size
        constexpr float kCatchesGap = 4.0f;          // pixels between the list and the bar, or its text
        constexpr float kBarBorder  = 1.0f;          // its border, which what hangs off it is placed inside of
        constexpr float kBackPad    = 8.0f;          // from the background's edges to what it holds
        constexpr float kPercentColumn = 4.5f;       // ems, wide enough for "100%" and "Skill Up"
        constexpr const char* kCatchesHeader[] = {"Could Be", "Odds", "Skill Up"};

        std::string CatchesRml(const std::vector<FishBarRow>& rows)
        {
            std::string rml = std::string("<div class=\"row head\"><span class=\"n\">") + kCatchesHeader[0] +
                              "</span><span class=\"p\">" + kCatchesHeader[1] + "</span><span class=\"p\">" +
                              kCatchesHeader[2] + "</span></div>";
            for (const FishBarRow& row : rows)
                rml += "<div class=\"row\"><span class=\"n\">" + EscapedRml(row.name) + "</span><span class=\"p\">" +
                       EscapedRml(row.odds) + "</span><span class=\"p\">" + EscapedRml(row.skillUp) + "</span></div>";
            return rml;
        }

        template <typename Look>
        std::string FishBarRml(const Look& look)
        {
            const BarPalette& p     = look.palette;
            const int height        = look.height, textSize = look.textSize;
            const std::string& font = look.font;
            const float nameHeight = static_cast<float>(FishNameHeight(textSize));
            const std::string start = RcssColor(look.fill.value_or(p.accent)), end = RcssColor(look.fill.value_or(p.accentEnd));
            std::string css = "body{display:block;width:100%;height:100%;pointer-events:none;z-index:5;}";
            css += "div{display:block;}";
            css += std::string(".") + kHiddenClass + "{display:none;}";
            css += std::string("#") + kFishBarId + "{position:absolute;box-sizing:border-box;height:" +
                   Px(static_cast<float>(height)) + ";padding:" + Px(kFramePad) + ";border:" + Px(kBarBorder) + " " +
                   RcssColor(p.panelBorder) + ";border-radius:" + Px(kFrameRound) + ";decorator:vertical-gradient(" +
                   RcssColor(p.panelTop) + " " + RcssColor(p.panelBottom) + ");" +
                   (look.draggable ? "pointer-events:auto;drag:drag;" : "") + "}";
            css += ".socket{height:100%;" + SocketRules(kFrameRound / 2.0f) + "}";
            css += std::string("#") + kFishFillId + "{height:100%;decorator:horizontal-gradient(" + start + " " + end + ");}";
            css += std::string("#") + kFishNameId + "{position:absolute;top:" + Px(-nameHeight - kBarBorder) +
                   ";white-space:pre;font-family:\"" + font + "\";font-size:" + Px(static_cast<float>(textSize)) +
                   ";line-height:" + Px(nameHeight) + ";color:" + RcssColor(p.text) + ";" + ShadowEffect(textSize) + "}";
            css += std::string("#") + kFishCatchesId + "{position:absolute;left:0px;width:100%;font-family:\"" + font + "\";font-size:" +
                   Px(static_cast<float>(textSize)) + ";color:" + RcssColor(p.text) + ";" + ShadowEffect(textSize) + "}";
            css += ".row{display:flex;}.row .n{flex:1;white-space:nowrap;}.row .p{width:" + std::to_string(kPercentColumn) +
                   "em;text-align:right;}.head{color:" + RcssColor(p.subtitle) + ";}";
            if (look.background)
            {
                // Behind the bar's own frame only while #fishbar has no z-index, transform or filter.
                const std::string back = std::string("#") + kFishBackId;
                css += back + "{position:absolute;box-sizing:border-box;z-index:-1;}";
                css += ThemedBoxRules(back, p, static_cast<float>(look.rounding), look.skin);
            }
            return "<rml><head><style>" + css + "</style></head><body id=\"" + std::string(kFishBarDocument) +
                   "\"><div id=\"" + kFishBarId + "\" class=\"" + kHiddenClass + "\"><div id=\"" + kFishNameId +
                   "\"></div><div class=\"socket\"><div id=\"" + kFishFillId + "\"></div></div><div id=\"" + kFishCatchesId +
                   "\" class=\"" + kHiddenClass + "\"></div>" +
                   (look.background ? std::string("<div id=\"") + kFishBackId + "\">" + (look.skin ? kArtRml : "") + "</div>" : std::string()) +
                   "</div></body></rml>";
        }
    }

    std::optional<float> FishShare(const FishStamina& fish)
    {
        if (fish.full <= 0) return std::nullopt;
        return std::clamp(static_cast<float>(fish.drawn) / static_cast<float>(fish.full), 0.0f, 1.0f);
    }

    namespace
    {
        constexpr const char* kNoFigure = "-";
        constexpr const char* kQuestNote = "Quest", *kNmNote = "NM";
        std::string Percent(int value) { return std::to_string(value) + "%"; }
    }

    FishBarRow CatchRow(std::string name, const HookOdds& odds)
    {
        return FishBarRow{std::move(name), Percent(odds.odds), odds.skillUp ? Percent(*odds.skillUp) : kNoFigure};
    }

    FishBarRow MonsterRow(const FishMonster& monster)
    {
        return FishBarRow{monster.name, monster.quest ? kQuestNote : monster.nm ? kNmNote : kNoFigure, kNoFigure};
    }

    bool FishSpent(const FishStamina& fish) { return fish.full > 0 && fish.now <= 0; }

    ScreenBox VerticesBox(const void* vertices, uint32_t count, uint32_t stride)
    {
        ScreenBox box;
        const auto* bytes = static_cast<const uint8_t*>(vertices);
        for (uint32_t v = 0; v < count; ++v)
        {
            float xy[2];
            std::memcpy(xy, bytes + static_cast<size_t>(v) * stride, sizeof(xy));
            box.Add(xy[0], xy[1]);
        }
        return box;
    }

    bool AboveWindow(const ScreenBox& box, const WindowRect& window) { return box.valid && box.maxY <= window[1]; }

    bool FishHooked(uint32_t status) { return status == kHookedStatus || status == kOldHookedStatus; }

    int FishNameHeight(int textSize) { return static_cast<int>(std::lround(static_cast<float>(textSize) * kNameLineShare)); }

    namespace
    {
        // Past the screen's middle, across or down; a bar right on it is not.
        bool InFarHalf(float at, float size, float screen) { return at + size / 2.0f > screen / 2.0f; }

        float KeptOn(float at, float size, float before, float after, float screen)
        {
            const float last  = std::max(0.0f, screen - size);
            const float first = std::min(before, last);
            return std::clamp(at, first, std::max(first, last - after));
        }
    }

    FishPlace FishBarAsked(int x, int y, int width, int height, float screenWidth, float screenHeight)
    {
        return FishPlace{x == kFishBarUnplaced ? (screenWidth - static_cast<float>(width)) / 2.0f : static_cast<float>(x),
            y == kFishBarUnplaced ? std::round(screenHeight * kFishBarStartDown) + static_cast<float>(kDefaultFishBarHeight - height)
                                  : static_cast<float>(y)};
    }

    FishPlace FishBarPlace(FishPlace asked, float width, float height, const FishReach& reach, float screenWidth,
        float screenHeight)
    {
        return FishPlace{KeptOn(asked.x, width, reach.left, reach.right, screenWidth),
            KeptOn(asked.y, height, reach.up, reach.down, screenHeight)};
    }

    int KeptEdge(int at, int was, int now, int screen)
    {
        if (at == kFishBarUnplaced || screen <= 0 ||
            !InFarHalf(static_cast<float>(at), static_cast<float>(was), static_cast<float>(screen)))
            return at;
        return std::max(0, at + was - now);
    }

    bool FishBar::Update(Rml::Context* context, const BarPalette& palette, const std::optional<SkinFrame>& skin,
        Settings& settings, const std::optional<FishBarView>& view)
    {
        if (!view && m_Document == nullptr) return false;
        const Look look{palette, settings.fishBarHeight, settings.fishBarTextSize, view ? view->font : m_Look.font,
            view ? view->fill : m_Look.fill, settings.fishBarDraggable, settings.fishBarBackground,
            settings.windowRounding, skin};
        if (m_Document != nullptr && !(look == m_Look)) Close();
        if (m_Document == nullptr)
        {
            m_Document = context->LoadDocumentFromMemory(FishBarRml(look), kFishBarDocument);
            if (m_Document == nullptr) return false;
            m_Look = look;
            m_Line.clear();
            m_Bar  = m_Document->GetElementById(kFishBarId);
            m_Fill = m_Document->GetElementById(kFishFillId);
            m_Name = m_Document->GetElementById(kFishNameId);
            m_Catches = m_Document->GetElementById(kFishCatchesId);
            m_Back = m_Document->GetElementById(kFishBackId);
            m_Rows.clear();
            m_TextWidth = m_ListHeight = 0.0f;
            for (const Rml::EventId id : {Rml::EventId::Dragstart, Rml::EventId::Drag, Rml::EventId::Dragend})
                m_Bar->AddEventListener(id, this);
            m_Document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        }
        // A bar hidden mid-drag (the fish got away) may never hear the button let go: the drag ends with it.
        if (!view) m_Dragging = false;
        bool moved = false;
        if (m_Dragged && !m_Dragging)
        {
            settings.fishBarX = static_cast<int>(std::lround(m_Dragged->x));
            settings.fishBarY = static_cast<int>(std::lround(m_Dragged->y));
            m_Dragged.reset();
            moved = true;
        }
        m_Bar->SetClass(kHiddenClass, !view);
        if (!view) return moved;
        const bool newRows = view->catches != m_Rows, newLine = view->line != m_Line;
        if (newRows)
        {
            m_Catches->SetInnerRML(CatchesRml(view->catches));
            m_Catches->SetClass(kHiddenClass, view->catches.empty());
            m_Rows = view->catches;
        }
        if (newLine)
        {
            m_Name->SetInnerRML(EscapedRml(view->line));
            m_Line = view->line;
        }
        const float width = static_cast<float>(settings.fishBarWidth);
        if (newRows || newLine || !m_Placed || m_Placed->width != width)
        {
            // The list wraps to the bar's width.
            m_Bar->SetProperty(Rml::PropertyId::Width, Rml::Property(width, Rml::Unit::PX));
            m_Document->UpdateDocument();
            // The line's own box is no wider than the bar, however long its text.
            m_TextWidth  = static_cast<float>(Rml::ElementUtilities::GetStringWidth(m_Name, m_Line));
            m_ListHeight = m_Rows.empty() ? 0.0f : m_Catches->GetBox().GetSize(Rml::BoxArea::Border).y;
        }
        const Rml::Vector2f screen(context->GetDimensions());
        const FishPlace asked = m_Dragging && m_Placed
                                    ? FishPlace{m_Placed->x, m_Placed->y}
                                    : FishBarAsked(settings.fishBarX, settings.fishBarY, settings.fishBarWidth,
                                          settings.fishBarHeight, screen.x, screen.y);
        const Placed placed{asked.x, asked.y, width, view->share,
            view->spent ? static_cast<float>(settings.fishSpentOpacity) / kPercentWhole : 1.0f, m_TextWidth, m_ListHeight, screen};
        if (placed != m_Placed) Place(placed);
        return moved;
    }

    FishPlace FishBar::Place(const Placed& placed)
    {
        m_Placed = placed;
        const float height     = static_cast<float>(m_Look.height);
        const float nameHeight = m_Line.empty() ? 0.0f : static_cast<float>(FishNameHeight(m_Look.textSize));
        // By the asked place: a list taller than half the screen moves the bar, and by the place it is moved to, the
        // bar could never be dragged past the middle.
        const bool right = InFarHalf(placed.x, placed.width, placed.screen.x), low = InFarHalf(placed.y, height, placed.screen.y);
        const float list = placed.listHeight > 0.0f ? kCatchesGap + placed.listHeight : 0.0f;
        const float over = std::max(0.0f, placed.textWidth + kBarBorder - placed.width);
        const float pad  = m_Back != nullptr ? kBackPad : 0.0f;
        const FishReach reach{(right ? over : 0.0f) + pad, nameHeight + (low ? list : 0.0f) + pad, (right ? 0.0f : over) + pad,
            (low || list <= 0.0f ? 0.0f : kBarBorder + list) + pad};
        const FishPlace at = FishBarPlace(FishPlace{placed.x, placed.y}, placed.width, height, reach, placed.screen.x, placed.screen.y);
        const auto set = [](Rml::Element* element, Rml::PropertyId id, float pixels) {
            element->SetProperty(id, Rml::Property(pixels, Rml::Unit::PX));
        };
        set(m_Bar, Rml::PropertyId::Left, at.x);
        set(m_Bar, Rml::PropertyId::Top, at.y);
        m_Bar->SetProperty(Rml::PropertyId::Opacity, Rml::Property(placed.opacity, Rml::Unit::NUMBER));
        m_Fill->SetProperty(Rml::PropertyId::Width, Rml::Property(placed.share * kPercentWhole, Rml::Unit::PERCENT));
        // What hangs off the bar is placed from inside its border.
        set(m_Name, Rml::PropertyId::Left, right ? placed.width - 2.0f * kBarBorder - placed.textWidth : 0.0f);
        set(m_Catches, Rml::PropertyId::Top, low ? -kBarBorder - nameHeight - list : height + kCatchesGap);
        if (m_Back != nullptr)
        {
            set(m_Back, Rml::PropertyId::Left, -kBarBorder - reach.left);
            set(m_Back, Rml::PropertyId::Top, -kBarBorder - reach.up);
            set(m_Back, Rml::PropertyId::Width, placed.width + reach.left + reach.right);
            set(m_Back, Rml::PropertyId::Height, height + reach.up + reach.down);
        }
        return at;
    }

    void FishBar::ProcessEvent(Rml::Event& event)
    {
        const Rml::Vector2f pointer{event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f)};
        switch (event.GetId())
        {
        case Rml::EventId::Dragstart:
            m_Grab     = pointer - m_Bar->GetAbsoluteOffset(Rml::BoxArea::Border);
            m_Dragging = true;
            break;
        case Rml::EventId::Drag:
        {
            if (!m_Placed) break;
            Placed placed = *m_Placed;
            placed.x      = std::round(pointer.x - m_Grab.x);
            placed.y      = std::round(pointer.y - m_Grab.y);
            m_Dragged     = Place(placed);
            break;
        }
        case Rml::EventId::Dragend: m_Dragging = false; break;
        default: break;
        }
    }

    void FishBar::Close()
    {
        if (m_Document == nullptr) return;
        for (const Rml::EventId id : {Rml::EventId::Dragstart, Rml::EventId::Drag, Rml::EventId::Dragend})
            m_Bar->RemoveEventListener(id, this);
        m_Document->Close();
        m_Document = nullptr;
        m_Bar = m_Fill = m_Name = m_Catches = m_Back = nullptr;
        m_Dragging = false;
        m_Dragged.reset();
        m_Placed.reset();
    }
}
