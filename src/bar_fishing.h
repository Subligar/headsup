#pragma once

#include "bar_content.h"
#include "bar_design.h"
#include "fish_pool.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace headsup
{
    constexpr size_t kTopZones = 1;
    constexpr const char* kFishHereKey = "Fishing/Here", *kSkillUpsKey = "Fishing/SkillUps"; // what their scrolls are kept by
    constexpr const char* kFoundFishKey = "Fishing/Found/"; // before the search's text: what the found fish's scroll is kept by
    constexpr size_t kFishListLines = 8; // the rows each list shows, the rest scrolling
    constexpr const char* kFindFishKey = "Fishing/Find"; // what the search box's text is kept by
    // A column title's press: this, then the widget copy's slot, its FishCard and its FishColumn, a space apart.
    constexpr const char* kFishSortPress = "fishing sort ";
    // After a sorted column's title, its place in the sort, then which way its values run.
    constexpr const char* kSortedUp = "\u25B2", *kSortedDown = "\u25BC";

    // The fish icon while there is something to show, the best skill-up's picture, name and chance, whatever order the
    // list is in, and the count of the catches here.
    std::vector<PartContent> FishingParts(const std::vector<FishRow>& skillUps, const std::vector<FishRow>& here,
        const char* (*itemName)(uint16_t), WidgetContent& base);
    // Whether the item's name holds the text, whatever the case.
    // An item's name in the client, or "Item N" where it has none.
    std::string CatchName(const char* (*itemName)(uint16_t), uint16_t item);
    bool NameHolds(const char* (*itemName)(uint16_t), uint16_t item, std::string_view text);
    // A rod's name without "Rod" and the game's "Fishing", "Fish." or "F." before it, a "+1" after it kept: the
    // column's title says Rod.
    std::string ShortRod(std::string_view name);
    // What a search's found fish are scrolled by: its own text's, so a search not scrolled yet starts at the top.
    std::string FoundFishKey(const std::string& search);
    // The Find a Fish card with its search box and, once something is typed, what it found; the Fish in Current Zone
    // card where there is fishing; and the Best Skill-Ups card. Each sorted by its sort (SortFish, by FishCard), its
    // titles pressed for the copy in slot, its list showing kFishListLines rows. scrolled: the lines each card's list
    // is scrolled past, by FishCard. With ahPrice, each card has an AH column.
    PopupContent FishingPopup(std::vector<FishRow> here, std::vector<FishRow> skillUps, std::vector<FishRow> found,
        const std::string& search, FishBaits baits, const std::array<std::vector<FishSortKey>, kFishCardCount>& sorts,
        int slot, const char* (*itemName)(uint16_t), std::array<size_t, kFishCardCount> scrolled, PriceLookupFn ahPrice = nullptr);
}
