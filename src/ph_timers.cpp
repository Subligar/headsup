#include "ph_timers.h"

#include "labels.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace headsup
{
    namespace
    {
        constexpr uint32_t kZoneBits         = 0xFFF;
        constexpr int kSecondsPerMinute      = 60;
        constexpr int kSecondsPerHour        = 3600;
        constexpr const char* kUpText        = "up";
        constexpr const char* kUnknownNmName = "NM";
    }

    bool CanTrack(const MobRecord& mob)
    {
        return mob.respawn > 0 && mob.placeholderOf == 0 && mob.placeholders == 0 && (mob.flags & kMobNotorious) == 0;
    }

    bool TracksKind(std::span<const uint32_t> tracked, const MobRecord& mob)
    {
        const auto zone = [](uint32_t serverId) { return (serverId >> kTargetIndexWidth) & kZoneBits; };
        return CanTrack(mob) && std::ranges::any_of(tracked, [&](uint32_t id) {
            const MobRecord* kind = MobById(id);
            return kind != nullptr && zone(id) == zone(mob.id) && std::strcmp(kind->name, mob.name) == 0;
        });
    }

    std::optional<PhSighting> SightingOf(const MobRecord* mob, std::span<const uint32_t> tracked)
    {
        if (mob == nullptr) return std::nullopt;
        if (mob->placeholders > 0) return PhSighting{mob->id, mob->placeholderRespawn, mob->name};
        if (TracksKind(tracked, *mob)) return PhSighting{mob->id, mob->respawn, mob->name};
        if (mob->placeholderOf == 0) return std::nullopt;
        const MobRecord* nm = MobById(mob->placeholderOf);
        return PhSighting{mob->id, mob->respawn, nm != nullptr ? nm->name : kUnknownNmName};
    }

    bool EarnsTimer(bool targeted, bool onScreen, bool active) { return targeted || (active && onScreen); }

    void Activity::Pose(double now, WorldPoint at, float heading)
    {
        if (m_At && (at.x != m_At->x || at.y != m_At->y || at.z != m_At->z || heading != m_Heading)) m_MovedAt = now;
        m_At      = at;
        m_Heading = heading;
    }

    void PhTimers::Died(double now, const PhSighting& mob)
    {
        if (!m_Earned.erase(mob.serverId) || mob.respawnSeconds == 0) return;
        // An NM spawns in a placeholder's place, so its timer is theirs: one timer, not theirs left up beside it.
        if (const MobRecord* nm = MobById(mob.serverId); nm != nullptr && nm->placeholders > 0)
            std::erase_if(m_Timers, [&](const auto& entry) {
                const MobRecord* ph = MobById(entry.first);
                return ph != nullptr && ph->placeholderOf == mob.serverId;
            });
        m_Timers[mob.serverId] = Timer{mob.name,
            now - kDefeatMessageSeconds + kDeathToDespawnSeconds + static_cast<double>(mob.respawnSeconds)};
    }

    void PhTimers::Update(double now, const std::vector<uint32_t>& aliveMobs, int upMinutes)
    {
        for (const uint32_t serverId : aliveMobs)
            m_Timers.erase(serverId);
        const double up = static_cast<double>(upMinutes) * kSecondsPerMinute;
        std::erase_if(m_Timers, [&](const auto& entry) { return now > entry.second.dueAt + up; });
    }

    std::vector<TimerLine> PhTimers::Lines(uint16_t zone, double now) const
    {
        std::vector<std::pair<uint32_t, const Timer*>> here;
        for (const auto& [serverId, timer] : m_Timers)
            if (((serverId >> kTargetIndexWidth) & kZoneBits) == zone) here.emplace_back(serverId, &timer);
        std::sort(here.begin(), here.end(), [](const auto& a, const auto& b) { return a.second->dueAt < b.second->dueAt; });
        std::vector<TimerLine> lines;
        for (const auto& [serverId, timer] : here)
        {
            const bool up = now >= timer->dueAt;
            lines.push_back(TimerLine{timer->name + " " + IdText(serverId) + " " + (up ? kUpText : Countdown(timer->dueAt - now)), up});
        }
        return lines;
    }

    std::optional<double> PhTimers::SecondsLeft(uint32_t serverId, double now) const
    {
        const auto it = m_Timers.find(serverId);
        if (it == m_Timers.end()) return std::nullopt;
        return std::max(0.0, it->second.dueAt - now);
    }

    std::string Countdown(double seconds)
    {
        const int total = static_cast<int>(std::ceil(seconds));
        const int hours = total / kSecondsPerHour, minutes = total % kSecondsPerHour / kSecondsPerMinute, rest = total % kSecondsPerMinute;
        char text[32];
        if (hours > 0)
            std::snprintf(text, sizeof(text), "%d:%02d:%02d", hours, minutes, rest);
        else
            std::snprintf(text, sizeof(text), "%d:%02d", minutes, rest);
        return text;
    }
}
