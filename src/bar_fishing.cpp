#include "bar_fishing.h"
#include "bar_look.h"

#include "function_ref.h"
#include "zones.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <span>
#include <string>

namespace headsup
{
    namespace
    {
        constexpr const char* kListGap = ", ";
        constexpr const char* kNone    = "-";
        constexpr double kPercent      = 100.0;
        constexpr std::string_view kMoreMark = " +", kRodWord = " Rod", kRodGrade = " +"; // "+1" after a rod's name
        constexpr std::string_view kFishingWords[] = {" Fishing", " Fish.", " F."}; // the client's forms of "Fishing" before "Rod"

        // A card's column: its title, the column a press on it sorts by, whether it and its cells are centered, and
        // what hovering the title says.
        struct FishHeading
        {
            const char* title;
            std::optional<FishColumn> sort = std::nullopt;
            bool centered   = false;
            const char* tip = nullptr;
        };
        constexpr FishHeading kName{"Name"}, kWhere{"Where"}, kRod{"Rod"}, kBait{"Bait"};
        constexpr FishHeading kLevel{"Level", FishColumn::Level, true,
            "The maximum level at which you will gain skill-up points from this fish."};
        constexpr FishHeading kSkillUp{"Skill-Up", FishColumn::Chance, true,
            "The percentage chance that you will get a skill-up from this fish at your current fishing level."};
        constexpr FishHeading kVendor{"Vendor", FishColumn::Sell, true, "How much gil the fish will sell for to a vendor."};
        constexpr FishHeading kOthers{"Others", FishColumn::Others, true};
        constexpr FishHeading kAh{"AH", FishColumn::Ah, true,
            "How much gil the fish might sell for at the auction house. Based on when you last viewed each fish on the auction house."};
        constexpr double kAhOftenPerDay = 4.0, kAhDailyPerDay = 1.0; // sales a day for gold, then blue; red under
        constexpr long kTenths          = 10;

        // The first most of names, then how many more there are.
        std::string More(size_t count)
        {
            return std::string(kMoreMark) + std::to_string(count);
        }

        std::string FirstOf(std::span<const std::string> names, size_t most)
        {
            std::string text;
            for (size_t i = 0; i < std::min(most, names.size()); ++i)
                text += (i == 0 ? "" : kListGap) + names[i];
            if (names.size() > most) text += More(names.size() - most);
            return text;
        }

        // The best bite in gold and how many more; its tip, every bait shown one a line, the baits in the theme's text
        // color, then the lures in its heading color, the best in gold.
        PopupCell BaitCell(std::span<const FishBait> baits, FishBaits shown, const char* (*itemName)(uint16_t))
        {
            if (baits.empty()) return Cell(Text("Any bait", Tone::Dim)); // an item bites whatever is on the line
            const uint16_t best = BestBite(baits);
            const std::vector<FishBait> kept = BaitsShown(baits, shown); // the baits, then the lures
            PopupCell cell    = Cell(Colored(CatchName(itemName, best), kStarColor));
            const size_t more = kept.size() - static_cast<size_t>(std::ranges::count(kept, best, &FishBait::item));
            if (more == 0) return cell;
            cell.text.push_back(Text(More(more), Tone::Dim));
            for (const FishBait& bait : kept)
                cell.tip.push_back(ListOf(bait.item == best ? Colored(CatchName(itemName, bait.item), kStarColor)
                                                           : Text(CatchName(itemName, bait.item), bait.lure ? Tone::Heading : Tone::Normal)));
            return cell;
        }

        PopupCell CatchCell(uint16_t item, const char* (*itemName)(uint16_t), Tone tone = Tone::Normal)
        {
            PopupCell cell = Cell(Text(CatchName(itemName, item), tone));
            cell.item      = item;
            return cell;
        }

