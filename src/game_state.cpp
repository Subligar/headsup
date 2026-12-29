#include "game_state.h"

#include "currency_events.h"
#include "zones.h"

#include <algorithm>
#include <utility>

namespace headsup
{
    namespace
    {
        // assault/container.lua adds 100 at entry without a word, then what was earned past 100 with its message.
        // shortcut: Periqia's Shades of Vengeance mission adds nothing at entry; tell it apart if that 100 is ever missed.
        constexpr int32_t kAssaultEntryPoints = 100;

        void Gain(std::optional<uint32_t>& held, uint32_t amount)
        {
            if (held) *held += amount;
        }

        // A message number past the zone's first fishing message; nothing in a zone without fishing or not yet known.
        std::optional<uint16_t> FishingStep(std::optional<uint16_t> zoneId, uint16_t message)
        {
            const ZoneRecord* zone = zoneId ? ZoneById(*zoneId) : nullptr;
            if (zone == nullptr || zone->fishing == kNoFishing || message < zone->fishing) return std::nullopt;
            return static_cast<uint16_t>(message - zone->fishing);
        }

        // What a zone-in owes goes at once, though never within kConquestAskGap of the last ask; after that, every
        // kPopupRefresh while refresh.
        bool RequestDue(double now, bool owed, const std::optional<double>& asked, bool refresh)
        {
            if (owed) return !asked || now - *asked >= kConquestAskGap;
            return refresh && (!asked || now - *asked >= kPopupRefresh);
        }
    }

    void GameState::Here(uint32_t player, uint16_t zone)
    {
        if (!m_Player) m_Player = player;
        if (!m_Zone) m_Zone = zone;
    }

    void GameState::HeldCrafts(const headsup::Crafts& crafts)
    {
        if (!m_Crafts) m_Crafts = crafts;
    }

