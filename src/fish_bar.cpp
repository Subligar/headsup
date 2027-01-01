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
        constexpr float kCatchesGap = 4.0f;          // pixels between the bar and the list under it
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
            css += std::string("#") + kFishNameId + "{position:absolute;left:0px;top:" + Px(-nameHeight - kBarBorder) +
                   ";white-space:pre;font-family:\"" + font + "\";font-size:" + Px(static_cast<float>(textSize)) +
                   ";line-height:" + Px(nameHeight) + ";color:" + RcssColor(p.text) + ";" + ShadowEffect(textSize) + "}";
            css += std::string("#") + kFishCatchesId + "{position:absolute;left:0px;width:100%;top:" +
                   Px(static_cast<float>(height) + kCatchesGap) + ";font-family:\"" + font + "\";font-size:" +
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

    FishPlace FishBarPlace(int x, int y, int width, int height, int nameHeight, float screenWidth, float screenHeight)
    {
        const float w = static_cast<float>(width), h = static_cast<float>(height), above = static_cast<float>(nameHeight);
        const float left = x == kFishBarUnplaced ? (screenWidth - w) / 2.0f : static_cast<float>(x);
        const float top  = y == kFishBarUnplaced ? std::round(screenHeight * kFishBarStartDown) : static_cast<float>(y);
        return FishPlace{std::clamp(left, 0.0f, std::max(0.0f, screenWidth - w)),
            std::clamp(top, above, std::max(above, screenHeight - h))};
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
        if (newRows || newLine)
        {
            m_Document->UpdateDocument();
            // The line's own box is no wider than the bar, however long its text.
            m_TextWidth  = static_cast<float>(Rml::ElementUtilities::GetStringWidth(m_Name, m_Line));
            m_ListHeight = m_Rows.empty() ? 0.0f : m_Catches->GetBox().GetSize(Rml::BoxArea::Border).y;
        }
        const Rml::Vector2i screen = context->GetDimensions();
        const FishPlace at = m_Dragging && m_Dragged
                                 ? *m_Dragged
                                 : FishBarPlace(settings.fishBarX, settings.fishBarY, settings.fishBarWidth,
                                       settings.fishBarHeight, FishNameHeight(settings.fishBarTextSize),
                                       static_cast<float>(screen.x), static_cast<float>(screen.y));
        const Placed placed{at.x, at.y, static_cast<float>(settings.fishBarWidth), view->share,
            view->spent ? static_cast<float>(settings.fishSpentOpacity) / kPercentWhole : 1.0f, m_TextWidth, m_ListHeight};
        if (placed == m_Placed) return moved;
        m_Placed = placed;
        m_Bar->SetProperty(Rml::PropertyId::Left, Rml::Property(placed.x, Rml::Unit::PX));
        m_Bar->SetProperty(Rml::PropertyId::Top, Rml::Property(placed.y, Rml::Unit::PX));
        m_Bar->SetProperty(Rml::PropertyId::Width, Rml::Property(placed.width, Rml::Unit::PX));
        m_Fill->SetProperty(Rml::PropertyId::Width, Rml::Property(placed.share * kPercentWhole, Rml::Unit::PERCENT));
        m_Bar->SetProperty(Rml::PropertyId::Opacity, Rml::Property(placed.opacity, Rml::Unit::NUMBER));
        if (m_Back != nullptr)
        {
            const float above = static_cast<float>(FishNameHeight(m_Look.textSize)) + kBarBorder;
            const float below = static_cast<float>(m_Look.height) +
                                (placed.listHeight > 0.0f ? kCatchesGap + placed.listHeight : 0.0f);
            const auto set = [&](Rml::PropertyId id, float pixels) { m_Back->SetProperty(id, Rml::Property(pixels, Rml::Unit::PX)); };
            set(Rml::PropertyId::Left, -kBarBorder - kBackPad);
            set(Rml::PropertyId::Top, -above - kBackPad);
            set(Rml::PropertyId::Width, std::max(placed.width, placed.textWidth + kBarBorder) + 2.0f * kBackPad);
            set(Rml::PropertyId::Height, above + below + 2.0f * kBackPad);
        }
        return moved;
    }

    void FishBar::ProcessEvent(Rml::Event& event)
    {
        const Rml::Vector2f pointer{event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f)};
        const Rml::Vector2i screen = m_Document->GetContext()->GetDimensions();
        const float width = m_Bar->GetBox().GetSize(Rml::BoxArea::Border).x;
        switch (event.GetId())
        {
        case Rml::EventId::Dragstart:
            m_Grab     = pointer - m_Bar->GetAbsoluteOffset(Rml::BoxArea::Border);
            m_Dragging = true;
            break;
        case Rml::EventId::Drag:
        {
            const Rml::Vector2f corner = pointer - m_Grab;
            const float height = m_Bar->GetBox().GetSize(Rml::BoxArea::Border).y;
            m_Dragged = FishBarPlace(static_cast<int>(std::lround(corner.x)), static_cast<int>(std::lround(corner.y)),
                static_cast<int>(std::lround(width)), static_cast<int>(std::lround(height)),
                FishNameHeight(m_Look.textSize), static_cast<float>(screen.x), static_cast<float>(screen.y));
            m_Bar->SetProperty(Rml::PropertyId::Left, Rml::Property(m_Dragged->x, Rml::Unit::PX));
            m_Bar->SetProperty(Rml::PropertyId::Top, Rml::Property(m_Dragged->y, Rml::Unit::PX));
            m_Placed.reset();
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
