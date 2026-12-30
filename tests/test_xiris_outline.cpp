#include "test.h"
#include "xiris_outline.h"

using namespace headsup;

TEST(xiris_is_sent_each_outlined_actor_in_the_style_the_settings_give)
{
    Settings s;
    s.outlineThickness = 200; // of 4 px
    s.outlineOpacity   = 60;
    s.outlineFadeIn    = false;
    s.smoothness       = 12;
    for (RowSettings& row : s.Kind(PlateKind::Mobs).rows)
        row.outline = OutlineMode::Shown;
    const ActorInput player{.actor = 0x1000, .index = 1052, .serverId = 0x00012345, .kind = EntityKind::Player, .alive = true,
        .distance = 0.0f, .name = "Zinnia"};
    // Goblin Bounty Hunter, called for help, which the claim row draws in orange.
    const ActorInput mob{.actor = 0x2000, .index = 0x1A0, .serverId = 17199648, .kind = EntityKind::Mob, .alive = true,
        .distance = 10.0f, .name = "Goblin Bounty Hunter", .calledForHelp = true};
    Tracker t;
    t.Update({player, mob}, PlayerState{20, false}, s, CursorTargets{});

    const std::vector<XIrisActorOutline> list = XIrisOutlines(t, s);
    CHECK_EQ(list.size(), size_t{1});
    CHECK_EQ(list[0].actor, 0x2000u);
    CHECK_EQ(list[0].serverId, 17199648u);
    CHECK_EQ(list[0].argb, 0x99FF9900u);
    CHECK_EQ(list[0].pixels, 8.0f);
    CHECK_EQ(list[0].samples, 12u);

    s.outlines = false;
    t.Update({player, mob}, PlayerState{20, false}, s, CursorTargets{});
    CHECK(XIrisOutlines(t, s).empty());
}
