#include "currency_events.h"
#include "test.h"

#include "currencies.h"
#include "game_state.h"
#include "outposts.h"

#include <cstring>
#include <string>
#include <vector>

using namespace headsup;

namespace
{
    std::vector<uint8_t> Hex(const std::string& hex)
    {
        std::vector<uint8_t> bytes;
        for (size_t i = 0; i + 1 < hex.size(); i += 2)
            bytes.push_back(static_cast<uint8_t>(std::stoi(hex.substr(i, 2), nullptr, 16)));
        return bytes;
    }

    // Captured on the test server with Linkpearl's packets, Ashita's 4-byte header first; each comment is what the game
    // showed then. The character, 0xFDE9, had stored 11 Beastmen's Seals, 22 Kindred's Seals, 33 Kindred's Crests, 44
    // High Kindred's Crests and 55 Sacred Kindred's Crests, 17 Ancient Beastcoins and 1,234 Goldsmithing guild points.
    constexpr uint32_t kYou = 0xFDE9;
    const char* const kShamiTalk = "341a7800e9fd00000b00160021002c003700000000000000010000000000000000000000000000000004f60042010800f6000000";
    const char* const kShemoTalk = "341a8800e9fd00000b00160021002c003700000000000000000000000000000000000000000000000004f60060010800f6000000";
    const char* const kSagheeraTalk = "341ad600e9fd00000f0c000000000000000000006a740000010000800100000000000000110000000004f60036010800f6000000";
    // At Ellard with no guild contract: the second number is -1.
    const char* const kEllardTalk = "341a5300e9fd0000d2040000ffffffff41400000c00800000a0000000000000000000000000000000004eb0054010800eb000000";
    const char* const kUnityAtLogin = "100b090000000000000000000300ffffffffffff";            // Sparks 0, Deeds 0
    const char* const kUnityTenSparks = "100b3b000a000000000000000300ffffffffffff";          // Sparks 10
    const char* const kUnitySparksAndDeeds = "100b670036010000070000000300ffffffffffff";     // Sparks 310, Deeds 7
    // In Ilrusi Atoll (zone 55): "You gain 250 Assault points!", "You gain 60 Assault points!" and "You have 30 minutes".
    const char* const kAssault250 = "2a201f00e9fd0000fa00000000000000000000000000000000046c9d000000000000000000000000000000000000000000000000000000000000000000000000";
    const char* const kAssault60 = "2a202a00e9fd00003c00000000000000000000000000000000046c9d000000000000000000000000000000000000000000000000000000000000000000000000";
    const char* const kThirtyMinutes = "2a200300e9fd00001e0000000000000000000000000000000004689d000000000000000000000000000000000000000000000000000000000000000000000000";

    constexpr uint16_t kPortJeuno = 246, kBastokMarkets = 235, kBastokMines = 234, kWindurstWaters = 238,
                       kWindurstWoods = 241, kIlrusiAtoll = 55, kLebrosCavern = 63, kPeriqia = 56;

    // A 0x034 in the captured shape for an event that could not be staged (a trade through the game's window): made
    // from Phoenix's scripts, not captured.
    std::vector<uint8_t> MadeEvent(uint16_t zone, uint16_t event, std::array<int32_t, 8> numbers)
    {
        std::vector<uint8_t> packet = Hex(kShamiTalk);
        std::memcpy(packet.data() + 0x08, numbers.data(), sizeof(numbers));
        std::memcpy(packet.data() + 0x2A, &zone, sizeof(zone));
        std::memcpy(packet.data() + 0x2C, &event, sizeof(event));
        return packet;
    }

    std::vector<CurrencyNews> NewsOf(const std::vector<uint8_t>& packet)
    {
        const std::optional<EventNumbers> e = ParseEventNumbers(packet.data(), static_cast<uint32_t>(packet.size()));
        return e ? CurrencyNewsOf(e->zone, e->event, e->numbers) : std::vector<CurrencyNews>{};
    }

    int C(const char* key) { return *CurrencyOfKey(key); }

    std::vector<CurrencyNews> Totals(const std::vector<std::pair<const char*, uint32_t>>& totals)
    {
        std::vector<CurrencyNews> news;
        for (const auto& [key, amount] : totals)
            news.push_back({C(key), amount, false});
        return news;
    }

    void Feed(GameState& game, uint16_t id, const std::vector<uint8_t>& packet)
    {
        game.Received(id, packet.data(), static_cast<uint32_t>(packet.size()));
    }

    // Phoenix's s2c 0x00A: you at 0x04, the zone at 0x30.
    void ZoneIn(GameState& game, uint16_t zone)
    {
        std::vector<uint8_t> packet(0x100, 0);
        std::memcpy(packet.data() + 0x04, &kYou, sizeof(kYou));
        std::memcpy(packet.data() + 0x30, &zone, sizeof(zone));
        Feed(game, kZoneInPacket, packet);
    }

    const std::vector<std::pair<const char*, uint32_t>> kStoredSeals{{"beastmen_seals", 11}, {"kindred_seals", 22},
        {"kindred_crests", 33}, {"high_kindred_crests", 44}, {"sacred_kindred_crests", 55}};
}

