#include "bar_dps.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace headsup
{
    void DamageMeter::SetFighters(std::vector<Fighter> fighters, bool alliance)
    {
        m_Fighters = std::move(fighters);
        m_Alliance = alliance;
    }

    DpsGroup DamageMeter::Group() const
    {
        return m_Alliance ? DpsGroup::Alliance : m_Fighters.size() > 1 ? DpsGroup::Party : DpsGroup::Alone;
    }

    void DamageMeter::Add(double now, uint32_t actor, uint32_t damage)
    {
        if (damage == 0) return;
        const auto fighter = std::ranges::find_if(m_Fighters, [&](const Fighter& f) { return f.id == actor || f.pet == actor; });
        if (fighter == m_Fighters.end()) return;
        if (m_Fought && now - m_LastHit <= kFightIdleSeconds) m_Clock += now - m_LastHit;
        m_Fought  = true;
        m_LastHit = now;
        auto total = std::ranges::find(m_Totals, fighter->id, &Total::id);
        if (total == m_Totals.end()) total = m_Totals.insert(m_Totals.end(), Total{fighter->id, fighter->name});
        (fighter->id == actor ? total->own : total->pet) += damage;
    }

    void DamageMeter::Reset()
    {
        m_Totals.clear();
        m_Clock  = 0.0;
        m_Fought = false;
    }

    std::vector<DpsRow> DamageMeter::Rows(bool pets) const
    {
        const uint32_t you = m_Fighters.empty() ? 0 : m_Fighters.front().id;
        const double seconds = std::max(m_Clock, kMinDpsSeconds);
        std::vector<DpsRow> rows;
        double all = 0.0;
        for (const Total& t : m_Totals)
        {
            const double damage = t.own + (pets ? t.pet : 0.0);
            if (damage <= 0.0) continue;
            rows.push_back({t.name, damage, 0.0, damage / seconds, t.id == you});
            all += damage;
        }
        for (DpsRow& row : rows)
            row.share = row.damage / all;
        std::ranges::stable_sort(rows, std::ranges::greater{}, &DpsRow::damage);
        return rows;
    }

    namespace
    {
        std::string Figure(double value) { return Grouped(static_cast<uint64_t>(std::lround(value))); }
    }

    std::vector<PartContent> DpsParts(const std::vector<DpsRow>& rows, DpsGroup group, bool damage, WidgetContent& base)
    {
        double yours = 0.0, total = 0.0;
        for (const DpsRow& row : rows)
        {
            const double figure = damage ? row.damage : row.dps;
            if (row.you) yours = figure;
            total += figure;
        }
        base.figures  = true;
        base.hasPopup = !rows.empty();
        std::vector<Span> groupLine;
        if (group != DpsGroup::Alone)
            groupLine = ListOf(Text(group == DpsGroup::Alliance ? "Alliance " : "Party ", Tone::Dim), Text(Figure(total)));
        return {{WidgetPart::DpsYou, ListOf(Text(Figure(yours)), Text(damage ? " DMG" : " DPS", Tone::Dim))},
            {WidgetPart::DpsParty, std::move(groupLine)}};
    }

    PopupContent DpsPopup(const std::vector<DpsRow>& rows)
    {
        constexpr const char* kHeads[] = {"", "Damage", "Share", "DPS"};
        constexpr int kColumns         = static_cast<int>(std::size(kHeads));
        PopupContent popup;
        popup.title = ListOf(Text("DPS"));
        if (rows.empty()) return popup;
        PopupRow grid = Grid(kColumns, kColumns * (rows.size() + 1));
        grid.header   = true;
        const auto figure = [&](std::string text, Tone tone = Tone::Normal) {
            PopupCell cell = Cell(Text(std::move(text), tone));
            cell.align     = Align::Right;
            grid.cells.push_back(std::move(cell));
        };
        grid.cells.push_back(Cell(Text(kHeads[0], Tone::Dim)));
        for (int c = 1; c < kColumns; ++c)
            figure(kHeads[c], Tone::Dim);
        for (const DpsRow& row : rows)
        {
            grid.cells.push_back(Cell(Text(row.name)));
            figure(Figure(row.damage));
            figure(Figure(row.share * kPercent) + "%");
            figure(Figure(row.dps));
        }
        popup.sections = ListOf(Section(CardKind::DpsMembers, "", ListOf(std::move(grid))));
        return popup;
    }
}
