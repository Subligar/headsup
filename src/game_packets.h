#pragma once

#include "guild_points.h"

#include "weather.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace headsup
{
    constexpr uint16_t kZoneInPacket         = 0x00A; // server to client: entering a zone
    constexpr uint16_t kBagsSentPacket       = 0x01D; // server to client: a bag, or every bag, is sent (ITEM_SAME)
    constexpr uint16_t kWeatherPacket        = 0x057; // server to client: the zone's weather changed
    constexpr uint16_t kSkillsPacket         = 0x062; // server to client: your skills, the crafts' ranks among them
    constexpr uint16_t kConquestPacket       = 0x05E; // server to client: the conquest standings
    // Client to server: GP_CLI_COMMAND_REQCONQUEST, which the game sends when Region Info opens. Phoenix answers with
    // a kConquestPacket and a 0x071 (0x05a_reqconquest.cpp).
    constexpr uint16_t kConquestRequestPacket = 0x05A;
    // A client packet's bytes as Ashita's AddOutgoingPacket takes them, header and all: the id in the first word's low
    // 9 bits, the size in 4-byte words in its high 7, then the sync word, which the game fills in, and zeros.
    template <size_t Size>
    constexpr std::array<uint8_t, Size> RequestHeader(uint16_t id)
    {
        constexpr int kIdBits         = 9;
        constexpr size_t kWordBytes   = 4;
        const auto word               = static_cast<uint16_t>(id | Size / kWordBytes << kIdBits);
        std::array<uint8_t, Size> bytes{};
        bytes[0] = static_cast<uint8_t>(word);
        bytes[1] = static_cast<uint8_t>(word >> 8);
        return bytes;
    }
    constexpr size_t kBareHeaderBytes = 4; // a packet of its header alone
    constexpr std::array<uint8_t, kBareHeaderBytes> kConquestRequest = RequestHeader<kBareHeaderBytes>(kConquestRequestPacket);
    constexpr uint16_t kInspectGeneralPacket = 0x0C9; // server to client: a check's equipment or general part
    constexpr uint16_t kInspectMessagePacket = 0x0CA; // server to client: a check's name, title and bazaar message
    constexpr uint16_t kTalkNumPacket        = 0x036; // server to client: a message from the zone's dialog
    constexpr uint16_t kTalkNumWorkPacket    = 0x02A; // server to client: one with numbers in it
    constexpr uint16_t kUnityPacket          = 0x110; // server to client: your Sparks and Deeds, after each change in Sparks
    constexpr uint16_t kCatchPacket          = 0x027; // server to client: a numbered message with an item and a count
    constexpr uint16_t kInvitePacket         = 0x0DC; // server to client: you are invited to a party or an alliance
    constexpr uint16_t kInviteCancelPacket   = 0x0DE; // server to client: the invite is off (Phoenix never sends it)
    constexpr uint16_t kInviteAnswerPacket   = 0x074; // client to server: /join or /decline

    // Offsets count Ashita's 4-byte header. Phoenix's s2c 0x00A: WeatherNumber at 0x68.
    std::optional<Weather> ParseZoneInWeather(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x00A: your server id (UniqueNo) at 0x04.
    std::optional<uint32_t> ParseZoneInPlayer(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x00A: the zone's number (ZoneNo) at 0x30.
    std::optional<uint16_t> ParseZoneInZone(const uint8_t* data, uint32_t size);
    struct PartyInvite
    {
        std::string name; // the inviter's
        bool alliance = false;
        bool operator==(const PartyInvite&) const = default;
    };
    // Phoenix's s2c 0x0DC: Kind at 0x0B (5 an alliance, anything else a party, as the client reads it) and sName at
    // 0x0C, 16 bytes with no zero after a name that long. The ids at 0x04 and 0x08 are your own when the inviter is
    // on your map server, so nothing reads them.
    std::optional<PartyInvite> ParseInvite(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x01D: State at 0x04 is 1 (AllLoaded) once every bag is sent, which it sends last at a zone-in.
    bool ParseAllBagsSent(const uint8_t* data, uint32_t size);
    // A kTalkNumPacket's or kTalkNumWorkPacket's message number in the zone's dialog and whose it is (UniqueNo, at
    // 0x04): MesNum at 0x0A or 0x1A, its top bit (show the speaker's name) dropped.
    struct TalkMessage
    {
        uint32_t who = 0;
        uint16_t message = 0;
        int32_t number = 0; // a kTalkNumWorkPacket's first number (Num[0] at 0x08); 0 for a kTalkNumPacket
    };
    std::optional<TalkMessage> ParseTalkMessage(uint16_t id, const uint8_t* data, uint32_t size);
    // A kCatchPacket's message, whose it is and its item: UniqueNo at 0x04, MesNum at 0x0A (its top bit dropped), the
    // item at 0x10. The server sends a catch to everyone near the angler.
    struct CatchMessage
    {
        uint32_t who = 0;
        uint16_t message = 0;
        uint16_t item = 0;
    };
    std::optional<CatchMessage> ParseCatchMessage(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x110 (GP_SERV_COMMAND_UNITY): Sparks in the low 24 bits at 0x04, Deeds at 0x08.
    struct Unity
    {
        uint32_t sparks = 0;
        uint16_t deeds  = 0;
        bool operator==(const Unity&) const = default;
    };
    std::optional<Unity> ParseUnity(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x057: WeatherNumber at 0x08.
    std::optional<Weather> ParseWeather(const uint8_t* data, uint32_t size);
    // A craft's word as the server sends it and the game keeps it: its rank, level and cap flag.
    CraftSkill CraftSkillOf(uint16_t word);
    // Your rank and level in each craft, from the skills packet.
    std::optional<Crafts> ParseCrafts(const uint8_t* data, uint32_t size);
    // The same from the crafts' craftskill_t words, Fishing first, as the packet and the game's memory both hold them.
    Crafts CraftsOf(std::span<const uint16_t, kCraftGuilds> words);

    enum class Nation : uint8_t
    {
        None, // no one, or neutral
        SanDoria,
        Bastok,
        Windurst,
        Beastmen,
    };
    constexpr int kConquestRegionCount = 19; // Ronfaure (0) to the Tavnazian Archipelago (18), REGION_TYPE's numbers
    using RegionOwners                 = std::array<Nation, kConquestRegionCount>;
    // Phoenix's s2c 0x05E: region i's owner byte at 0x1D + 4i, 0 none, 1 San d'Oria, 2 Bastok, 3 Windurst, 4 beastmen.
    std::optional<RegionOwners> ParseConquest(const uint8_t* data, uint32_t size);
    // Phoenix's s2c 0x05E past the owners (0x05e_conquest.h): each contender's share of the influence in the region
    // you are in, in whole percents rounded down: San d'Oria at 0x86, Bastok at 0x87, Windurst at 0x88, the beastmen
    // at 0x94. The packet does not name the region. At the tally a region goes to whoever is ahead of all three
    // others (updateWeekConquest).
    struct RegionShare
    {
        Nation nation   = Nation::None;
        uint8_t percent = 0;
        bool operator==(const RegionShare&) const = default;
    };
    constexpr int kContenderNations = 4; // San d'Oria to the beastmen
    // The largest share first, equal shares in Nation's order.
    using RegionShares = std::array<RegionShare, kContenderNations>;
    // Nothing for a short packet, or for shares of more than 100 in all, which a layout other than Phoenix's would
    // give.
    // What a kConquestPacket says of your own: your nation's conquest points and your Imperial Standing.
    struct ConquestCurrencies
    {
        uint32_t points = 0, imperialStanding = 0;
    };
    std::optional<ConquestCurrencies> ParseConquestCurrencies(const uint8_t* data, uint32_t size);
    std::optional<RegionShares> ParseRegionShares(const uint8_t* data, uint32_t size);
    constexpr uint8_t NationBit(Nation nation) { return static_cast<uint8_t>(1u << (static_cast<int>(nation) - 1)); }
    const char* NationName(Nation nation); // "San d'Oria", ...; "" for none
    uint32_t NationColor(Nation nation);

    // Phoenix's s2c 0x0C9 general (0x0c9_equip_inspect_general.h): UniqNo at 0x04, ActIndex at 0x08, OptionFlag 0x01
    // at 0x0A, the linkshell's name at 0x10, jobs at 0x22, levels at 0x24, the master level at 0x27, flags at 0x28.
    // The jobs and levels are 0 for an anonymous player.
    struct InspectGeneral
    {
        uint32_t serverId = 0;
        uint16_t index    = 0;
        std::string linkshell;
        uint8_t mainJob = 0, subJob = 0, mainLevel = 0, subLevel = 0, masterLevel = 0;
        bool operator==(const InspectGeneral&) const = default;
    };
    std::optional<InspectGeneral> ParseInspectGeneral(const uint8_t* data, uint32_t size);

    // Phoenix's s2c 0x0CA (0x0ca_inspect_message.h): the name at 0x80, 16 bytes; the title number at 0x90.
    struct InspectMessage
    {
        std::string name;
        uint32_t title = 0;
        bool operator==(const InspectMessage&) const = default;
    };
    std::optional<InspectMessage> ParseInspectMessage(const uint8_t* data, uint32_t size);

    constexpr uint16_t kEntityUpdatePacket = 0x00E; // server to client: an NPC's or a mob's update
    struct EntityUpdate
    {
        uint16_t index; // entity target index
        bool despawn;
        std::optional<bool> untargetable; // when the update carries the entity's flags
        std::optional<bool> calledForHelp;
    };
    // From Phoenix's src/map/packets/entity_update.cpp: a mob or an NPC set untargetable, as a Chigoe is until it
    // engages, has the flags' Untargetable bit (the packet's TargetOffFlag) in every update that carries them, and a
    // mob whose claimer called for help the CallForHelp bit.
    std::optional<EntityUpdate> ParseEntityUpdate(const uint8_t* data, uint32_t size);

    // A linkshell's name as Phoenix packs it (EncodeStringLinkshell): 6-bit codes from the first byte's top bits,
    // a-z 1 to 26, A-Z 27 to 52, 0-9 53 to 62, ended by 63 or by four 1 bits and zeros, 20 at most.
    std::string LinkshellName(const uint8_t* packed, size_t bytes);
    // A container's slots as the client keeps them (Ashita's items_t): items sit from slot 1 to the capacity the game
    // reports, and the last slot to look in is never past the array's end.
    constexpr uint32_t kContainerSlots = 81;
    constexpr uint32_t LastItemSlot(uint32_t capacity)
    {
        return capacity < kContainerSlots ? capacity : kContainerSlots - 1;
    }
}