        // The rows sorted by the card's sort under the headings, each row's cells as add makes them: a sorting
        // column's title pressed to sort by it, with its place and way while it does.
        PopupRow Headed(std::span<const FishHeading> headings, std::vector<FishRow>& rows, std::span<const FishSortKey> sort,
            const std::string& press, FunctionRef<void(PopupRow&, const FishRow&)> add)
        {
            SortFish(rows, sort);
            PopupRow grid = Grid(static_cast<int>(headings.size()), (rows.size() + 1) * headings.size());
            grid.header   = true;
            for (const FishHeading& heading : headings)
            {
                PopupCell title = Cell(Text(heading.title, Tone::Dim));
                if (heading.tip != nullptr) title.tip.push_back(ListOf(Text(heading.tip)));
                if (heading.sort)
                {
                    title.press = press + std::to_string(static_cast<int>(*heading.sort));
                    if (const auto key = std::ranges::find(sort, *heading.sort, &FishSortKey::column); key != sort.end())
                        title.text.push_back(Text(" " + std::to_string(key - sort.begin() + 1) + (Ascending(*key) ? kSortedUp : kSortedDown),
                            Tone::Heading));
                }
                grid.cells.push_back(std::move(title));
            }
            for (const FishRow& row : rows)
                add(grid, row);
            for (size_t i = 0; i < grid.cells.size(); ++i)
                if (headings[i % headings.size()].centered) grid.cells[i].align = Align::Center;
            return grid;
        }

        std::string SortPress(int slot, FishCard card)
        {
            return kFishSortPress + std::to_string(slot) + " " + std::to_string(static_cast<int>(card)) + " ";
        }

        // "~" and the median, in a color for how often it sells, or "?" while no sale is known. Its tip: the lowest and
        // highest sale, how often it sells and when it was checked, or that it never was.
        PopupCell AhCell(const std::optional<ItemPrice>& price)
        {
            if (!price)
            {
                PopupCell cell = Cell(Text("?", Tone::Dim));
                cell.tip.push_back(ListOf(Text("You haven't looked at it on the auction house yet.", Tone::Dim)));
                return cell;
            }
            if (price->sales == 0)
            {
                PopupCell cell = Cell(Text("?", Tone::Dim));
                cell.tip.push_back(ListOf(Text("No sales in its price history.")));
                cell.tip.push_back(ListOf(Text("Last checked: " + price->checked, Tone::Dim)));
                return cell;
            }
            const uint32_t color = price->perDay >= kAhOftenPerDay ? kStarColor : price->perDay >= kAhDailyPerDay ? kAhDailyColor : kAhRareColor;
            PopupCell cell     = Cell(Colored("~" + Grouped(price->median), color));
            const long tenths  = std::lround(price->perDay * kTenths);
            const std::string range = price->low == price->high ? Grouped(price->low) : Grouped(price->low) + " - " + Grouped(price->high);
            cell.tip.push_back(ListOf(Text(range + " gil" + (price->fromStacks ? " each, sold in stacks" : ""))));
            cell.tip.push_back(ListOf(Text("Sells " + std::to_string(tenths / kTenths) + "." + std::to_string(tenths % kTenths) + " times a day")));
            cell.tip.push_back(ListOf(Text("Last checked: " + price->checked, Tone::Dim)));
            return cell;
        }

        // The catch, its level, its skill-up chance, its price, its auction price with ah, and how many other fish its
        // bait hooks: a dash for what it has none of. An item has no baits, and its level is no fishing skill.
        void AddFacts(PopupRow& grid, const FishRow& row, const char* (*itemName)(uint16_t), bool ah)
        {
            grid.cells.push_back(CatchCell(row.item, itemName, row.reach ? Tone::Normal : Tone::Dim));
            grid.cells.push_back(Cell(Text(row.baits.empty() ? kNone : std::to_string(row.level), Tone::Dim)));
            grid.cells.push_back(Cell(Text(row.chance == 0 ? kNone : std::to_string(row.chance) + "%")));
            grid.cells.push_back(Cell(Text(row.sell == 0 ? kNone : Grouped(row.sell) + " gil", Tone::Dim)));
            if (ah) grid.cells.push_back(AhCell(row.ah));
            grid.cells.push_back(Cell(Text(row.baits.empty() ? kNone : std::to_string(row.others), Tone::Dim)));
        }

        // The best rod and how many more; its tip, every best rod in gold, then the others that never snap or break on
        // it. An item, any rod, has none.
        PopupCell RodCell(const FishRow& row, const char* (*itemName)(uint16_t))
        {
            if (row.rods.empty()) return Cell(Text("Any", Tone::Dim));
            const auto name = [&](uint16_t rod) { return ShortRod(CatchName(itemName, rod)); };
            PopupCell cell  = Cell(Text(name(row.rods.front()), Tone::Dim));
            if (row.rods.size() > 1) cell.text.push_back(Text(More(row.rods.size() - 1), Tone::Dim));
            for (const uint16_t rod : row.rods)
                cell.tip.push_back(ListOf(Colored(name(rod), kStarColor)));
            for (const uint16_t rod : row.safeRods)
                if (std::ranges::find(row.rods, rod) == row.rods.end()) cell.tip.push_back(ListOf(Text(name(rod), Tone::Dim)));
            if (row.safeRods.empty()) cell.tip.push_back(ListOf(Text("Every rod can snap or break on it", Tone::Dim)));
            return cell;
        }