TEST(an_events_zone_event_and_numbers_are_read_from_any_event)
{
    const std::vector<uint8_t> shami = Hex(kShamiTalk);
    const std::optional<EventNumbers> e = ParseEventNumbers(shami.data(), static_cast<uint32_t>(shami.size()));
    CHECK(e && e->zone == kPortJeuno && e->event == 322 && e->numbers[2] == 55);
    CHECK(!ParseEventNumbers(shami.data(), 0x2D).has_value()); // short of the event
    CHECK(!ParseGuardEvent(shami.data(), static_cast<uint32_t>(shami.size())).has_value()); // no overseer's
}

TEST(shami_and_shemo_tell_your_five_stored_seals_when_you_talk_to_them)
{
    const std::vector<CurrencyNews> seals = Totals(kStoredSeals);
    CHECK(NewsOf(Hex(kShamiTalk)) == seals);
    CHECK(NewsOf(Hex(kShemoTalk)) == seals);
}

TEST(a_seal_trade_at_shami_or_shemo_tells_the_new_total_of_each_kind_traded)
{
    // seals.lua: the traded kind's number holds stored plus traded in its high 16 bits, the others 0.
    CHECK(NewsOf(MadeEvent(kPortJeuno, 321, {0, 23 << 16, 0, 0, 0, 0, 0, 0})) == Totals({{"kindred_seals", 23}}));
    CHECK(NewsOf(MadeEvent(kPortJeuno, 353, {12 << 16, 0, 0, 0, 60 << 16, 0, 0, 0})) ==
          Totals({{"beastmen_seals", 12}, {"sacred_kindred_crests", 60}}));
}

TEST(sagheera_tells_your_stored_beastcoins_when_you_talk_to_her_or_store_more)
{
    CHECK(NewsOf(Hex(kSagheeraTalk)) == Totals({{"ancient_beastcoins", 17}}));
    // Sagheera.lua: 311's first number is how many you stored, its eighth the new total.
    CHECK(NewsOf(MadeEvent(kPortJeuno, 311, {5, 0, 0, 0, 0, 0, 0, 22})) == Totals({{"ancient_beastcoins", 22}}));
}

TEST(a_guild_npc_tells_its_own_guilds_points_whatever_guild_you_are_contracted_to)
{
    CHECK(NewsOf(Hex(kEllardTalk)) == Totals({{"guild_goldsmithing", 1234}}));
    // Contracted to Smithing (2, the second number), Ellard still tells Goldsmithing's.
    CHECK(NewsOf(MadeEvent(kBastokMarkets, 340, {900, 2, 0, 0, 0, 0, 0, 0})) == Totals({{"guild_goldsmithing", 900}}));
    // Qhum Knaidjn and Hauh Colphioh share their events: only the zone tells Cooking from Clothcraft.
    CHECK(NewsOf(MadeEvent(kWindurstWaters, 10024, {70, 0, 0, 0, 0, 0, 0, 0})) == Totals({{"guild_cooking", 70}}));
    CHECK(NewsOf(MadeEvent(kWindurstWoods, 10024, {70, 0, 0, 0, 0, 0, 0, 0})) == Totals({{"guild_clothcraft", 70}}));
    // guild_points.lua: a turn-in's first number is the points it earned.
    CHECK((NewsOf(MadeEvent(kBastokMarkets, 341, {50, 0, 0, 0, 0, 0, 0, 0})) ==
           std::vector<CurrencyNews>{{C("guild_goldsmithing"), 50, true}}));
}

TEST(the_same_event_in_another_zone_or_another_event_tells_nothing)
{
    std::vector<uint8_t> shami = Hex(kShamiTalk);
    std::memcpy(shami.data() + 0x2A, &kBastokMarkets, sizeof(kBastokMarkets));
    CHECK(NewsOf(shami).empty());
    std::vector<uint8_t> ellard = Hex(kEllardTalk);
    std::memcpy(ellard.data() + 0x2A, &kPortJeuno, sizeof(kPortJeuno));
    CHECK(NewsOf(ellard).empty());
    CHECK(NewsOf(MadeEvent(kPortJeuno, 23, {11, 22, 33, 0, 0, 0, 0, 0})).empty()); // Shami's other talk
}

TEST(an_assault_points_message_is_known_by_its_zone)
{
    CHECK(AssaultGain(kIlrusiAtoll, 7532) == C("assault_ilrusi"));
    CHECK(AssaultGain(kPeriqia, 7532) == C("assault_periqia"));
    CHECK(AssaultGain(kLebrosCavern, 7431) == C("assault_lebros"));
    CHECK(!AssaultGain(kLebrosCavern, 7532).has_value()); // Lebros Cavern's dialog numbers it apart
    CHECK(!AssaultGain(kIlrusiAtoll, 7528).has_value());
    CHECK(!AssaultGain(kBastokMarkets, 7532).has_value());
}

