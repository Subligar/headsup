#pragma once

#include "argb.h"
#include "bar_content.h"
#include "bar_design.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace headsup
{
    constexpr int kPartySize          = 6;    // you and five others; the alliance's other parties are not counted
    constexpr uint32_t kWeaponSkillTp = 1000; // TP a weapon skill needs
    constexpr uint32_t kReadyColor    = kBarGreen;
    // The pop-out's party controls, each a press of its own.
    constexpr const char* kPartyInvitePress = "party invite", *kPartyLeavePress = "party leave",
                          *kPartyLeaderPress = "party leader", *kPartyDisbandPress = "party disband";
    constexpr double kPartyConfirmSeconds = 5.0; // for the second press of a control that asks first

    struct PartyMember
    {
        std::string name;
        uint8_t mainJob = 0, mainLevel = 0, subJob = 0, subLevel = 0;
        uint32_t hp = 0, mp = 0, tp = 0;
        uint8_t hpPercent = 0, mpPercent = 0;
        uint16_t zone = 0;
        bool here     = true; // in your zone; the game's figures for a member elsewhere are stale
        uint32_t hpMax = 0, mpMax = 0; // 0 when not known
        bool operator==(const PartyMember&) const = default;
    };
    using Party = std::array<std::optional<PartyMember>, kPartySize>; // by party slot, you first

    // Whether the job has MP of its own, as Phoenix's grades.yaml gives it.
    bool JobHasMp(uint8_t job);
    // From the main job, or a subjob with levels.
    bool UsesMp(uint8_t mainJob, uint8_t subJob, uint8_t subLevel);
    bool UsesMp(const PartyMember& member);

    // The game sends another member's HP and MP with their percent, never their max: the figure at full, else known while
    // it still reads as percent, else the largest max the percent allows; 0 when that is no clue either.
    uint32_t PoolMax(uint32_t now, uint8_t percent, uint32_t known);
    // "Party 3" or "Solo", and the lowest HP and MP of the members here; base takes its popup.
    std::vector<PartContent> PartyParts(const Party& party, WidgetContent& base);
    // The members, then a card of the controls you may use, if any: Invite Target solo, Leave Party in a party, and
    // as its leader also Set Target as Leader and Disband Party. Those for your target show only with one (targeted).
    // The control pressed once of those that ask (armed) reads "Click to Confirm".
    PopupContent PartyPopup(const Party& party, bool leads, bool targeted, std::string_view armed);

    // A control that asks first, pressed once, and when.
    struct PartyArm
    {
        std::string press;
        double at = 0.0;
    };
    // The game's command for a control's press; nullptr for any other press.
    const char* PartyCommand(std::string_view press);
    // The control waiting for its second press; empty for none.
    std::string_view Armed(const PartyArm& arm, double now);
    // The command to run for a control's press: Invite's at once, another's on its second press in time.
    const char* TakePartyPress(PartyArm& arm, std::string_view press, double now);
    // The control waiting is forgotten once no pop-out shows the controls.
    void KeepArm(PartyArm& arm, bool shown);
}
