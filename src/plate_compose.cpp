#include "plate_compose.h"

#include "bar_job.h"
#include "bar_party.h"
#include "bar_statuses.h"
#include "entity_state.h"
#include "icons.h"
#include "labels.h"
#include "look.h"
#include "plate_template.h"
#include "status_icons.h"
#include "titles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace headsup
{
    namespace
    {
        constexpr char kSpace          = ' ';
        constexpr const char* kJobJoin = "/";
        constexpr const char* kLevelsJoin = " / "; // Job & Level's, between the main job and the subjob
        constexpr const char* kLevelWord = "Level "; // before a player's level known without their job
        constexpr const char* kPercentSign = "%";
        constexpr int kGraySteps = 10; // Gray Out Name by HP changes the color only each tenth of HP

        const LineDesign& StyleLine(const KindSettings& kind, int line) { return kind.lines[StyleLineOf(kind, line)]; }

        // The percent of the base size as pixels.
        float BasePixels(const Settings& s, int percent)
        {
            return static_cast<float>(s.baseSize) * static_cast<float>(percent) / kPercent;
        }

        LineLook LookOf(const LineDesign& d, const EntityState& state, const Settings& s, uint32_t gameArgb)
        {
            LineLook look;
            look.font        = d.font.empty() ? s.defaultFont : d.font;
            look.style       = d.style;
            look.textSize    = BasePixels(s, d.textSize);
            look.iconSize    = static_cast<float>(s.baseIconSize) * static_cast<float>(d.iconSize) / kPercent;
            look.padding     = static_cast<float>(d.padding);
            look.offset      = static_cast<float>(d.offset);
            look.color       = ResolveColor(d.color, state, s.palette, gameArgb);
            look.shadow      = static_cast<float>(d.shadow) / kPercent * kShadowUnit;
            look.shadowColor = ResolveColor(d.shadowColor, state, s.palette, gameArgb);
            look.glow        = static_cast<float>(d.glow) / kPercent;
            look.glowSize    = static_cast<float>(d.glowSize) / kPercent;
            look.glowColor   = ResolveColor(d.glowColor, state, s.palette, gameArgb);
            look.align       = d.align;
            return look;
        }

        bool IsMob(const ActorInfo& info) { return info.state.kind == EntityKind::Mob; }
        bool IsPlayer(const ActorInfo& info) { return info.state.kind == EntityKind::Player; }

        // Whether the HP and MP tags show anything: a living mob, player or pet.
        bool ShowsPools(const ActorInfo& info) { return info.state.alive && HasPlateBars(PlateKindOf(info.state)); }
        // And the MP ones: the game sends MP only for you and your party, and only a job with MP has any.
        bool ShowsMp(const ActorInfo& info)
        {
            return ShowsPools(info) && info.pool && info.jobs && UsesMp(info.jobs->mainJob, info.jobs->subJob, info.jobs->subLevel);
        }

        // A bar tag's share of its pool, from 0 to 1; none where the tag shows nothing.
        std::optional<float> BarFill(Tag tag, const ActorInfo& info)
        {
            if (!ShowsPools(info)) return std::nullopt;
            if (tag == Tag::HpBar) return static_cast<float>(info.hpPercent) / kPercent;
            if (!ShowsMp(info)) return std::nullopt;
            return static_cast<float>(info.pool->mpPercent) / kPercent;
        }

        std::string JobText(const PlayerJobs& jobs)
        {
            std::string text = JobName(jobs.mainJob);
            if (jobs.subJob != 0) text += kJobJoin + std::string(JobName(jobs.subJob));
            return text;
        }

        std::string TagText(Tag tag, const ActorInfo& info, const PlayerState& player)
        {
            const CheckResult* checked = info.checked ? &*info.checked : nullptr;
            switch (tag)
            {
            case Tag::Name:
                return info.name;
            case Tag::Owner:
                return info.ownerName;
            case Tag::Distance:
                return DistanceText(info.distance);
            case Tag::Level:
                if (IsMob(info)) return LevelText(info.mob, checked);
                if (IsPlayer(info) && info.jobs && info.jobs->mainLevel != 0) return std::to_string(info.jobs->mainLevel);
                return {};
            case Tag::Con:
                return IsMob(info) ? ConText(info.mob, checked, player.level) : std::string();
            case Tag::Id:
                return IsMob(info) ? IdText(info.serverId) : std::string();
            case Tag::ServerId:
                return IsMob(info) ? ServerIdText(info.serverId) : std::string();
            case Tag::Ph:
                return IsMob(info) && info.placeholder ? kPlaceholderMark : std::string();
            case Tag::Job:
                return IsPlayer(info) && info.jobs && info.jobs->mainJob != 0 ? JobText(*info.jobs) : std::string();
            case Tag::Title:
                return IsPlayer(info) ? TitleName(info.title) : std::string();
            case Tag::SubLevel:
                return IsPlayer(info) && info.jobs && info.jobs->subJob != 0 && info.jobs->subLevel != 0
                           ? std::to_string(info.jobs->subLevel)
                           : std::string();
            case Tag::JobLevel:
            {
                if (!IsPlayer(info) || !info.jobs) return {};
                const PlayerJobs& jobs = *info.jobs;
                if (jobs.mainJob == 0) return jobs.mainLevel != 0 ? kLevelWord + std::to_string(jobs.mainLevel) : std::string();
                // Each job after its level, when known: "75 WAR / 37 NIN".
                const auto leveled = [](uint8_t level, uint8_t job) {
                    return level != 0 ? std::to_string(level) + kSpace + JobName(job) : std::string(JobName(job));
                };
                std::string text = leveled(jobs.mainLevel, jobs.mainJob);
                if (jobs.subJob != 0) text += kLevelsJoin + leveled(jobs.subLevel, jobs.subJob);
                return text;
            }
            case Tag::Hpp:
                return ShowsPools(info) ? std::to_string(info.hpPercent) + kPercentSign : std::string();
            case Tag::Hp:
                return ShowsPools(info) && info.pool ? std::to_string(info.pool->hp) : std::string();
            case Tag::Mpp:
                return ShowsMp(info) ? std::to_string(info.pool->mpPercent) + kPercentSign : std::string();
            case Tag::Mp:
                return ShowsMp(info) ? std::to_string(info.pool->mp) : std::string();
            default:
                return {};
            }
        }

        // A player's status icon that the kind's limit counts: every one but GM's and link-dead's, which are always drawn.
        bool IsCountedIcon(Tag tag) { return tag != Tag::Gm && tag != Tag::LinkDead && EntryOf(tag).icon.has_value(); }

        // The icon a player's plate always shows (Phoenix's rule for a GM's; the user's for R0, which then stands alone).
        std::optional<Tag> ForcedTag(const ActorInfo& info)
        {
            if (info.state.kind != EntityKind::Player || !info.status) return std::nullopt;
            if (info.status->linkDead) return Tag::LinkDead;
            if (info.status->gm) return Tag::Gm;
            return std::nullopt;
        }

        // What a mob's badge tags draw from, figured once for every badge group on its plate.
        struct MobBadges
        {
            InfoIconSet all;
            RankNumbers numbers;
        };
        MobBadges BadgesOf(const ActorInfo& info, const PlayerState& player, const Settings& s)
        {
            BadgeRules rules{.elementWeakRank = s.elementWeakRank, .elementResistRank = s.elementResistRank,
                .maxElements = s.maxElements};
            std::ranges::copy(s.statusBadges, rules.status);
            return MobBadges{InfoIconsFor(info.mob ? &ResistancesOf(*info.mob) : nullptr, rules),
                RankNumbers{s.rankDisplay, s.countAccuracy, player.caster ? &*player.caster : nullptr,
                    info.mob ? MagicTargetOf(*info.mob, info.checked ? info.checked->level : 0) : std::nullopt}};
        }

        bool IsStatusTag(Tag tag) { return tag == Tag::Buffs || tag == Tag::Debuffs; }

        // The entity's statuses on the tag's side whose name is starred, one for each name, in the entity's order.
        std::vector<IconDraw> StatusIcons(Tag tag, const ActorInfo& info, const Settings& s)
        {
            std::vector<IconDraw> out;
            const PlateKind kind = PlateKindOf(info.state);
            if (!HasPlateStatuses(kind)) return out;
            const KindSettings& design = s.Kind(kind);
            const auto drawn = [&](std::string_view name) {
                return std::ranges::any_of(out, [&](const IconDraw& d) { return name == StatusName(*d.status); });
            };
            for (int i = 0; i < info.statuses.count; ++i)
            {
                const uint16_t id = info.statuses.ids[static_cast<size_t>(i)];
                const std::string_view name = StatusName(id);
                if (IsDebuff(id) != (tag == Tag::Debuffs) || name.empty() || !StarredByName(design.shownStatuses, id) || drawn(name))
                    continue;
                out.push_back(IconDraw{.status = id, .back = design.statusBack});
            }
            return out;
        }

        std::vector<IconDraw> TagIcons(Tag tag, const ActorInfo& info, const PlayerState& player, const Settings& s,
            std::optional<MobBadges>& badges)
        {
            std::vector<IconDraw> out;
            const TagEntry& entry = EntryOf(tag);
            if (IsStatusTag(tag)) return StatusIcons(tag, info, s);
            if (tag == Tag::Detect)
            {
                if (!IsMob(info)) return out;
                const IconSet set = IconsFor(info.mob, s.detectionShown);
                for (int i = 0; i < set.count; ++i) out.push_back(IconDraw{.icon = set.icons[i]});
                return out;
            }
            if (entry.group)
            {
                if (!IsMob(info)) return out;
                if (!badges) badges.emplace(BadgesOf(info, player, s));
                const InfoIconSet set = InfoIconsOf(badges->all, *entry.group);
                for (int i = 0; i < set.count; ++i)
                    out.push_back(IconDraw{.icon = set.icons[i].icon, .badge = BadgeText(set.icons[i], badges->numbers),
                        .badgeColor = BadgeColor(set.icons[i].badge, s), .status = set.icons[i].status});
                return out;
            }
            if (!entry.icon || !IsPlayer(info) || !info.status || !((*info.status).*entry.status)) return out;
            out.push_back(IconDraw{.icon = *entry.icon, .paint = tag == Tag::Linkshell ? std::optional(info.linkshellArgb) : std::nullopt});
            return out;
        }

        // A design line's template as last parsed, parsed again only when its text changes (one thread composes).
        const std::vector<Atom>& ParsedLine(PlateKind kind, int line, const std::string& text)
        {
            struct Parsed
            {
                std::string text;
                std::vector<Atom> atoms;
            };
            static std::array<std::array<Parsed, kPlateLines>, kPlateKindCount> parsed;
            Parsed& at = parsed[static_cast<size_t>(kind)][static_cast<size_t>(line)];
            if (at.text != text)
            {
                at.atoms = ParseTemplate(text);
                at.text  = text;
            }
            return at.atoms;
        }

        // Appends an atom's rendering: letters join the open text run, spaces beside an icon run become a gap.
        struct LineBuilder
        {
            std::vector<PlateItem> items;
            std::string pending;
            bool pendingName = false;
            bool trimNext    = false; // a tag that rendered nothing sat after a space, so the next literal's first space goes
            bool badgeRun    = false; // the last icon run is a badge group's, which wraps apart from other icons

            bool AfterIcons() const { return !items.empty() && items.back().kind == ItemKind::Icons; }
            bool AfterIconsOrBar() const { return AfterIcons() || (!items.empty() && items.back().kind == ItemKind::Bar); }
            void Space(size_t count) { items.push_back(PlateItem{.kind = ItemKind::Space, .spaces = static_cast<int>(count)}); }

            void Empty() { trimNext = pending.ends_with(kSpace); }

            void Literal(std::string_view s)
            {
                if (trimNext && s.starts_with(kSpace)) s.remove_prefix(1);
                trimNext = false;
                pending += s;
            }

            void Text(std::string_view s, bool name = false)
            {
                if (s.empty()) return Empty();
                trimNext = false;
                pending += s;
                pendingName = pendingName || name;
            }

            void Flush(bool iconFollows)
            {
                const size_t first = pending.find_first_not_of(kSpace);
                if (first == std::string::npos)
                {
                    if (!pending.empty() && AfterIconsOrBar() && iconFollows) Space(pending.size());
                }
                else
                {
                    const size_t last = pending.find_last_not_of(kSpace);
                    if (first > 0 && AfterIconsOrBar()) Space(first);
                    items.push_back(PlateItem{.kind = ItemKind::Text, .text = pending.substr(first, last - first + 1), .name = pendingName});
                    if (last + 1 < pending.size() && iconFollows) Space(pending.size() - last - 1);
                }
                pending.clear();
                pendingName = false;
            }

            void Icons(std::vector<IconDraw> v, bool badges)
            {
                if (v.empty()) return Empty();
                trimNext = false;
                Flush(true);
                if (AfterIcons() && badgeRun == badges)
                    items.back().icons.insert(items.back().icons.end(), v.begin(), v.end());
                else
                    items.push_back(PlateItem{.kind = ItemKind::Icons, .icons = std::move(v)});
                badgeRun = badges;
            }

            void Bar(float fill, uint32_t color)
            {
                trimNext = false;
                Flush(true);
                items.push_back(PlateItem{.kind = ItemKind::Bar, .fill = fill, .barColor = color});
            }

            void Finish() { Flush(false); }
        };
    }

    namespace
    {
        // A forced icon is on every plate of theirs, whatever the design shows: where the design did not draw it, at
        // the end of the icons before their name, or before it a space apart, else at the start of the first line,
        // else on a line of its own in the bottom line's look.
        void PutForcedIcon(ComposedPlate& plate, Tag tag, const LineLook& bottomLook)
        {
            PlateItem icon{.kind = ItemKind::Icons, .icons = {IconDraw{.icon = *TagIcon(tag)}}};
            const PlateItem gap{.kind = ItemKind::Space, .spaces = 1};
            for (ComposedLine& line : plate.lines)
                if (const auto name = std::ranges::find_if(line.items, [](const PlateItem& item) { return item.name; });
                    name != line.items.end())
                {
                    auto before = name;
                    if (before != line.items.begin() && std::prev(before)->kind == ItemKind::Space) --before;
                    if (before != line.items.begin() && std::prev(before)->kind == ItemKind::Icons)
                        std::prev(before)->icons.push_back(icon.icons.front());
                    else
                        line.items.insert(line.items.insert(name, gap), icon);
                    return;
                }
            if (!plate.lines.empty())
            {
                std::vector<PlateItem>& first = plate.lines.front().items;
                if (first.front().kind == ItemKind::Text) first.insert(first.begin(), gap);
                first.insert(first.begin(), icon);
                return;
            }
            plate.lines.push_back(ComposedLine{kBottomLine, {std::move(icon)}, bottomLook});
        }
    }

    namespace
    {
        // A forced icon's player has a plate whatever their row says, so the icon always shows. A Vanilla row keeps
        // the game's name, as the game draws its own R0 and GM icon in it.
        PlateMode PlateModeOf(const ActorInfo& info, const Settings& s)
        {
            const PlateMode row = s.Kind(PlateKindOf(info.state)).rows[RowOf(info.state)].plate;
            return ForcedTag(info) && row != PlateMode::Vanilla ? PlateMode::Shown : row;
        }
    }

    namespace
    {
        // Gives bars out of their lines a line each: where the ornament is set to go when they take its place, whether or
        // not it would show there (a bar can leave one of its two lines empty), and else under the plate's last line.
        void PlaceBars(ComposedPlate& plate, const std::vector<PlateItem>& bars, const PlateBarSettings& settings, const LineLook& bottomLook)
        {
            auto at = plate.lines.end();
            if (settings.place == PlateBarPlace::Ornament)
            {
                const auto from = [&](int source) { return std::ranges::lower_bound(plate.lines, source, {}, &ComposedLine::source); };
                if (plate.ornament == OrnamentPlace::Top) at = plate.lines.begin();
                if (plate.ornament == OrnamentPlace::AboveMiddle) at = from(kMiddleLine);
                if (plate.ornament == OrnamentPlace::BelowMiddle) at = from(kBottomLine);
                plate.ornament = OrnamentPlace::Disabled;
            }
            ComposedLine line{kBottomLine, {}, bottomLook};
            if (!plate.lines.empty())
            {
                const ComposedLine& beside = at == plate.lines.end() ? plate.lines.back() : *at;
                line.source                = beside.source;
                line.look                  = beside.look;
            }
            line.look.barWidth  = static_cast<float>(settings.width);
            line.look.barHeight = static_cast<float>(settings.height);
            line.look.padding   = static_cast<float>(settings.padding);
            line.look.align     = Align::Center;
            line.look.offset    = 0.0f;
            line.bar            = true;
            for (size_t i = 0; i < bars.size(); ++i)
            {
                line.items   = {bars[i]};
                line.row     = static_cast<int>(i);
                line.lastRow = i + 1 == bars.size();
                at           = std::next(plate.lines.insert(at, line));
            }
        }
    }

    HookAction HookActionFor(const ActorInfo& info, const Settings& s, const PlayerState& player, bool screenshot, bool namesFailed)
    {
        if (screenshot) return HookAction::Hide;
        if (!s.enabled || !s.nameplates) return HookAction::Keep;
        if (HiddenInEvent(s, player)) return HookAction::Hide;
        const HookAction drawn = namesFailed || s.forceVanillaText ? HookAction::Keep : HookAction::Replace;
        const EntityState& state = info.state;
        switch (PlateModeOf(info, s))
        {
        case PlateMode::Vanilla: return HookAction::Keep;
        case PlateMode::Hidden: return HookAction::Hide;
        case PlateMode::WhenTargeted: return Targeted(state.target) ? drawn : HookAction::Hide;
        default: return drawn;
        }
    }

    ComposedPlate ComposePlate(const ActorInfo& info, const PlayerState& player, const Settings& s, uint32_t gameArgb)
    {
        ComposedPlate plate;
        const EntityState& st = info.state;
        if (!s.enabled || !s.nameplates || HiddenInEvent(s, player)) return plate;
        const KindSettings& kind = s.Kind(PlateKindOf(st));
        const PlateMode mode     = PlateModeOf(info, s);
        if (!DrawsPlate(mode)) return plate;
        if (mode == PlateMode::WhenTargeted && !Targeted(st.target)) return plate;
        // An NPC has no life to lose, whatever its health reads.
        const bool dead     = !st.alive && st.kind != EntityKind::Npc;
        const bool deadMob  = dead && st.kind == EntityKind::Mob;
        const auto marked   = [dash = DashChar(OwnPalette(s).separator)](std::string text) {
            std::ranges::replace(text, kDash, dash);
            return text;
        };
        std::optional<MobBadges> badges;
        const uint32_t hpColor          = ResolveColor(kind.bars.hpColor, st, s.palette, gameArgb);
        int statusIcons                 = 0; // the plate's so far, of those its kind limits
        const std::optional<Tag> forced = ForcedTag(info);
        bool forcedDrawn                = false;
        std::vector<PlateItem> bars; // those out of their lines, in the order of their tags
        plate.lines.reserve(kPlateLines);
        for (int i = 0; i < kPlateLines; ++i)
        {
            const LineDesign& style = StyleLine(kind, i);
            if (!LineShows(style.show, st, player.inCombat) || (s.forceVanillaText && i == kBottomLine)) continue;
            LineLook look = LookOf(style, st, s, gameArgb);
            look.barWidth  = static_cast<float>(kind.bars.width);
            look.barHeight = static_cast<float>(kind.bars.height);
            if (deadMob || (player.inCombat && style.glowOffInCombat)) look.glow = 0.0f;
            const std::vector<Atom>& atoms = ParsedLine(PlateKindOf(st), i, kind.lines[i].text);
            const bool named = std::ranges::any_of(atoms, [](const Atom& a) { return std::ranges::find(a.slot, Tag::Name) != a.slot.end(); });
            if (named && kind.grayByHp && HasPlateBars(PlateKindOf(st)) && st.alive)
            {
                const int step = static_cast<int>(std::ceil(static_cast<float>(info.hpPercent) / (kPercent / kGraySteps)));
                look.color     = MixedColor(look.color, kDeadTextArgb, 1.0f - static_cast<float>(step) / kGraySteps);
            }
            if (dead) look.color = kDeadTextArgb;
            // A break ends a row: each row with something in it is a line of the plate in the design line's look.
            const size_t firstRow = plate.lines.size();
            LineBuilder builder;
            const auto endRow = [&] {
                builder.Finish();
                if (!builder.items.empty())
                    plate.lines.push_back(ComposedLine{i, std::move(builder.items), look, static_cast<int>(plate.lines.size() - firstRow)});
                builder = LineBuilder{};
            };
            for (const Atom& atom : atoms)
            {
                if (!atom.slot.empty() && atom.slot.front() == Tag::Break)
                {
                    endRow();
                    continue;
                }
                if (atom.slot.empty())
                {
                    if (!deadMob) builder.Literal(marked(atom.text));
                    continue;
                }
                // A slot is the first of its tags that has something to show, or as one tag with nothing.
                bool drawn = false;
                for (const Tag tag : atom.slot)
                {
                    if (drawn || (deadMob && tag != Tag::Name)) continue;
                    if (IsBarTag(tag))
                    {
                        const std::optional<float> fill = BarFill(tag, info);
                        drawn = fill.has_value();
                        if (!drawn) continue;
                        const uint32_t color = tag == Tag::HpBar ? hpColor : ToArgb(kind.bars.mpColor);
                        if (kind.bars.place == PlateBarPlace::Line)
                        {
                            builder.Bar(*fill, color);
                            continue;
                        }
                        bars.push_back(PlateItem{.kind = ItemKind::Bar, .fill = *fill, .barColor = color});
                        builder.Empty();
                        continue;
                    }
                    if (EntryOf(tag).text)
                    {
                        const std::string text = TagText(tag, info, player);
                        drawn                  = !text.empty();
                        if (drawn) builder.Text(text, tag == Tag::Name);
                        continue;
                    }
                    const bool counted = IsCountedIcon(tag);
                    if (counted && statusIcons >= kind.maxIcons) continue;
                    if (forced == Tag::LinkDead && tag != Tag::LinkDead && (EntryOf(tag).icon || IsStatusTag(tag))) continue;
                    std::vector<IconDraw> icons = TagIcons(tag, info, player, s, badges);
                    drawn                       = !icons.empty();
                    if (drawn && counted) ++statusIcons;
                    forcedDrawn = forcedDrawn || (drawn && tag == forced);
                    if (drawn) builder.Icons(std::move(icons), EntryOf(tag).group.has_value());
                }
                if (!drawn && !deadMob) builder.Empty();
            }
            endRow();
            for (size_t row = firstRow; row + 1 < plate.lines.size(); ++row)
                plate.lines[row].lastRow = false;
        }
        // The game draws the name whatever the design's name line shows, with its own R0 in it.
        if (s.forceVanillaText)
        {
            LineLook look = LookOf(StyleLine(kind, kBottomLine), st, s, gameArgb);
            look.color    = gameArgb;
            look.iconSize = 0.0f;
            look.offset   = 0.0f;
            plate.lines.push_back(ComposedLine{kBottomLine, {PlateItem{.kind = ItemKind::GameName}}, look});
        }
        else if (forced && !forcedDrawn)
            PutForcedIcon(plate, *forced, LookOf(StyleLine(kind, kBottomLine), st, s, gameArgb));
        plate.ornament      = kind.ornament.place;
        plate.ornamentColor = ResolveColor(kind.ornament.color, st, s.palette, gameArgb);
        if (!bars.empty()) PlaceBars(plate, bars, kind.bars, LookOf(StyleLine(kind, kBottomLine), st, s, gameArgb));
        return plate;
    }

    OrnamentAt OrnamentLineOf(const ComposedPlate& plate)
    {
        const int count = static_cast<int>(plate.lines.size());
        const auto at   = [&](int source) {
            for (int i = 0; i < count; ++i)
                if (plate.lines[static_cast<size_t>(i)].source == source) return i;
            return kNoOrnament;
        };
        // Between two lines it goes over the lower of them, and only while the upper shows too.
        const auto between = [&](int upper, int lower) {
            return at(upper) != kNoOrnament && at(lower) != kNoOrnament ? OrnamentAt{at(lower), false} : OrnamentAt{};
        };
        if (count == 0) return {};
        switch (plate.ornament)
        {
        case OrnamentPlace::Disabled: break;
        case OrnamentPlace::Top: return {0, false};
        case OrnamentPlace::AboveMiddle: return between(kTopLine, kMiddleLine);
        case OrnamentPlace::BelowMiddle: return between(kMiddleLine, kBottomLine);
        case OrnamentPlace::Bottom: return {count - 1, true};
        }
        return {};
    }

    namespace
    {
        // The items gone takes, in the plate's order, with the gaps that set them apart and the lines left empty.
        template <typename Gone>
        void DropItems(ComposedPlate& plate, Gone gone)
        {
            for (ComposedLine& line : plate.lines)
            {
                std::vector<PlateItem>& items = line.items;
                size_t kept                   = 0;
                for (size_t i = 0; i < items.size(); ++i)
                {
                    // A gap sets two items apart: at a line's start, or after another gap, it has nothing to.
                    const bool loose = items[i].kind == ItemKind::Space && (kept == 0 || items[kept - 1].kind == ItemKind::Space);
                    if (gone(items[i]) || loose) continue;
                    if (kept != i) items[kept] = std::move(items[i]);
                    ++kept;
                }
                if (kept > 0 && items[kept - 1].kind == ItemKind::Space) --kept;
                items.resize(kept);
            }
            std::erase_if(plate.lines, [](const ComposedLine& line) { return line.items.empty(); });
        }
    }

    void DropIcons(ComposedPlate& plate)
    {
        DropItems(plate, [](const PlateItem& item) { return item.kind == ItemKind::Icons; });
    }

    void DropBars(ComposedPlate& plate)
    {
        DropItems(plate, [](const PlateItem& item) { return item.kind == ItemKind::Bar; });
    }

    void DropTexts(ComposedPlate& plate, std::span<const uint8_t> leftOut)
    {
        size_t text = 0;
        DropItems(plate, [&](const PlateItem& item) { return item.kind == ItemKind::Text && leftOut[text++] != 0; });
    }

    LineLook TimerLook(const Settings& s)
    {
        LineLook look = LookOf(LineDesign{}, EntityState{}, s, kWhite);
        look.textSize = BasePixels(s, s.timerPercent);
        look.glow     = 0.0f;
        return look;
    }

    void JoinTexts(const ComposedLine& line, std::string& text)
    {
        text.clear();
        for (const PlateItem& item : line.items)
        {
            if (item.kind != ItemKind::Text) continue;
            if (!text.empty()) text += kSpace;
            text += item.text;
        }
        text = WithDashes(std::move(text));
    }
}
