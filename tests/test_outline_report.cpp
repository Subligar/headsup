#include "test.h"
#include "outline_report.h"

#include <string>

using namespace headsup;

namespace
{
    bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

    // One String of a version resource: its three header words, its key and value each with a terminator, and the
    // key padded to 32 bits, counted from the block's start.
    void AddString(std::u16string& block, std::u16string_view key, std::u16string_view value)
    {
        block += {static_cast<char16_t>(0), static_cast<char16_t>(value.size() + 1), u'\1'};
        block += key;
        block += u'\0';
        if (block.size() % 2 != 0) block += u'\0';
        block += value;
        block += u'\0';
        if (block.size() % 2 != 0) block += u'\0';
    }
}

TEST(the_outline_block_reports_the_mobs_meshes_and_body_draws_it_is_given)
{
    OutlineFacts facts;
    facts.toOutline = 3;
    const Settings s;
    const std::string none = OutlineReport(facts, s);
    CHECK(Has(none, "3 to outline"));
    CHECK(Has(none, "0 meshes outlined"));
    CHECK(Has(none, "0 character draws"));
    facts.meshes    = 2;
    facts.bodyDraws = 40;
    const std::string some = OutlineReport(facts, s);
    CHECK(Has(some, "2 meshes outlined"));
    CHECK(Has(some, "40 character draws"));
}

TEST(the_stencil_reads_not_tried_until_a_mesh_is_outlined_then_present_or_missing)
{
    const Settings s;
    OutlineFacts facts;
    const std::string notTried = OutlineReport(facts, s);
    facts.stencilTried = true;
    const std::string missing = OutlineReport(facts, s);
    facts.stencil = true;
    const std::string present = OutlineReport(facts, s);
    CHECK(Has(notTried, "stencil not tried"));
    CHECK(Has(missing, "stencil missing"));
    CHECK(Has(present, "stencil present"));
    // An untried stencil says nothing of what it holds.
    facts.stencilTried = false;
    CHECK_EQ(OutlineReport(facts, s), notTried);
}

TEST(the_outline_block_names_the_d3d8_dll_its_proxy_xiris_and_the_settings)
{
    Settings s;
    OutlineFacts facts;
    facts.direct3d = "Direct3D8 to Direct3D9 Proxy";
    const std::string plain = OutlineReport(facts, s);
    CHECK(Has(plain, "'Direct3D8 to Direct3D9 Proxy'"));
    facts.proxy = true;
    facts.xiris = true;
    const std::string marked = OutlineReport(facts, s);
    CHECK(marked != plain);
    CHECK(Has(plain, "XIris's export no") && Has(marked, "XIris's export yes"));
    s.maxDistance    = 30.0f;
    s.outlineOpacity = 45;
    CHECK(Has(OutlineReport(facts, s), "Max Distance 30.0"));
    CHECK(Has(OutlineReport(facts, s), "opacity 45%"));
    // Each row's mode, by its settings key and value.
    CHECK(Has(OutlineReport(facts, s), "aggressive shown"));
    CHECK(Has(OutlineReport(facts, s), "passive disabled"));
    s.Kind(PlateKind::Mobs).rows[CategoryIndex(Category::WontAttack)].outline = OutlineMode::Shown;
    CHECK(Has(OutlineReport(facts, s), "passive shown"));
}

TEST(a_row_off_reason_names_the_row_that_decided)
{
    Settings s;
    Tracker t;
    t.Update({ActorInput{.actor = 0x2000, .index = 1, .serverId = 1, .kind = EntityKind::Mob, .alive = false,
                 .distance = 5.0f, .name = "Mob"}},
        PlayerState{20}, s, CursorTargets{});
    const ActorInfo* dead = t.Find(0x2000);
    CHECK_EQ(NoOutlineText(*dead), std::string("row off: ") + RowKey(PlateKind::Mobs, CategoryIndex(Category::Dead)));
    s.Kind(PlateKind::Mobs).rows[CategoryIndex(Category::Dead)].outline = OutlineMode::Shown;
    t.Update({ActorInput{.actor = 0x2000, .index = 1, .serverId = 1, .kind = EntityKind::Mob, .alive = false,
                 .distance = 5.0f, .name = "Mob"}},
        PlayerState{20}, s, CursorTargets{});
    CHECK_EQ(NoOutlineText(*t.Find(0x2000)), std::string());
}

TEST(the_product_name_is_read_from_its_string_past_the_others)
{
    std::u16string block;
    AddString(block, u"CompanyName", u"atom0s");
    AddString(block, u"ProductName", u"Direct3D8 to Direct3D9 Proxy");
    AddString(block, u"ProductVersion", u"1.0");
    CHECK_EQ(ProductNameIn(block), std::string("Direct3D8 to Direct3D9 Proxy"));
    std::u16string odd;
    AddString(odd, u"Comments", u"x"); // leaves the key on an odd word, so its value starts after a pad
    AddString(odd, u"ProductName", u"Microsoft Windows Operating System");
    CHECK_EQ(ProductNameIn(odd), std::string("Microsoft Windows Operating System"));
    std::u16string without;
    AddString(without, u"CompanyName", u"Microsoft Corporation");
    CHECK_EQ(ProductNameIn(without), std::string());
    std::u16string empty;
    AddString(empty, u"ProductName", u"");
    AddString(empty, u"ProductVersion", u"1.0");
    CHECK_EQ(ProductNameIn(empty), std::string());
}

TEST(the_watch_speaks_once_after_ten_seconds_of_wanted_outlines_with_no_mesh)
{
    NoOutlineWatch watch;
    CHECK(!watch.Seen(100.0, true, 0));
    CHECK(!watch.Seen(109.9, true, 0));
    CHECK(watch.Seen(110.0, true, 0));
    CHECK(!watch.Seen(110.1, true, 0));
    CHECK(!watch.Seen(200.0, true, 0)); // never twice in a session
}

TEST(a_mesh_or_a_frame_with_nothing_wanted_starts_the_count_again)
{
    NoOutlineWatch meshed;
    CHECK(!meshed.Seen(0.0, true, 0));
    CHECK(!meshed.Seen(5.0, true, 1));
    CHECK(!meshed.Seen(6.0, true, 0));
    CHECK(!meshed.Seen(15.9, true, 0));
    CHECK(meshed.Seen(16.0, true, 0));
    NoOutlineWatch unwanted;
    CHECK(!unwanted.Seen(0.0, true, 0));
    CHECK(!unwanted.Seen(5.0, false, 0));
    CHECK(!unwanted.Seen(6.0, true, 0));
    CHECK(!unwanted.Seen(15.9, true, 0));
    CHECK(unwanted.Seen(16.0, true, 0));
}

TEST(under_the_proxy_no_mesh_is_ever_outlined_and_the_watch_speaks)
{
    // The proxy's handles make every body draw look like something else: mobs are wanted on every frame and nothing
    // is outlined, one frame in sixty a second.
    NoOutlineWatch watch;
    constexpr double kFrame = 1.0 / 60.0;
    int spoken              = 0;
    for (int frame = 0; frame <= kNoOutlineSeconds * 60 + 1; ++frame)
        spoken += watch.Seen(frame * kFrame, true, 0) ? 1 : 0;
    CHECK_EQ(spoken, 1);
}