TEST(the_unity_packet_holds_your_sparks_and_deeds)
{
    for (const auto& [hex, unity] : {std::pair{kUnityAtLogin, Unity{0, 0}}, std::pair{kUnityTenSparks, Unity{10, 0}},
             std::pair{kUnitySparksAndDeeds, Unity{310, 7}}})
    {
        const std::vector<uint8_t> packet = Hex(hex);
        CHECK(ParseUnity(packet.data(), static_cast<uint32_t>(packet.size())) == unity);
    }
    std::vector<uint8_t> full = Hex(kUnitySparksAndDeeds);
    full[0x07] = 0xFF; // the byte past Sparks' 24 bits
    CHECK(ParseUnity(full.data(), static_cast<uint32_t>(full.size()))->sparks == 310);
    CHECK(!ParseUnity(full.data(), 0x09).has_value());
}

TEST(an_assault_message_carries_its_amount_in_its_first_number)
{
    const std::vector<uint8_t> packet = Hex(kAssault250);
    const std::optional<TalkMessage> talk = ParseTalkMessage(kTalkNumWorkPacket, packet.data(), static_cast<uint32_t>(packet.size()));
    CHECK(talk && talk->who == kYou && talk->message == 7532 && talk->number == 250);
}

TEST(stored_seals_beastcoins_and_guild_points_follow_their_npcs_events)
{
    GameState game;
    ZoneIn(game, kPortJeuno);
    Feed(game, kEventNumPacket, Hex(kShamiTalk));
    Feed(game, kEventNumPacket, Hex(kSagheeraTalk));
    CurrencyValues values = game.Currencies(Nation::None);
    for (const auto& [key, amount] : kStoredSeals)
        CHECK(values[C(key)] == amount);
    CHECK(values[C("ancient_beastcoins")] == 17u);
    Feed(game, kEventNumPacket, MadeEvent(kPortJeuno, 321, {0, 0, 34 << 16, 0, 0, 0, 0, 0}));
    CHECK(game.Currencies(Nation::None)[C("kindred_crests")] == 34u);

    ZoneIn(game, kBastokMarkets);
    Feed(game, kEventNumPacket, Hex(kEllardTalk));
    Feed(game, kEventNumPacket, MadeEvent(kBastokMarkets, 341, {50, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(game.Currencies(Nation::None)[C("guild_goldsmithing")] == 1284u);
    // A gain to a total not yet known leaves it unknown.
    ZoneIn(game, kBastokMines);
    Feed(game, kEventNumPacket, MadeEvent(kBastokMines, 207, {50, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(!game.Currencies(Nation::None)[C("guild_alchemy")].has_value());
}

TEST(sparks_and_deeds_follow_each_unity_packet)
{
    GameState game;
    Feed(game, kUnityPacket, Hex(kUnityTenSparks));
    CHECK(game.Currencies(Nation::None)[C("sparks")] == 10u && game.Currencies(Nation::None)[C("deeds")] == 0u);
    Feed(game, kUnityPacket, Hex(kUnitySparksAndDeeds));
    CHECK(game.Currencies(Nation::None)[C("sparks")] == 310u && game.Currencies(Nation::None)[C("deeds")] == 7u);
    std::vector<uint8_t> cut = Hex(kUnityTenSparks);
    cut.resize(0x09);
    Feed(game, kUnityPacket, cut);
    CHECK(game.Currencies(Nation::None)[C("sparks")] == 310u);
}

TEST(your_assault_points_add_what_the_server_adds_at_entry_and_with_its_message)
{
    GameState game;
    ZoneIn(game, kIlrusiAtoll);
    Feed(game, kTalkNumWorkPacket, Hex(kAssault250));
    CHECK(!game.Currencies(Nation::None)[C("assault_ilrusi")].has_value()); // nothing to add to yet
    std::vector<uint8_t> currencies(0xFC, 0);
    const uint32_t held = 1000;
    std::memcpy(currencies.data() + 0x90, &held, sizeof(held)); // assault_ilrusi_points
    Feed(game, kCurrencies1Packet, currencies);
    // assault/container.lua: 100 at entry without a word, then what was earned past 100 with its message.
    ZoneIn(game, kIlrusiAtoll);
    CHECK(game.Currencies(Nation::None)[C("assault_ilrusi")] == 1100u);
    CHECK(game.Currencies(Nation::None)[C("assault_periqia")] == 0u);
    Feed(game, kTalkNumWorkPacket, Hex(kAssault250));
    CHECK(game.Currencies(Nation::None)[C("assault_ilrusi")] == 1250u);
    Feed(game, kTalkNumWorkPacket, Hex(kAssault60));
    CHECK(game.Currencies(Nation::None)[C("assault_ilrusi")] == 1250u);
    Feed(game, kTalkNumWorkPacket, Hex(kThirtyMinutes));
    std::vector<uint8_t> someoneElse = Hex(kAssault250);
    someoneElse[0x04] = 0x01;
    Feed(game, kTalkNumWorkPacket, someoneElse);
    ZoneIn(game, kBastokMarkets);
    CHECK(game.Currencies(Nation::None)[C("assault_ilrusi")] == 1250u);
    Feed(game, kTalkNumWorkPacket, Hex(kAssault250));
    CHECK(game.Currencies(Nation::None)[C("assault_ilrusi")] == 1250u);
}