        // "12%"; a share that rounds to none, "<1%".
        std::string HookText(double share)
        {
            const long percent = std::lround(share * kPercent);
            return share > 0.0 && percent == 0 ? "<1%" : std::to_string(percent) + "%";
        }

        // The zone with its hook chance: in gold when tied for the best.
        Span ZoneSpan(const FishRow& row, size_t i)
        {
            const std::string text = ZoneTitle(row.zones[i]) + " (" + HookText(row.hooks.at(i)) + ")";
            return row.hooks.at(i) == row.hooks.front() ? Colored(text, kStarColor) : Text(text, Tone::Dim);
        }

        // The most shown, those tied for the best in gold, the rest counted; its tip, every zone when it cut some.
        PopupCell ZonesCell(const FishRow& row, size_t most)
        {
            const size_t gold = std::min(most, static_cast<size_t>(std::ranges::find_if(row.hooks, [&](double hook) {
                return hook != row.hooks.front();
            }) - row.hooks.begin()));
            std::vector<Span> spans;
            for (size_t i = 0; i < gold; ++i)
            {
                if (i > 0) spans.push_back(Text(kListGap, Tone::Dim));
                spans.push_back(ZoneSpan(row, i));
            }
            std::vector<std::string> rest;
            for (size_t i = gold; i < row.zones.size(); ++i)
                rest.push_back(ZoneSpan(row, i).text);
            const size_t shown = most - gold;
            if (!rest.empty()) spans.push_back(Text((shown > 0 ? kListGap : "") + FirstOf(rest, shown), Tone::Dim));
            PopupCell cell = Cell(std::move(spans));
            if (rest.size() > shown)
                for (size_t i = 0; i < row.zones.size(); ++i)
                    cell.tip.push_back(ListOf(ZoneSpan(row, i)));
            return cell;
        }
    }

    std::vector<PartContent> FishingParts(const std::vector<FishRow>& skillUps, const std::vector<FishRow>& here,
        const char* (*itemName)(uint16_t), WidgetContent& base)
    {
        base.hasPopup = true;
        std::vector<PartContent> parts{{WidgetPart::FishingIcon, {}}, {WidgetPart::FishingBest, {}}, {WidgetPart::FishingHere, {}}};
        if (!skillUps.empty() || !here.empty())
        {
            Span fish = Text("");
            fish.icon = Icon::Fish;
            parts[0].spans = ListOf(std::move(fish));
        }
        if (!skillUps.empty())
        {
            const FishRow& best = *std::ranges::max_element(skillUps, {}, &FishRow::score);
            Span name = Text(CatchName(itemName, best.item) + " " + std::to_string(best.chance) + "%");
            name.item = best.item;
            parts[1].spans = ListOf(std::move(name));
        }
        if (!here.empty()) parts[2].spans = ListOf(Text(std::to_string(here.size())), Text(" here", Tone::Dim));
        return parts;
    }

    std::string CatchName(const char* (*itemName)(uint16_t), uint16_t item)
    {
        const char* name = itemName != nullptr ? itemName(item) : nullptr;
        return name != nullptr && *name != '\0' ? name : "Item " + std::to_string(item);
    }

    bool NameHolds(const char* (*itemName)(uint16_t), uint16_t item, std::string_view text)
    {
        const std::string name = CatchName(itemName, item);
        const auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
        return !std::ranges::search(name, text, {}, lower, lower).empty();
    }

    std::string ShortRod(std::string_view name)
    {
        const size_t grade          = name.rfind(kRodGrade);
        const std::string_view kept = grade == std::string_view::npos ? std::string_view{} : name.substr(grade);
        std::string_view rod        = name.substr(0, name.size() - kept.size());
        if (!rod.ends_with(kRodWord)) return std::string(name);
        rod.remove_suffix(kRodWord.size());
        for (const std::string_view word : kFishingWords)
            if (rod.ends_with(word))
            {
                rod.remove_suffix(word.size());
                break;
            }
        return std::string(rod) + std::string(kept);
    }