    PacketFollowUp GameState::Received(uint16_t id, const uint8_t* data, uint32_t size)
    {
        PacketFollowUp next;
        switch (id)
        {
        case kZoneInPacket:
            m_PlayerStatus.clear(); // target indexes are reused in the next zone
            m_PlayerSyncs.clear();
            m_Looks.clear();
            m_LookChanges.clear();
            m_Untargetable.clear();
            m_CalledForHelp.clear();
            m_ConquestOwed   = true;
            m_Loading        = true;
            m_SkillsSent     = false;
            m_Shares.reset();
            m_Weather    = ParseZoneInWeather(data, size);
            m_Zone       = ParseZoneInZone(data, size);
            m_Fish       = FishCatch{};
            next.zonedIn = true;
            if (const std::optional<uint32_t> player = ParseZoneInPlayer(data, size))
            {
                // Another character's points are not yours: unknown until the server says.
                if (m_Player && *m_Player != *player)
                {
                    m_ConquestBytes.clear();
                    m_Currencies = CurrencyValues{};
                    m_YourPoints.reset();
                    m_Crafts.reset();
                }
                m_Player = *player;
            }
            if (const std::optional<int> assault = m_Zone ? AssaultZone(*m_Zone) : std::nullopt)
                Gain(m_Currencies[*assault], kAssaultEntryPoints);
            break;
        case kBagsSentPacket:
            if (ParseAllBagsSent(data, size)) m_Loading = false;
            break;
        case kTalkNumPacket:
        case kTalkNumWorkPacket:
            if (const std::optional<TalkMessage> talk = ParseTalkMessage(id, data, size); talk && talk->who == m_Player)
            {
                if (const std::optional<uint16_t> step = FishingStep(m_Zone, talk->message)) ReadFishMessage(m_Fish, *step);
                if (const std::optional<int> points = m_Zone ? AssaultGain(*m_Zone, talk->message) : std::nullopt; points && id == kTalkNumWorkPacket)
                    Gain(m_Currencies[*points], static_cast<uint32_t>(std::max(talk->number - kAssaultEntryPoints, 0)));
            }
            break;
        case kCatchPacket:
            if (const std::optional<CatchMessage> caught = ParseCatchMessage(data, size); caught && caught->who == m_Player)
                if (const std::optional<uint16_t> step = FishingStep(m_Zone, caught->message); step && CatchKept(*step))
                    next.caught = caught->item;
            break;
        case kSkillsPacket:
            if (const auto crafts = ParseCrafts(data, size))
            {
                m_Crafts     = *crafts;
                m_SkillsSent = true;
            }
            break;
        case kWeatherPacket:
            if (const auto weather = ParseWeather(data, size)) m_Weather = *weather;
            break;
        case kEventNumPacket:
            next.guardEvent = ParseGuardEvent(data, size);
            if (const std::optional<EventNumbers> e = ParseEventNumbers(data, size))
                for (const CurrencyNews& news : CurrencyNewsOf(e->zone, e->event, e->numbers))
                {
                    if (news.gain)
                        Gain(m_Currencies[news.currency], news.amount);
                    else
                        m_Currencies[news.currency] = news.amount;
                }
            break;
        case kUnityPacket:
            if (const std::optional<Unity> unity = ParseUnity(data, size))
            {
                m_Currencies[*CurrencyOfKey(kSparksKey)] = unity->sparks;
                m_Currencies[*CurrencyOfKey(kDeedsKey)]  = unity->deeds;
            }
            break;
        case kConquestPacket:
            m_ConquestOwed = false; // whether HeadsUp asked or not
            if (const auto owners = ParseConquest(data, size)) m_Owners = *owners;
            if (const auto shares = ParseRegionShares(data, size)) m_Shares = *shares;
            if (data != nullptr) m_ConquestBytes.assign(data, data + size);
            if (const std::optional<ConquestCurrencies> own = ParseConquestCurrencies(data, size))
            {
                m_YourPoints = own->points;
                m_Currencies[*CurrencyOfKey(kImperialStandingKey)] = own->imperialStanding;
            }
            break;
        case kCurrencies1Packet:
            m_YourPoints.reset();
            ReadCurrencies(m_Currencies, id, data, size);
            break;
        case kCurrencies2Packet:
            ReadCurrencies(m_Currencies, id, data, size);
            break;
        case kOtherPlayerPacket:
            if (const auto update = ParseOtherPlayer(data, size))
            {
                if (update->despawn)
                {
                    m_PlayerStatus.erase(update->index);
                    m_PlayerSyncs.erase(update->index);
                    m_Looks.erase(update->index);
                }
                else if (update->status)
                    m_PlayerStatus[update->index] = *update->status;
                if (const std::optional<PlayerLook> look = update->despawn ? std::nullopt : ParseLook(data, size))
                {
                    const auto [seen, first] = m_Looks.try_emplace(update->index, *look);
                    if (!first && seen->second != *look) m_LookChanges.push_back(update->index);
                    seen->second = *look;
                }
            }
            break;
        case kLevelMessagePacket:
            next.gained = ParseExpGain(data, size);
            if (const auto change = ParseLevelMessage(data, size))
                m_PlayerSyncs[change->index].level = change->level;
            break;
        case kEntityUpdatePacket:
            if (const auto update = ParseEntityUpdate(data, size))
            {
                if (update->despawn || update->untargetable == false)
                    m_Untargetable.erase(update->index);
                else if (update->untargetable == true)
                    m_Untargetable.insert(update->index);
                if (update->despawn || update->calledForHelp == false)
                    m_CalledForHelp.erase(update->index);
                else if (update->calledForHelp == true)
                    m_CalledForHelp.insert(update->index);
            }
            break;
        case kCharSyncPacket:
            if (const auto sync = ParseCharSync(data, size))
                m_PlayerSyncs[sync->index].synced = sync->synced;
            break;
        case kOwnStatusPacket:
            if (const auto own = ParseOwnStatus(data, size)) m_OwnStatus = *own;
            break;
        case kCheckReplyPacket:
            next.check  = ParseCheckReply(data, size);
            next.answer = ParseCheckAnswer(data, size);
            next.mobDied = ParseMobDeath(data, size);
            if (const auto change = ParseSkillMessage(data, size); change && change->target == m_Player) next.skillChange = change;
            break;
        case kInspectMessagePacket:
            m_CheckMessage = ParseInspectMessage(data, size);
            break;
        case kInvitePacket: next.invited = ParseInvite(data, size); break;
        case kInviteCancelPacket: next.inviteOver = true; break;
        case kInspectGeneralPacket:
            if (const auto general = ParseInspectGeneral(data, size))
            {
                m_PlayerChecks[general->serverId] = PlayerCheck{*general, m_CheckMessage.value_or(InspectMessage{}), ++m_Order};
                if (const auto it = m_PlayerSyncs.find(general->index); it != m_PlayerSyncs.end()) it->second.level = 0;
                m_CheckMessage.reset();
            }
            break;
        }
        return next;
    }

