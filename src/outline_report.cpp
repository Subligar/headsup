#include "outline_report.h"

#include "entity_state.h"
#include "markup.h"

namespace headsup
{
    namespace
    {
        constexpr std::u16string_view kProductNameKey = u"ProductName";
        constexpr size_t kValueLengthBack             = 2;    // a String's wValueLength, in words before its key
        constexpr char16_t kAsciiEnd                  = 0x80; // past it a character is written as '?'

        const char* YesNo(bool yes) { return yes ? "yes" : "no"; }
        const char* OnOff(bool on) { return on ? "on" : "off"; }
    }

    std::string OutlineReport(const OutlineFacts& f, const Settings& s)
    {
        const char* stencil = !f.stencilTried ? "not tried" : f.stencil ? "present" : "missing";
        std::string out = std::string("outlines: HeadsUp ") + OnOff(s.enabled) + ", outlines " + OnOff(s.outlines) +
                          ", hidden in an event " + YesNo(f.hiddenInEvent) + ", " + std::to_string(f.toOutline) +
                          " to outline, " + std::to_string(f.meshes) + " meshes outlined and " + std::to_string(f.bodyDraws) +
                          " character draws last frame\n";
        out += std::string("outlines: stencil ") + stencil + ", model hook " + (f.modelHook ? "running" : "not running") +
               ", d3d8.dll '" + f.direct3d + "'" + (f.proxy ? " (atom0s's Direct3D 9 proxy)" : "") + ", XIris's export " +
               YesNo(f.xiris) + ", Max Distance " + Decimal(s.maxDistance, 1) + ", opacity " +
               std::to_string(s.outlineOpacity) + "%, fade in " + OnOff(s.outlineFadeIn) + "\n";
        out += "outline rows:";
        for (int k = 0; k < kPlateKindCount; ++k)
        {
            const auto kind = static_cast<PlateKind>(k);
            out += std::string(" ") + KindKey(kind) + ":";
            for (int r = 0; r < RowCountOf(kind); ++r)
                out += std::string(" ") + RowKey(kind, r) + " " + OutlineModeKey(s.Kind(kind).rows[r].outline);
        }
        return out + "\n";
    }

    std::string NoOutlineText(const ActorInfo& info)
    {
        const char* row = RowKey(PlateKindOf(info.state), info.outlineRow);
        switch (info.noOutline)
        {
        case NoOutline::None: return {};
        case NoOutline::OutlinesOff: return "outlines off";
        case NoOutline::HiddenInEvent: return "hidden in an event";
        case NoOutline::Dead: return "dead";
        case NoOutline::Untargetable: return "untargetable";
        case NoOutline::TooFar: return "too far";
        case NoOutline::RowOff: return std::string("row off: ") + row;
        case NoOutline::NotTargeted: return std::string("row only when targeted: ") + row;
        }
        return {};
    }

    std::string ProductNameIn(std::u16string_view block)
    {
        const size_t key = block.find(kProductNameKey);
        // Without a value length there may be no value at all, and the next String's header in its place.
        if (key == std::u16string_view::npos || key < kValueLengthBack || block[key - kValueLengthBack] == 0) return {};
        size_t value = key + kProductNameKey.size() + 1;
        value += value % 2; // a value starts on 32 bits, as the block does
        std::string name;
        for (; value < block.size() && block[value] != u'\0'; ++value)
            name += block[value] < kAsciiEnd ? static_cast<char>(block[value]) : '?';
        return name;
    }

    bool NoOutlineWatch::Seen(double now, bool wanted, uint32_t meshes)
    {
        if (m_Spoken) return false;
        if (!wanted || meshes > 0)
        {
            m_Since.reset();
            return false;
        }
        if (!m_Since) m_Since = now;
        if (now - *m_Since < kNoOutlineSeconds) return false;
        m_Spoken = true;
        return true;
    }
}
