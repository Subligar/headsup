#include "tracker.h"

#include "markup.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace headsup
{
    Category Classify(const MobRecord* mob, int checkedLevel, const PlayerState& player)
    {
        if (mob == nullptr) return Category::Unknown;
        const bool notorious  = (mob->flags & kMobNotorious) != 0;
        const Category attack = notorious ? Category::NmWillAttack : Category::WillAttack;
        const Category ignore = notorious ? Category::NmWontAttack : Category::WontAttack;

        if (!IsAggressive(*mob)) return ignore;
        if (mob->flags & kMobAlwaysAggro) return attack;
        // Unknown player level, or a level only a spawn script knows: warn rather than paint an aggressive mob safe.
        if (player.level <= 0 || (checkedLevel <= 0 && mob->maxLevel == 0)) return attack;
        // This spawn's checked level, else the top of the range: if any spawn of this mob can aggro, warn.
        const int level = checkedLevel > 0 ? checkedLevel : mob->maxLevel + mob->expLevelMod;
        if (Difficulty(player.level, level) != Con::TooWeak) return attack;
        return player.sitting ? attack : ignore;
    }

    bool HiddenInEvent(const Settings& settings, const PlayerState& player) { return settings.hideInEvent && player.inEvent; }

    bool IsClaimed(uint32_t claimStatus) { return claimStatus != 0; }

    bool ClaimedByParty(uint32_t claimStatus, const std::vector<uint32_t>& partyServerIds)
    {
        return IsClaimed(claimStatus) && std::ranges::find(partyServerIds, claimStatus) != partyServerIds.end();
    }

    bool PlayerInCombat(std::span<const ActorInput> actors)
    {
        return std::ranges::any_of(actors, [](const ActorInput& a) {
            return (a.self && a.engaged) || (a.kind == EntityKind::Mob && !a.pet && a.alive && a.claimedByParty);
        });
    }

    namespace
    {
        // As much of the name as its room holds, and the terminator.
        template <size_t N>
        void CopyName(char (&to)[N], const char* from)
        {
            const size_t length = strnlen(from, N - 1);
            std::memcpy(to, from, length);
            to[length] = '\0';
        }
    }

    void Tracker::Update(const std::vector<ActorInput>& actors, const PlayerState& player, const Settings& settings,
        const CursorTargets& targets)
    {
        m_Actors.clear();
        m_Actors.reserve(actors.size());
        m_Player   = player;
        m_Min      = UINT32_MAX;
        m_Max      = 0;
        m_Outlined = 0;
        m_Order.clear();
        for (const ActorInput& a : actors)
        {
            if (a.actor == 0) continue;
            // Filled where it is kept: an ActorInfo is some 200 bytes, and Update runs for every actor every frame.
            const auto [entry, added] = m_Actors.try_emplace(a.actor);
            ActorInfo& info           = entry->second;
            if (!added) info = ActorInfo{}; // listed twice: the later entry alone counts
            info.index       = a.index;
            info.serverId    = a.serverId;
            info.kind        = a.kind;
            info.alive       = a.alive;
            info.distance    = a.distance;
            info.pose        = a.pose;
            info.feet        = a.feet;
            CopyName(info.name, a.name);
            CopyName(info.ownerName, a.ownerName);
            if (a.checked != nullptr) info.checked = *a.checked;
            info.status = a.status;
            info.jobs   = a.jobs;
            info.title  = a.title;
            info.hpPercent = a.hpPercent;
            info.pool      = a.pool;
            // A stranger's are left out while Players' Only Party Members is on.
            if (a.kind != EntityKind::Player || a.self || a.party || !settings.Kind(PlateKind::Players).statusPartyOnly)
                info.statuses = a.statuses;
            EntityState& st = info.state;
            st.kind      = a.kind;
            st.self      = a.self;
            st.pet       = a.pet;
            st.alive     = a.alive;
            st.target    = TargetStateOf(a.index, targets);
            st.claim     = a.calledForHelp    ? ClaimState::CalledForHelp
                           : a.claimedByParty ? ClaimState::Yours
                           : a.claimed        ? ClaimState::Others
                                              : ClaimState::Unclaimed;
            st.playerRow = PlayerRowOf(a.party, a.isFriend);
            st.petRow    = a.petRow;
            if (a.kind == EntityKind::Mob)
            {
                const MobRecord* mob   = MobById(a.serverId);
                const bool placeholder = mob != nullptr && mob->placeholderOf != 0;
                info.mob               = mob;
                info.placeholder       = placeholder;
                if (a.alive) info.level = MakeLabel(mob, a.checked, player.level);
                const Category classified = Classify(mob, a.checked ? a.checked->level : 0, player);
                st.nature     = NatureOf(classified, placeholder);
                st.classified = classified;
                // Called for help, a mob has lost its claimer and is still fought: the others' claim row has it.
                st.row        = MobRowOf(st.nature, a.claimedByParty, a.claimed || a.calledForHelp, a.alive);
                st.toughness  = info.level.shade;
                st.tooWeak    = info.level.shade == LabelShade::TooWeak;
            }
            const OutlineMode mode = OutlineModeOf(st, settings);
            info.outlineRow        = OutlineRowOf(st, settings);
            // A dead mob's row decides for it; nothing else dead is outlined, and a pet goes by the pets' rows. Nothing
            // the player cannot target is outlined, as a Chigoe until it engages.
            info.noOutline = !settings.enabled || !settings.outlines                ? NoOutline::OutlinesOff
                             : HiddenInEvent(settings, player)                      ? NoOutline::HiddenInEvent
                             : !a.alive && PlateKindOf(st) != PlateKind::Mobs       ? NoOutline::Dead
                             : a.untargetable                                       ? NoOutline::Untargetable
                             : !(a.distance <= settings.maxDistance)                ? NoOutline::TooFar
                             : mode == OutlineMode::Shown                           ? NoOutline::None
                             : mode != OutlineMode::WhenTargeted                    ? NoOutline::RowOff
                             : Targeted(st.target)                                  ? NoOutline::None
                                                                                    : NoOutline::NotTargeted;
            if (info.noOutline == NoOutline::None)
            {
                info.outline    = true;
                info.stencilRef = static_cast<uint8_t>(m_Outlined % kMaxStencilRef + 1);
                info.argb       = RowColor(st, settings);
                info.outlineAlpha = OutlineAlpha(settings.outlineOpacity, a.distance, settings.maxDistance, settings.outlineFadeIn);
                ++m_Outlined;
            }
            if (a.kind == EntityKind::Player && a.status) info.linkshellArgb = a.status->linkshellArgb;
            m_Order.push_back(a.actor);
            m_Min = std::min(m_Min, a.actor);
            m_Max = std::max(m_Max, a.actor);
        }
    }

    const ActorInfo* Tracker::Find(ActorPtr actor) const
    {
        if (actor < m_Min || actor > m_Max) return nullptr; // cheap reject for the stack scan
        const auto it = m_Actors.find(actor);
        return it == m_Actors.end() ? nullptr : &it->second;
    }

    const ActorInfo* Tracker::FindIndex(uint16_t index) const
    {
        if (index == 0) return nullptr;
        for (const auto& [actor, info] : m_Actors)
            if (info.index == index) return &info;
        return nullptr;
    }

    const ActorInfo* FindOwner(const uint32_t* begin, const uint32_t* end, const Tracker& tracker)
    {
        for (const uint32_t* p = begin; p < end; ++p)
            if (const ActorInfo* info = tracker.Find(*p)) return info;
        return nullptr;
    }

    const ActorInfo* FindOwnerAboveCaller(const uint32_t* begin, const uint32_t* end, const Tracker& tracker,
        uint32_t codeBegin, uint32_t codeEnd)
    {
        for (const uint32_t* p = begin; p < end; ++p)
            if (*p >= codeBegin && *p < codeEnd) return FindOwner(p + 1, end, tracker);
        return FindOwner(begin, end, tracker);
    }

    std::string DistanceText(float yalms) { return std::isfinite(yalms) ? "(" + Decimal(yalms, 1) + ")" : std::string(); }

    float DistanceFromSquared(float squared)
    {
        if (std::isnan(squared)) return squared;
        return squared > 0.0f ? std::sqrt(squared) : 0.0f;
    }
}