    const PlayerStatus* GameState::PlayerStatusOf(uint32_t index, uint32_t self) const
    {
        if (index == self) return m_OwnStatus ? &*m_OwnStatus : nullptr;
        const auto it = m_PlayerStatus.find(static_cast<uint16_t>(index));
        return it != m_PlayerStatus.end() ? &it->second : nullptr;
    }

    PlayerSync GameState::SyncOf(uint16_t index) const
    {
        const auto it = m_PlayerSyncs.find(index);
        return it != m_PlayerSyncs.end() ? it->second : PlayerSync{};
    }

    bool GameState::Untargetable(uint16_t index) const { return m_Untargetable.count(index) != 0; }
    bool GameState::CalledForHelp(uint16_t index) const { return m_CalledForHelp.count(index) != 0; }

    bool GameState::ConquestRequestDue(double now, bool open, bool refresh) const
    {
        return open && RequestDue(now, m_ConquestOwed, m_ConquestAsked, refresh);
    }

    void GameState::ConquestRequested(double now)
    {
        m_ConquestOwed  = false;
        m_ConquestAsked = now;
    }

    bool GameState::CurrencyRequestDue(double now, bool open) const
    {
        return open && RequestDue(now, m_CurrenciesOwed, m_CurrenciesAsked, false);
    }

    CurrencyValues GameState::Currencies(Nation yours) const
    {
        CurrencyValues values = m_Currencies;
        if (const std::optional<int> points = NationPoints(yours); points && m_YourPoints) values[*points] = *m_YourPoints;
        return values;
    }

    void GameState::CurrencyRequested(double now)
    {
        m_CurrenciesOwed  = false;
        m_CurrenciesAsked = now;
    }

    const PlayerCheck* GameState::PlayerCheckOf(uint32_t serverId) const
    {
        const auto it = m_PlayerChecks.find(serverId);
        return it != m_PlayerChecks.end() ? &it->second : nullptr;
    }

    void GameState::LookedUp(uint32_t serverId, uint16_t index, const SearchedPlayer& answer)
    {
        m_Lookups[serverId] = Lookup{PlayerJobs{answer.mainJob, answer.mainLevel, answer.subJob, answer.subLevel}, ++m_Order};
        if (const auto it = m_PlayerSyncs.find(index); it != m_PlayerSyncs.end()) it->second.level = 0;
    }

    std::optional<PlayerJobs> GameState::ReportedJobs(uint32_t serverId) const
    {
        const auto check = m_PlayerChecks.find(serverId);
        const auto found = m_Lookups.find(serverId);
        const bool checked = check != m_PlayerChecks.end(), looked = found != m_Lookups.end();
        if (!checked && !looked) return std::nullopt;
        const PlayerJobs jobs = looked && (!checked || found->second.order > check->second.order)
                                    ? found->second.jobs
                                    : PlayerJobs{check->second.general.mainJob, check->second.general.mainLevel,
                                          check->second.general.subJob, check->second.general.subLevel};
        return jobs.mainJob != 0 ? std::optional(jobs) : std::nullopt;
    }

    std::vector<uint16_t> GameState::TakeLookChanges() { return std::exchange(m_LookChanges, {}); }
}