    std::string FoundFishKey(const std::string& search)
    {
        return kFoundFishKey + search;
    }

    PopupContent FishingPopup(std::vector<FishRow> here, std::vector<FishRow> skillUps, std::vector<FishRow> found,
        const std::string& search, FishBaits baits, const std::array<std::vector<FishSortKey>, kFishCardCount>& sorts,
        int slot, const char* (*itemName)(uint16_t), std::array<size_t, kFishCardCount> scrolled, PriceLookupFn ahPrice)
    {
        std::vector<FishHeading> facts{kName, kLevel, kSkillUp, kVendor};
        if (ahPrice != nullptr)
        {
            facts.push_back(kAh);
            for (std::vector<FishRow>* rows : {&here, &skillUps, &found})
                for (FishRow& row : *rows)
                    row.ah = ahPrice(row.item);
        }
        facts.push_back(kOthers);
        const auto headings = [&](std::initializer_list<FishHeading> after) {
            std::vector<FishHeading> all = facts;
            all.insert(all.end(), after);
            return all;
        };
        const auto scrolls = [&](PopupRow& list, FishCard card, std::string key) {
            list.nested   = true;
            list.most     = kFishListLines;
            list.scrolled = scrolled[static_cast<size_t>(card)];
            list.scroll   = std::move(key);
        };
        PopupContent popup;
        popup.title = ListOf(Text("Fishing"));
        PopupRow box{RowKind::Input, 0, ListOf(Cell(Text("Search fish", Tone::Dim)))};
        box.input         = kFindFishKey;
        PopupSection find = Section(CardKind::FishingFind, "Find a Fish", ListOf(std::move(box)));
        if (!search.empty() && found.empty()) find.rows.push_back(LineOf("No fish by that name.", Tone::Dim));
        else if (!search.empty())
        {
            PopupRow list = Headed(headings({kWhere, kRod, kBait}), found, sorts[static_cast<size_t>(FishCard::Find)],
                SortPress(slot, FishCard::Find), [&](PopupRow& grid, const FishRow& row) {
                    AddFacts(grid, row, itemName, ahPrice != nullptr);
                    grid.cells.push_back(ZonesCell(row, kTopZones));
                    grid.cells.push_back(RodCell(row, itemName));
                    grid.cells.push_back(BaitCell(row.baits, baits, itemName));
                });
            scrolls(list, FishCard::Find, FoundFishKey(search));
            find.rows.push_back(std::move(list));
        }
        popup.sections.push_back(std::move(find));
        if (!here.empty())
        {
            PopupRow list = Headed(headings({kRod, kBait}), here, sorts[static_cast<size_t>(FishCard::Here)], SortPress(slot, FishCard::Here),
                [&](PopupRow& grid, const FishRow& row) {
                    AddFacts(grid, row, itemName, ahPrice != nullptr);
                    grid.cells.push_back(RodCell(row, itemName));
                    grid.cells.push_back(BaitCell(row.baits, baits, itemName));
                });
            scrolls(list, FishCard::Here, kFishHereKey);
            popup.sections.push_back(Section(CardKind::FishingHere, "Fish in Current Zone", ListOf(std::move(list))));
        }
        PopupSection best = Section(CardKind::FishingSkillUp, "Best Skill-Ups");
        if (skillUps.empty())
            best.rows.push_back(LineOf("No fish can raise your skill right now.", Tone::Dim));
        else
        {
            PopupRow list = Headed(headings({kWhere, kRod, kBait}), skillUps, sorts[static_cast<size_t>(FishCard::SkillUps)],
                SortPress(slot, FishCard::SkillUps), [&](PopupRow& grid, const FishRow& row) {
                    AddFacts(grid, row, itemName, ahPrice != nullptr);
                    grid.cells.push_back(ZonesCell(row, kTopZones));
                    grid.cells.push_back(RodCell(row, itemName));
                    grid.cells.push_back(BaitCell(row.baits, baits, itemName));
                });
            scrolls(list, FishCard::SkillUps, kSkillUpsKey);
            best.rows.push_back(std::move(list));
        }
        popup.sections.push_back(std::move(best));
        return popup;
    }
}
