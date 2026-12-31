#include "bar_widgets.h"

#include "argb.h"
#include "bar_fishing.h"
#include "bar_game_help.h"
#include "bar_job.h"
#include "bar_look.h"
#include "markup.h"
#include "memo.h"
#include "bar_server_time.h"
#include "npcdata.h"
#include "ph_timers.h"
#include "titles.h"
#include "treasure_hunter.h"
#include "vanadiel.h"
#include "world_info.h"
#include "zones.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <span>
#include <sstream>
#include <string_view>
#include <tuple>
#include <utility>

namespace headsup
{
    namespace
    {
        const char* const kContainerNames[kContainerCount] = {"Inventory", "Mog Safe", "Storage", "Temporary",
            "Mog Locker", "Mog Satchel", "Mog Sack", "Mog Case", "Mog Wardrobe", "Mog Safe 2", "Mog Wardrobe 2",
            "Mog Wardrobe 3", "Mog Wardrobe 4", "Mog Wardrobe 5", "Mog Wardrobe 6", "Mog Wardrobe 7", "Mog Wardrobe 8"};
        constexpr const char* kItemsMenu = "Items";
        constexpr std::string_view kMogWord = "Mog "; // the start of most bags' names, which the panel leaves out
        constexpr const char* kAnonymousJobs = "? ? ?"; // as the game writes an anonymous player's
        // The Mog House's own short captions for some of them, as the game's strip titles their lists.
        struct ShortCaption
        {
            const char* caption;
            int container;
        };
        constexpr ShortCaption kShortCaptions[] = {{"Locker", 4}, {"Satchel", 5}, {"M.Ward.", 8}, {"M.Ward. 2", 10}, {"M.Ward. 3", 11},
            {"M.Ward. 4", 12}, {"M.Ward. 5", 13}, {"M.Ward. 6", 14}, {"M.Ward. 7", 15}, {"M.Ward. 8", 16}};
        constexpr uint32_t kElementColors[kElementCount] = {0xFFFF8A3C, 0xFF8FD8FF, kBarGreen, 0xFFD8B25A, 0xFFC58CFF,
            0xFF5B9DFF, 0xFFFFFFFF, 0xFF9A8AA8};
        constexpr int kDamageColumns = 4, kElementColumns = 4, kStatusColumns = 5, kStatColumns = 4, kBagColumns = 2;
        constexpr int kListColumns = 3; // TP moves and spells
        constexpr const char* kStatNames[kStatCount] = {"STR", "DEX", "VIT", "AGI", "INT", "MND", "CHR", "MEva"};
        constexpr const char* kCombatNames[kCombatCount] = {"HP", "MP", "ATT", "DEF", "EVA", "ACC"};
        constexpr const char* kDamageKindNames[kDamageKindCount] = {"Physical", "Magic", "Ranged", "Breath"};
        constexpr std::pair<MobTrait, const char*> kTraitNames[] = {{kTraitRegen, "Regen"}, {kTraitRefresh, "Refresh"},
            {kTraitRegain, "Regain"}, {kTraitShadows, "Shadows"}, {kTraitCounter, "Counter"}};
        constexpr int kWholeAbsorb = 100; // percent
        constexpr int kForecastDays = 5;
        constexpr size_t kForecastWeathers = 3; // a day's weathers to a line, the rest on lines under them
        constexpr int kWorldGuildColumns   = 3; // a shop open or closed, when that changes, and who and where
        // A shop's two lines in World Info's Guilds card, and as many shops as the turn-ins beside them are tall: their
        // 8 ranks and their header.
        constexpr size_t kShopLines = 2, kShopsShown = (kExpert - kNovice + 2) / kShopLines;
        // Today's turn-ins' reset turns amber under this long away, and red under the second.
        constexpr double kResetSoonSeconds = 2 * kSecondsPerHour, kResetNearSeconds = kSecondsPerHour;
        constexpr int kZoneRollColumns     = 3; // a zone, and when it gets the element today and tomorrow
        constexpr int kTurnInColumns       = 6; // a rank, its item and its points, its high quality's, and the most a day
        constexpr int kSupplyColumns       = 2; // a region's name, and its supply run's flag and word
        constexpr uint16_t kGilItem  = 0xFFFF;
        constexpr const char* kNoMapSquare = "(?-?)"; // the game's <pos> in a zone without a map
        constexpr const char* kHolderTip = "Controls the region now";
        constexpr const char* kLeaderTip = "Leads for the next tally";

        Span Percent(int percent)
        {
            return Text(PercentText(percent), percent > 0 ? Tone::Weak : percent < 0 ? Tone::Resist : Tone::Neutral);
        }

        Span Ranked(std::string text, int rank)
        {
            return Text(std::move(text), rank < 0 ? Tone::Weak : rank > 0 ? Tone::Resist : Tone::Neutral);
        }

        // The zone's weather from fromMs, starting then, to toMs. The data gives zone 0, the unknown one, a pool of its
        // own, so only a known zone has weather.
        std::vector<TimedWeather> WeatherOf(const BarState& state, int64_t fromMs, int64_t toMs)
        {
            const ZoneRecord* zone = KnownZone(state.zone);
            return zone != nullptr ? WeatherBetween(*zone, fromMs, toMs) : std::vector<TimedWeather>{};
        }

        // The zone's weather from now to the end of tomorrow.
        std::vector<TimedWeather> WeatherAhead(const BarState& state, const VanaTime& t)
        {
            return WeatherOf(state, state.unixMs, DayStartMs(t.day + 2));
        }

        bool IsMob(const ActorInfo* target)
        {
            return target != nullptr && target->kind == EntityKind::Mob && target->mob != nullptr;
        }

        // An NPC target's record; nullptr for anything else, or an NPC the data has nothing to show of.
        const NpcRecord* NpcOf(const ActorInfo* target)
        {
            return target != nullptr && target->kind == EntityKind::Npc ? NpcById(target->serverId) : nullptr;
        }

        // "WAR 75 / NIN 37", or the game's "? ? ?" for an anonymous player, whose jobs come as 0.
        std::string CheckedJobs(const InspectGeneral& g)
        {
            return g.mainJob == 0 ? kAnonymousJobs : JobsText(g.mainJob, g.mainLevel, g.subJob, g.subLevel);
        }

        // The tracker fills a mob's level only while it lives; a dead target has none, but its record still names
        // its aggro or passive icon.
        bool HasLevel(const ActorInfo& target) { return target.level.text[0] != '\0'; }

        // Every icon of its nature: aggro first, then linking and how it detects.
        std::vector<Icon> MobIcons(const ActorInfo& target)
        {
            const IconSet icons = IconsFor(target.mob, kAllDetection);
            return std::vector<Icon>(icons.icons, icons.icons + icons.count);
        }

        std::optional<Icon> MobIcon(const ActorInfo& target)
        {
            const std::vector<Icon> icons = MobIcons(target);
            return icons.empty() ? std::nullopt : std::optional<Icon>(icons.front());
        }

        uint32_t NameColor(const ActorInfo& target, const Settings& settings) { return RowColor(target.state, settings); }

        // Which of the Target widget's Visibility a target is: a pet as a pet, whatever its entity is.
        TargetShow TargetShowOf(const ActorInfo* target)
        {
            if (target == nullptr) return TargetShow::NoTarget;
            switch (PlateKindOf(target->state))
            {
            case PlateKind::Mobs: return TargetShow::Mobs;
            case PlateKind::Pets: return TargetShow::Pets;
            case PlateKind::Npcs: return TargetShow::NpcsObjects;
            case PlateKind::Self:
            case PlateKind::Players: break;
            }
            return TargetShow::Players;
        }

        uint32_t ShadeColor(const ActorInfo& target, const Settings& settings)
        {
            return ToArgb(settings.palette.toughness[static_cast<int>(target.level.shade)]);
        }

        // "15y": a sense's range in yalms.
        std::string Yalms(int yalms) { return std::to_string(yalms) + "y"; }

        // The nameplate's icons as words, so the popup and the plates say the same, sight and sound with how far
        // they reach, then NM and whether a beastmaster can charm it.
        PopupRow Tags(const MobRecord& mob)
        {
            const IconSet icons = IconsFor(&mob, kAllDetection);
            const MobInfo& info = InfoOf(mob);
            PopupRow row{RowKind::Tags, 0, {}};
            for (int i = 0; i < icons.count; ++i)
            {
                const Icon icon = icons.icons[i];
                if (DetectionOf(icon) == DetectionIcon::Aggro) continue; // the icon before the popup's title says it
                std::string tag = IconTag(icon);
                if (icon == Icon::Sight || icon == Icon::TrueSight) tag += " " + Yalms(info.sight);
                if (icon == Icon::Sound) tag += " " + Yalms(info.sound);
                row.cells.push_back(Cell(Text(std::move(tag), Tone::Tag), icon));
            }
            if (mob.flags & kMobNotorious) row.cells.push_back(Cell(Text("NM", Tone::Tag)));
            if (mob.flags & kMobCharmable) row.cells.push_back(Cell(Text("Charmable", Tone::Tag)));
            return row;
        }

        // What it does by itself, and what its melee hits add.
        PopupRow Traits(const MobRecord& mob)
        {
            const MobInfo& info = InfoOf(mob);
            PopupRow row{RowKind::Tags, 0, {}};
            for (const auto& [trait, name] : kTraitNames)
                if (info.traits & trait) row.cells.push_back(Cell(Text(name, Tone::Tag)));
            if (*info.addEffect != '\0')
                row.cells.push_back(Cell(Text(std::string_view(info.addEffect) == kUnknownAddEffect
                                                  ? std::string("Additional Effect")
                                                  : std::string("Additional Effect: ") + info.addEffect,
                    Tone::Tag)));
            return row;
        }

        // "THF/BLM", or "WAR" for WAR/WAR; nothing for a mob without a job.
        std::string MobJobs(const MobInfo& info)
        {
            const std::string main = JobName(info.mainJob), sub = JobName(info.subJob);
            return main.empty() ? std::string() : sub.empty() || sub == main ? main : main + "/" + sub;
        }

        // A stat as two cells of a grid: its name against the right of its column, its number against the left of
        // the next.
        void AddNumbered(PopupRow& row, const char* name, int64_t value)
        {
            PopupCell said = Cell(Text(name, Tone::Dim));
            said.align     = Align::Right;
            row.cells.push_back(std::move(said));
            row.cells.push_back(Cell(Text(std::to_string(value))));
        }

        // A grid of names, kListColumns a line; none when there are no names.
        std::optional<PopupSection> NameList(CardKind card, std::string heading, const std::vector<std::string>& names)
        {
            if (names.empty()) return std::nullopt;
            PopupRow grid = Grid(kListColumns, names.size());
            for (const std::string& name : names)
                grid.cells.push_back(Cell(Text(name)));
            return Section(card, std::move(heading), ListOf(std::move(grid)));
        }

        // Its TP moves, those a blue mage can learn in the blue magic color, and the ones you have learned starred or
        // plain as the settings say.
        std::optional<PopupSection> TpMoves(const MobRecord& mob, const BarState& state, const Settings& settings)
        {
            const std::span<const MobSkill> skills = SkillsOf(mob);
            if (skills.empty()) return std::nullopt;
            PopupRow grid = Grid(kListColumns, skills.size());
            for (const MobSkill& skill : skills)
            {
                const bool blue    = settings.blueMagic && skill.blueSpell != 0;
                const bool learned = blue && state.knowsSpell != nullptr && state.knowsSpell(skill.blueSpell);
                if (!blue || (learned && settings.blueMagicLearned == BlueLearned::Plain))
                {
                    grid.cells.push_back(Cell(Text(skill.name)));
                    continue;
                }
                PopupCell cell = Cell(Colored(skill.name, ToArgb(settings.blueMagicColor)));
                cell.star      = learned;
                grid.cells.push_back(std::move(cell));
            }
            return Section(CardKind::TargetMoves, "TP Moves", ListOf(std::move(grid)));
        }

        // The spells it casts at a level: each whose levels hold it, by the game's name.
        std::vector<std::string> SpellsAt(const MobRecord& mob, int level, const BarState& state)
        {
            std::vector<std::string> names;
            if (state.spellName == nullptr) return names;
            for (const MobSpell& spell : SpellsOf(mob))
            {
                const char* name = level >= spell.minLevel && level <= spell.maxLevel ? state.spellName(spell.spell) : nullptr;
                if (name != nullptr && *name != '\0') names.emplace_back(name);
            }
            return names;
        }

        // "20:00"
        std::string Hour(int hour) { return Printed("%02d:00", hour); }

        constexpr double kPerTenThousandPerPercent = 100.0;
        constexpr int kChancePlaces = 2; // the table has 0.35% and 2.25%

        // "24%", "0.5%", "3.33%".
        std::string ChanceText(double perTenThousand)
        {
            std::string text = Decimal(perTenThousand / kPerTenThousandPerPercent, kChancePlaces);
            text.erase(text.find_last_not_of('0') + 1);
            if (text.back() == '.') text.pop_back();
            return text + "%";
        }

        // A drop's chance as the Drops card shows it: its own, with its chance at the Treasure Hunter known for the mob
        // (or at each level) beside it or in its place, wherever that differs.
        std::vector<Span> DropChance(const auto& at, int th, const Settings& settings)
        {
            const double own = at(0);
            switch (settings.dropRatesTh)
            {
            case DropRatesTh::Beside:
                if (at(th) == own) break;
                return ListOf(Text(ChanceText(own)), Text(" (" + ChanceText(at(th)) + ")", Tone::Dim));
            case DropRatesTh::Replace:
                if (at(th) == own) break;
                return ListOf(Text(ChanceText(at(th)), Tone::Weak), Text(" (TH" + std::to_string(th) + ")", Tone::Dim));
            case DropRatesTh::AllLevels:
            {
                const int levels = kThLevelsListed[static_cast<int>(settings.thLevelsListed)];
                if (at(levels) == own) break;
                std::string listed;
                for (int level = 1; level <= levels; ++level)
                    listed += (level > 1 ? ", " : "") + ChanceText(at(level));
                return ListOf(Text(ChanceText(own)), Text(" (" + listed + ")", Tone::Dim));
            }
            }
            return ListOf(Text(ChanceText(own)));
        }

        // What a mob drops at the Treasure Hunter known for it, and what can be stolen or despoiled from it: each by
        // the game's name, without the entries a group picks for nothing.
        std::vector<PopupSection> Loot(const MobRecord& mob, const BarState& state, const Settings& settings)
        {
            const int th              = state.treasureHunter;
            const std::string heading = th > 0 ? "Drops (TH " + std::to_string(th) + ")" : "Drops";
            PopupSection drops = Section(CardKind::TargetDrops, heading), steal = Section(CardKind::TargetSteal, "Steal"),
                         despoil = Section(CardKind::TargetDespoil, "Despoil");
            for (const MobDrop& d : DropsOf(mob))
            {
                const char* name = state.itemName != nullptr ? state.itemName(d.item) : nullptr;
                if (d.item == 0 || name == nullptr || *name == '\0') continue;
                switch (d.kind)
                {
                case DropKind::Drop:
                {
                    const auto at = [&](int level) -> double {
                        if (d.group == 0) return DropRateAt(d.rate, level);
                        const MobDropGroup& g = DropGroupOf(mob, d.group);
                        return g.weight > 0 ? static_cast<double>(DropRateAt(g.rate, level)) * d.rate / g.weight : 0.0;
                    };
                    if (at(th) > 0.0)
                    {
                        PopupRow row = Labeled(name, Text(""));
                        row.cells.back().text = DropChance(at, th, settings);
                        drops.rows.push_back(std::move(row));
                    }
                    break;
                }
                case DropKind::Steal: steal.rows.push_back(LineOf(name)); break;
                case DropKind::Despoil: despoil.rows.push_back(LineOf(name)); break;
                }
            }
            std::vector<PopupSection> loot;
            for (PopupSection* s : {&drops, &steal, &despoil})
                if (!s->rows.empty()) loot.push_back(std::move(*s));
            return loot;
        }

        PopupSection Spawn(const MobRecord& mob, const BarState& state, const Settings& settings)
        {
            PopupSection spawn = Section(CardKind::TargetSpawn, "Spawn");
            const MobInfo& info = InfoOf(mob);
            spawn.rows.push_back(LineOf(mob.respawn > 0 ? "Respawn " + Countdown(mob.respawn) : "No Respawn Timer"));
            if (info.windowStart != kNoWindow)
                spawn.rows.push_back(LineOf("Spawns " + Hour(info.windowStart) + " to " + Hour(info.windowEnd)));
            if (info.lotteryChance > 0)
            {
                spawn.rows.push_back(LineOf(std::to_string(info.lotteryChance) + "% pop chance"));
                if (info.lotteryCooldown > 0)
                    spawn.rows.push_back(LineOf(Countdown(info.lotteryCooldown) + " cooldown after its kill"));
            }
            if (mob.placeholderOf != 0)
            {
                const MobRecord* nm = MobById(mob.placeholderOf);
                const int chance    = nm != nullptr ? InfoOf(*nm).lotteryChance : 0;
                spawn.rows.push_back(LineOf(std::string("Placeholder for ") + (nm != nullptr ? nm->name : "an NM") +
                    (chance > 0 ? " (" + std::to_string(chance) + "%)" : "")));
            }
            if (state.targetPhSeconds)
            {
                const double left = *state.targetPhSeconds;
                spawn.rows.push_back(LineOf(left > 0.0 ? "Back in " + Countdown(left) : "Due Now", Tone::Weak));
            }
            if (mob.placeholders > 0)
                spawn.rows.push_back(LineOf(std::to_string(mob.placeholders) +
                    (mob.placeholders == 1 ? " placeholder" : " placeholders") + " in this zone"));
            if (CanTrack(mob))
            {
                const bool tracked = TracksKind(settings.respawnTracked, mob);
                PopupCell track    = Cell(Text("Track Respawn"), tracked ? Icon::Star : Icon::StarEmpty);
                track.tint         = tracked ? Colored("", kStarColor) : Text("", Tone::Dim);
                track.press        = kTrackRespawnPress + std::to_string(mob.id);
                spawn.rows.push_back(Line(std::move(track)));
            }
            else if (mob.placeholderOf == 0 && mob.placeholders == 0)
                spawn.rows.push_back(LineOf("Not an NM Placeholder", Tone::Dim));
            return spawn;
        }

        // Items by the game's names, gil as "Gil", without those it has no name for.
        std::vector<std::string> ItemNames(std::span<const uint16_t> items, const BarState& state)
        {
            std::vector<std::string> names;
            for (const uint16_t item : items)
            {
                const char* name = item == kGilItem              ? "Gil"
                                   : state.itemName != nullptr ? state.itemName(item)
                                                               : nullptr;
                if (name != nullptr && *name != '\0') names.emplace_back(name);
            }
            return names;
        }

        // The mobs it pops by Phoenix's names, each once.
        std::vector<std::string> MobNames(std::span<const uint32_t> mobs)
        {
            std::vector<std::string> names;
            for (const uint32_t id : mobs)
            {
                const MobRecord* mob = MobById(id);
                if (mob != nullptr && std::ranges::find(names, mob->name) == names.end()) names.emplace_back(mob->name);
            }
            return names;
        }

        std::vector<std::string> KeyItemNames(std::span<const uint16_t> keyItems)
        {
            std::vector<std::string> names;
            for (const uint16_t keyItem : keyItems)
                if (const char* name = KeyItemNameOf(keyItem)) names.emplace_back(name);
            return names;
        }

        constexpr size_t kNpcTextChars = 44; // a message's line in the popup
        // Before what an act leads to; a font without the arrow draws Montserrat's (IsFallbackFont).
        constexpr const char* kResult = "\xE2\x86\x92 ";

        std::string JoinedNames(const std::vector<std::string>& names)
        {
            std::string text;
            for (const std::string& name : names)
                text += (text.empty() ? "" : ", ") + name;
            return text;
        }

        // A message's words with its parameters in their <item>, <keyitem> and <number>, in order; other marks stay.
        std::string SayWords(const NpcSay& say, const BarState& state)
        {
            const char* words = WordsOf(say);
            if (words == nullptr) return {};
            const std::span<const uint32_t> params = ParamsOf(say);
            size_t next = 0;
            std::string out;
            for (std::string_view rest = words; !rest.empty();)
            {
                const size_t open  = rest.find('<');
                const size_t close = open == std::string_view::npos ? open : rest.find('>', open);
                if (close == std::string_view::npos)
                {
                    out += rest;
                    break;
                }
                out += rest.substr(0, open);
                const std::string_view tag = rest.substr(open + 1, close - open - 1);
                std::string filled(rest.substr(open, close - open + 1));
                if ((tag == "item" || tag == "keyitem" || tag == "number") && next < params.size())
                {
                    const uint32_t value = params[next++];
                    const char* name     = tag == "number"   ? nullptr
                                           : tag == "keyitem" ? KeyItemNameOf(static_cast<uint16_t>(value))
                                           : state.itemName != nullptr ? state.itemName(static_cast<uint16_t>(value))
                                                                       : nullptr;
                    if (tag == "number") filled = std::to_string(value);
                    else if (name != nullptr && *name != '\0') filled = name;
                }
                out += filled;
                rest = rest.substr(close + 1);
            }
            return out;
        }

        // "22:00", or "22:00-03:59" for a run of hours.
        std::string HourRange(int from, int to) { return from == to ? Hour(from) : Hour(from) + "-" + Printed("%02d:59", to); }

        // An act's conditions in words, its quest and step first: "In A Chocobos Tale, step 4, after its NM falls".
        std::string WhenWords(const NpcAct& act, bool capital = true)
        {
            std::vector<std::string> first, rest;
            for (const NpcWhenEntry& when : WhenOf(act))
            {
                const auto keyItem = [&] {
                    const char* name = KeyItemNameOf(when.a);
                    return std::string(name != nullptr ? name : "a key item");
                };
                switch (when.kind)
                {
                case kWhenHour: rest.push_back("at " + HourRange(when.a, when.b)); break;
                case kWhenWeather:
                    if (const std::optional<Weather> weather = WeatherFromId(when.a))
                        rest.push_back(std::string("in ") + WeatherName(*weather));
                    break;
                case kWhenJob: rest.push_back(std::string("as ") + JobName(static_cast<uint8_t>(when.a))); break;
                case kWhenDay: rest.push_back(std::string("on ") + WeekdayName(when.a)); break;
                case kWhenNation:
                    rest.push_back(std::string("for ") + NationName(static_cast<Nation>(when.a + 1)) + "'s citizens");
                    break;
                case kWhenKeyItem: rest.push_back("holding " + keyItem()); break;
                case kWhenNoKeyItem: rest.push_back("without " + keyItem()); break;
                case kWhenKeyItems: rest.push_back("holding its key items"); break;
                case kWhenQuest: rest.push_back("during its quest"); break;
                case kWhenLink:
                    if (const NpcLink* link = LinkAt(when.a)) first.insert(first.begin(), std::string("in ") + link->name);
                    break;
                case kWhenStep: first.push_back("step " + std::to_string(when.a)); break;
                case kWhenPrimed: rest.push_back("once readied"); break;
                case kWhenNmKilled: rest.push_back("after its NM falls"); break;
                case kWhenRoll: rest.push_back("on a lucky roll"); break;
                case kWhenMob: rest.push_back(std::string("when ") + when.name + " dies"); break;
                case kWhenZoneStart: rest.push_back("as the zone starts"); break;
                default: break;
                }
            }
            first.insert(first.end(), rest.begin(), rest.end());
            std::string text = JoinedNames(first);
            if (capital && !text.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
            return text;
        }

        // An act's rows: its conditions, dim, what it says, then what follows it.
        void AddActRows(PopupSection& section, const NpcAct& act, const BarState& state)
        {
            if (const std::string when = WhenWords(act); !when.empty()) section.rows.push_back(LineOf(when, Tone::Dim));
            for (const NpcSay& say : SaysOf(act))
                for (const std::string& line : WrapWords(SayWords(say, state), kNpcTextChars))
                    section.rows.push_back(LineOf(line));
            if (const std::vector<std::string> pops = MobNames(PopsOf(act)); !pops.empty())
                section.rows.push_back(LineOf(kResult + std::string("Pops ") + JoinedNames(pops)));
            if (const std::vector<std::string> gives = ItemNames(GivesOf(act), state); !gives.empty())
                section.rows.push_back(LineOf(kResult + std::string("Gives ") + JoinedNames(gives)));
            if (const std::vector<std::string> keyItems = KeyItemNames(KeyItemsOf(act)); !keyItems.empty())
                section.rows.push_back(LineOf(kResult + std::string("Gives key item ") + JoinedNames(keyItems)));
            if (act.event) section.rows.push_back(LineOf(kResult + std::string("A cutscene"), Tone::Dim));
        }

        // What clicking it does, and what each trade the probe found does, its items first; none when the probe saw
        // nothing. A trade the probe found takes the place of the plain list of what its scripts check for.
        bool AddActs(std::vector<PopupSection>& sections, const NpcRecord& npc, const BarState& state)
        {
            PopupSection click = Section(CardKind::TargetClick, "Click"), trade = Section(CardKind::TargetTrade, "Trade");
            for (const NpcAct& act : ActsOf(npc))
            {
                if (act.kind == kActClick) AddActRows(click, act, state);
                if (act.kind != kActTrade) continue;
                std::vector<std::string> items;
                for (const NpcActItem& entry : ItemsOf(act))
                {
                    const std::vector<std::string> named = ItemNames(std::span<const uint16_t>(&entry.item, 1), state);
                    const std::string name = named.empty() ? "an item" : named.front();
                    items.push_back(entry.qty > 1 ? std::to_string(entry.qty) + " x " + name : name);
                }
                std::string line;
                for (const std::string& item : items)
                    line += (line.empty() ? "" : " + ") + item;
                trade.rows.push_back(LineOf(line));
                AddActRows(trade, act, state);
            }
            if (!click.rows.empty()) sections.push_back(std::move(click));
            const bool traded = !trade.rows.empty();
            if (traded) sections.push_back(std::move(trade));
            return traded;
        }

        // When its zone shows and hides it: "Appears at 22:00, gone at 07:00"; empty for a ??? always there.
        std::string AppearsWords(const NpcRecord& npc)
        {
            std::vector<std::string> shows, hides;
            for (const NpcAct& act : ActsOf(npc))
            {
                const auto when = WhenOf(act);
                if (when.size() == 1 && when[0].kind == kWhenZoneStart) continue;
                if (act.kind == kActShows) shows.push_back(WhenWords(act, false));
                if (act.kind == kActHides) hides.push_back("gone " + WhenWords(act, false));
            }
            if (shows.empty()) return {};
            shows.insert(shows.end(), hides.begin(), hides.end());
            return "Appears " + JoinedNames(shows);
        }

        // The dim note under a list when an NPC's scripts do more of it than the data could read.
        PopupRow UnreadNote(bool listed)
        {
            return LineOf(listed ? "And more its script works out" : "Worked out by its script", Tone::Dim);
        }

        // A name a line, and a dim note when its scripts do more of it than the data could read; none when there is
        // neither.
        void AddListing(std::vector<PopupSection>& sections, CardKind card, std::string heading,
            const std::vector<std::string>& names, bool unread = false)
        {
            if (names.empty() && !unread) return;
            PopupSection section = Section(card, std::move(heading));
            for (const std::string& name : names)
                section.rows.push_back(LineOf(name));
            if (unread) section.rows.push_back(UnreadNote(!names.empty()));
            sections.push_back(std::move(section));
        }

        // What a shop always stocks, then what a nation's shop holds back until the nation places well in conquest,
        // under the place it needs (NpcStockItem's ranks).
        constexpr std::pair<uint8_t, const char*> kStockPlaces[] = {
            {2, "When its nation is 1st or 2nd in conquest"}, {1, "When its nation is 1st in conquest, to its citizens"}};

        void AddShop(std::vector<PopupSection>& sections, const NpcRecord& npc, const BarState& state)
        {
            const NpcShop* shop  = ShopOf(npc);
            const bool unread    = (npc.unread & kNpcUnreadShop) != 0;
            PopupSection section = Section(CardKind::TargetShop, "Shop");
            const auto add = [&](uint8_t place, const char* note) {
                bool first = true;
                for (const NpcStockItem& entry : shop != nullptr ? StockOf(*shop) : std::span<const NpcStockItem>())
                {
                    const uint8_t at  = entry.rank == 1 || entry.rank == 2 ? entry.rank : 0;
                    const char* name = state.itemName != nullptr ? state.itemName(entry.item) : nullptr;
                    if (at != place || name == nullptr || *name == '\0') continue;
                    if (first && note != nullptr) section.rows.push_back(LineOf(note, Tone::Dim));
                    first = false;
                    // The name in the normal tone: the dim lines naming a place are the headings among them.
                    section.rows.push_back(Labeled(Text(name), Text(Grouped(entry.price) + " gil")));
                }
            };
            add(0, nullptr);
            for (const auto& [place, note] : kStockPlaces)
                add(place, note);
            if (section.rows.empty() && !unread) return;
            if (!section.rows.empty() && shop->fame)
                section.rows.push_back(LineOf("Prices before fame, which moves them up to 10% either way", Tone::Dim));
            if (unread) section.rows.push_back(UnreadNote(!section.rows.empty()));
            sections.push_back(std::move(section));
        }

        // Its quests (hidden ones too), missions and battlefields, each by name, a quest's and mission's log after it.
        void AddLinks(std::vector<PopupSection>& sections, const NpcRecord& npc)
        {
            PopupSection quests = Section(CardKind::TargetQuests, "Quests"),
                         missions = Section(CardKind::TargetMissions, "Missions"),
                         battlefields = Section(CardKind::TargetBattlefields, "Battlefields");
            for (const NpcLink* link : LinksOf(npc))
            {
                const char* log = LogNameOf(*link);
                switch (link->kind)
                {
                case kLinkQuest:
                case kLinkHidden:
                    quests.rows.push_back(Labeled(Text(link->name), Text(log != nullptr ? log : "Hidden", Tone::Dim)));
                    break;
                case kLinkMission:
                    missions.rows.push_back(Labeled(Text(link->name), Text(log != nullptr ? log : "", Tone::Dim)));
                    break;
                default: battlefields.rows.push_back(LineOf(link->name)); break;
                }
            }
            for (PopupSection* s : {&quests, &missions, &battlefields})
                if (!s->rows.empty()) sections.push_back(std::move(*s));
        }

        // What it is for, its shop, what it takes in trade and what that pops, what it gives, the key items it gives
        // and checks for, and its quests, missions and battlefields.
        std::vector<PopupSection> NpcSections(const ActorInfo& target, const NpcRecord& npc, const BarState& state)
        {
            std::vector<PopupSection> sections = ListOf(Section(CardKind::TargetOverview, "",
                ListOf(Line(Cell(Text("ID " + Printed("%03X", target.serverId & kTargetIndexBits), Tone::Dim))))));
            // What it is for, as a mob's tags say what it does.
            PopupRow purposes{RowKind::Tags, 0, {}};
            for (const char* purpose : PurposesOf(npc))
                purposes.cells.push_back(Cell(Text(purpose, Tone::Tag)));
            if (!purposes.cells.empty()) sections[0].rows.push_back(std::move(purposes));
            if (const std::string appears = AppearsWords(npc); !appears.empty()) sections[0].rows.push_back(LineOf(appears));
            AddShop(sections, npc, state);
            if (!AddActs(sections, npc, state))
                AddListing(sections, CardKind::TargetTrade, "Trade", ItemNames(TradesOf(npc), state),
                    (npc.unread & kNpcUnreadTrade) != 0);
            AddListing(sections, CardKind::TargetPops, "Pops", MobNames(PopsOf(npc)), (npc.unread & kNpcUnreadPops) != 0);
            AddListing(sections, CardKind::TargetGives, "Gives", ItemNames(GivesOf(npc), state),
                (npc.unread & kNpcUnreadGives) != 0);
            AddListing(sections, CardKind::TargetKeyItems, "Key Items", KeyItemNames(KeyItemsOf(npc)));
            AddListing(sections, CardKind::TargetChecks, "Checks for", KeyItemNames(NeedsOf(npc)));
            AddLinks(sections, npc);
            return sections;
        }

        constexpr int kStepPlaces = 2;
        // A running figure: whole, or to two places.
        std::string Figure(double value)
        {
            return value == std::floor(value) ? std::to_string(static_cast<int64_t>(value)) : Decimal(value, kStepPlaces);
        }

        std::string SignedPercent(int percent) { return (percent > 0 ? "+" : "") + std::to_string(percent) + "%"; }

        // A kill's EXP step by step, each step shown where it changed the figure; a level known as a range, the figure.
        std::vector<PopupRow> ExpRows(const ExpEstimate& e)
        {
            if (!(e.low == e.high)) return ListOf(Labeled("EXP", Text(KillExpText(e))));
            const ExpSteps& s = e.low;
            const ExpInputs& in = e.in;
            std::vector<PopupRow> rows = ListOf(Labeled("Base EXP", Text(Figure(s.base))),
                Labeled("Level Scale", Text(Figure(s.graded))),
                Labeled("Party Share", Text(Figure(s.shared) + " (" + std::to_string(in.members) + " in range" +
                                            (in.signet ? ", Signet)" : ")"))));
            if (in.mobBonus != 0)
                rows.push_back(Labeled("Mob Bonus", Text(Figure(s.withMob) + " (" + SignedPercent(in.mobBonus) + ")")));
            if (s.capped < s.withMob) rows.push_back(Labeled("Cap", Text(Figure(s.capped))));
            if (s.chained != s.capped)
                rows.push_back(Labeled("Chain", Text(Figure(s.chained) + " (chain " + std::to_string(*in.chain + 1) + ")")));
            if (in.bonus.percent != 0 || in.bonus.unsized || in.bonus.dedicationPower != 0)
            {
                std::string said = in.bonus.percent != 0 || in.bonus.dedicationPower == 0 ? SignedPercent(in.bonus.percent) : "";
                if (in.bonus.dedicationPower != 0)
                    said += (said.empty() ? "" : ", ") + std::string("Dedication ") + SignedPercent(in.bonus.dedicationPower) +
                            (in.bonus.dedicationLeft ? " (" + Grouped(*in.bonus.dedicationLeft) + " left)" : " (cap unknown)");
                if (in.bonus.unsized) said += " and more";
                rows.push_back(Labeled("Bonuses", Text(said)));
            }
            rows.push_back(Labeled("EXP", Text(KillExpText(e))));
            return rows;
        }

        PopupContent TargetPopup(const BarState& state, const Settings& settings)
        {
            PopupContent popup;
            const ActorInfo* target = state.target;
            if (target == nullptr)
            {
                popup.title = ListOf(Text("No Target", Tone::Dim));
                return popup;
            }
            if (!IsMob(target))
            {
                popup.title = ListOf(Text(target->name));
                if (target->kind == EntityKind::Player && state.targetCheck)
                {
                    const PlayerCheck& c = *state.targetCheck;
                    PopupSection rows = Section(CardKind::TargetOverview, "");
                    rows.rows.push_back(Labeled("Jobs", Text(CheckedJobs(c.general))));
                    if (c.general.masterLevel > 0)
                        rows.rows.push_back(Labeled("Master Level", Text(std::to_string(c.general.masterLevel))));
                    if (!c.general.linkshell.empty())
                        rows.rows.push_back(Labeled("Linkshell", Text(c.general.linkshell)));
                    if (const std::string title = TitleName(c.message.title); !title.empty())
                        rows.rows.push_back(Labeled("Title", Text(title)));
                    else if (c.message.title != 0)
                        rows.rows.push_back(Labeled("Title", Text("#" + std::to_string(c.message.title))));
                    rows.rows.push_back(LineOf("As of Your Check", Tone::Dim));
                    popup.sections = ListOf(std::move(rows));
                }
                else if (const NpcRecord* npc = NpcOf(target))
                    popup.sections = NpcSections(*target, *npc, state);
                return popup;
            }
            const MobRecord& mob      = *target->mob;
            const MobResistances& res = ResistancesOf(mob);
            popup.icon  = MobIcon(*target);
            popup.title = ListOf(Colored(target->name, NameColor(*target, settings)),
                Text(" ID " + Printed("%03X", target->serverId & kTargetIndexBits), Tone::Dim));
            const MobDefenses& defenses = DefensesOf(mob);
            // "Level 17-20 WAR (Easy Prey to Even Match)", the level and con in the con's color.
            PopupRow identity{RowKind::Line, 0, {}};
            const uint32_t shade = ShadeColor(*target, settings);
            if (HasLevel(*target)) identity.cells.push_back(Cell(Colored("Level " + std::string(target->level.level), shade)));
            if (const std::string jobs = MobJobs(InfoOf(mob)); !jobs.empty()) identity.cells.push_back(Cell(Text(jobs)));
            if (HasLevel(*target) && target->level.con[0] != '\0')
                identity.cells.push_back(Cell(Colored("(" + std::string(target->level.con) + ")", shade)));

            PopupRow damage = Grid(kDamageColumns, kFirstElementSdt);
            for (int i = 0; i < kFirstElementSdt; ++i)
                damage.cells.push_back(Cell(Percent(SdtPercent(res.sdt[i])), SdtIcon(i)));
            PopupSection damageTaken = Section(CardKind::TargetDamage, "Damage Taken", ListOf(std::move(damage)));
            PopupRow kinds = Grid(kDamageColumns, kDamageKindCount);
            for (int k = 0; k < kDamageKindCount; ++k)
                if (const int percent = SdtPercent(defenses.damageTaken[k]); percent != 0)
                    kinds.cells.push_back(Cell(ListOf(Text(kDamageKindNames[k], Tone::Dim), Text(" "), Percent(percent))));
            if (!kinds.cells.empty()) damageTaken.rows.push_back(std::move(kinds));

            const RankNumbers numbers{settings.rankDisplay, settings.countAccuracy, state.caster ? &*state.caster : nullptr,
                MagicTargetOf(mob, target->checked ? target->checked->level : 0)};
            PopupRow elements = Grid(kElementColumns, kElementCount);
            for (int e = 0; e < kElementCount; ++e)
            {
                const int percent = SdtPercent(res.sdt[kFirstElementSdt + e]);
                const int rank    = res.elementRanks[e];
                const int absorb  = defenses.absorb[e];
                elements.cells.push_back(Cell(absorb > 0 ? Text(absorb >= kWholeAbsorb ? std::string("Absorbs")
                                                                                       : "Absorbs " + std::to_string(absorb) + "%",
                                                               Tone::Immune)
                                              : percent != 0
                                                  ? Percent(percent)
                                                  : Ranked(ElementRankText(static_cast<Element>(e), rank, numbers), rank),
                    SdtIcon(kFirstElementSdt + e)));
            }

            PopupRow statuses = Grid(kStatusColumns, kStatusRankCount);
            for (int s = 0; s < kStatusRankCount; ++s)
            {
                const bool immuneTo = (res.immunity & StatusImmunity(s)) != 0;
                const int rank      = res.statusRanks[s];
                PopupCell cell = Cell(immuneTo ? Text(kTimesSign, Tone::Immune)
                                               : Ranked(StatusRankText(static_cast<StatusRank>(s), rank, numbers), rank),
                    StatusIcon(s));
                if (const std::optional<uint16_t> id = StatusId(s)) cell.status = StatusMark{*id, settings.statusIcons, false};
                statuses.cells.push_back(std::move(cell));
            }

            PopupRow immune{RowKind::Line, 0, {}};
            const InfoIconSet immunities = InfoIconsOf(InfoIconsFor(&res, BadgeRules{}), BadgeGroup::Immune);
            for (int i = 0; i < immunities.count; ++i)
            {
                const InfoIcon& immunity = immunities.icons[i];
                PopupCell cell{immunity.status ? std::nullopt : std::optional(immunity.icon), true, {}};
                if (immunity.status) cell.status = StatusMark{*immunity.status, settings.statusIcons, false};
                immune.cells.push_back(std::move(cell));
            }
            if (immune.cells.empty()) immune.cells.push_back(Cell(Text("None", Tone::Neutral)));

            PopupSection identityRows = Section(CardKind::TargetOverview, "", ListOf(std::move(identity), Tags(mob)));
            if (PopupRow traits = Traits(mob); !traits.cells.empty()) identityRows.rows.push_back(std::move(traits));
            if (state.targetExp)
                for (PopupRow& row : ExpRows(*state.targetExp))
                    identityRows.rows.push_back(std::move(row));
            popup.sections = ListOf(std::move(identityRows), std::move(damageTaken),
                Section(CardKind::TargetElements, "Elements", ListOf(std::move(elements))),
                Section(CardKind::TargetStatuses, "Statuses", ListOf(std::move(statuses))),
                Section(CardKind::TargetImmune, "Immune", ListOf(std::move(immune))));
            // At the level the chances are figured for: the check's, else the top of its range.
            const int level = numbers.target ? numbers.target->level : mob.maxLevel;
            if (numbers.target)
            {
                PopupSection stats = Section(CardKind::TargetStats, "Stats at Level " + std::to_string(level));
                if (const MobCombat* combat = CombatAt(mob, level))
                {
                    PopupRow row = Grid(2 * kStatColumns, 2 * kCombatCount);
                    for (int i = 0; i < kCombatCount; ++i)
                        AddNumbered(row, kCombatNames[i], combat->value[i]);
                    stats.rows.push_back(std::move(row));
                }
                PopupRow row = Grid(2 * kStatColumns, 2 * kStatCount);
                for (int i = 0; i < kStatCount; ++i)
                    AddNumbered(row, kStatNames[i], numbers.target->stats.value[i]);
                stats.rows.push_back(std::move(row));
                popup.sections.push_back(std::move(stats));
            }
            if (std::optional<PopupSection> moves = TpMoves(mob, state, settings)) popup.sections.push_back(std::move(*moves));
            if (std::optional<PopupSection> list = NameList(CardKind::TargetSpells, "Spells", SpellsAt(mob, level, state)))
                popup.sections.push_back(std::move(*list));
            popup.sections.push_back(Spawn(mob, state, settings));
            for (PopupSection& loot : Loot(mob, state, settings))
                popup.sections.push_back(std::move(loot));
            return popup;
        }

        Span WeekdayText(const VanaTime& t)
        {
            return Colored(WeekdayName(t.weekday), ElementColor(WeekdayElement(t.weekday)));
        }

        Span VanaClock(int64_t unixMs)
        {
            const VanaTime t = VanaAt(unixMs);
            return HourMinuteSpan(t.hour, t.minute);
        }

        // "Rain 06:42": a weather and when it starts on Vana'diel's clock, which by now runs some minutes ahead of the
        // weather's own.
        std::string StartingText(const TimedWeather& w)
        {
            return std::string(WeatherName(w.weather)) + " " + VanaClock(w.startMs).text;
        }

        // "Rain until 13:10": the weather now and when the zone's next starts.
        std::string UntilText(Weather now, const std::vector<TimedWeather>& ahead)
        {
            return ahead.size() < 2 ? WeatherName(now) : std::string(WeatherName(now)) + " until " + VanaClock(ahead[1].startMs).text;
        }

        std::string MoonText(const VanaTime& t) { return MoonPhaseName(t.moonPercent, t.moonDirection); }

        std::string VanaDate(const VanaTime& t)
        {
            return std::to_string(t.year) + "/" + Printed("%02d", t.month) + "/" + Printed("%02d", t.dayOfMonth);
        }

        bool InConquest(const ZoneRecord* zone) { return zone != nullptr && zone->region < kConquestRegionCount; }

        // The crest the game's conquest menus show for a nation.
        GamePicture NationCrest(Nation nation)
        {
            switch (nation)
            {
            case Nation::SanDoria: return GamePicture::SanDoriaCrest;
            case Nation::Bastok: return GamePicture::BastokCrest;
            case Nation::Windurst: return GamePicture::WindurstCrest;
            case Nation::Beastmen: return GamePicture::BeastmenCrest;
            default: return GamePicture::None;
            }
        }


        // Who holds the zone's region; no one before a conquest update or outside the conquest regions.
        // A nation's crest in its own city and Jeuno's in Jeuno, which no conquest holds, and Aht Urhgan's in the
        // regions of its Besieged map, as the game's region maps show them.
        GamePicture HomeCrest(const ZoneRecord* zone)
        {
            if (zone == nullptr) return GamePicture::None;
            if (zone->region == kSanDoriaRegion) return GamePicture::SanDoriaCrest;
            if (zone->region == kBastokRegion) return GamePicture::BastokCrest;
            if (zone->region == kWindurstRegion) return GamePicture::WindurstCrest;
            if (zone->region == kJeunoRegion) return GamePicture::JeunoCrest;
            if (zone->region >= kFirstAhtUrhganRegion && zone->region <= kLastAhtUrhganRegion) return GamePicture::AhtUrhganCrest;
            return GamePicture::None;
        }

        Nation OwnerOf(const ZoneRecord* zone, const BarState& state)
        {
            return InConquest(zone) && state.owners ? (*state.owners)[zone->region] : Nation::None;
        }

        // By Weather: HeadsUp's own picture of each.
        constexpr Icon kCustomWeather[kWeatherCount] = {Icon::WeatherFair, Icon::WeatherSunny, Icon::WeatherCloudy,
            Icon::WeatherFoggy, Icon::WeatherHeatSpell, Icon::WeatherHeatSpell, Icon::WeatherRain, Icon::WeatherSqualls,
            Icon::WeatherDustStorm, Icon::WeatherDustStorm, Icon::WeatherWindy, Icon::WeatherGales, Icon::WeatherSnow,
            Icon::WeatherBlizzard, Icon::WeatherThunder, Icon::WeatherThunderstorms, Icon::WeatherAurora,
            Icon::WeatherAurora, Icon::WeatherGloom, Icon::WeatherGloom};

        std::optional<Icon> WeatherIcon(Weather weather)
        {
            const std::optional<Element> element = WeatherElement(weather);
            if (!element) return std::nullopt;
            return SdtIcon(kFirstElementSdt + static_cast<int>(*element));
        }

        // Words and the time after them as spans of their own, so only the time moves as it ticks.
        void AddTime(std::vector<Span>& spans, std::string words, double seconds)
        {
            spans.push_back(Text(std::move(words)));
            spans.push_back(Text(Countdown(seconds)));
        }

        // A ship's line: boarding until it leaves, or when its door opens.
        std::vector<Span> SailingText(const TravelRoute& route, int64_t unixMs)
        {
            const Sailing next = NextSailing(route, unixMs);
            std::vector<Span> spans;
            if (next.boarding)
                AddTime(spans, "Departing in ", next.leaveIn);
            else
                AddTime(spans, "Boarding in ", next.boardIn);
            return spans;
        }

        // When a guild's shop or the ores' moon next closes while open, else opens.
        const char* OpenWords(bool open) { return open ? "Closes in " : "Opens in "; }
        std::vector<Span> OpenText(bool open, double changeIn)
        {
            std::vector<Span> spans;
            AddTime(spans, OpenWords(open), changeIn);
            return spans;
        }

        // How many regions each picked nation holds: a nation alone by its name; several by their crests, each count
        // in its color, two to a line in columns.
        constexpr const char* kFavoritePress = "favorite "; // a currency's star tells this, then the currency's key

        // The favorites as currencies, each once; your nation's conquest points once your nation is known.
        std::vector<int> FavoriteCurrencies(const std::vector<std::string>& keys, Nation nation)
        {
            std::vector<int> out;
            for (const std::string& key : keys)
                if (const std::optional<int> c = key == kYourConquestPoints ? NationPoints(nation) : CurrencyOfKey(key);
                    c && std::ranges::find(out, *c) == out.end())
                    out.push_back(*c);
            return out;
        }

        // The parts of PerfPart that are the connection's.
        constexpr uint8_t kConnectionParts = PerfBit(PerfPart::Sent) | PerfBit(PerfPart::Received) |
                                             PerfBit(PerfPart::Percent) |
                                             PerfBit(PerfPart::Messages);

        Span Mark(GamePicture picture) { return Span{"", Tone::Normal, 0, picture}; }
        Span Mark(Icon icon)
        {
            Span s = Text("");
            s.icon = icon;
            return s;
        }
        std::vector<Span> Marks(const Icon* icons, int count)
        {
            std::vector<Span> spans;
            for (int i = 0; i < count; ++i)
                spans.push_back(Mark(icons[i]));
            return spans;
        }

        // Each PerfPart's widget part.
        constexpr WidgetPart kPerfWidgetParts[kPerfPartCount] = {WidgetPart::PerfFps, WidgetPart::PerfSent,
            WidgetPart::PerfReceived, WidgetPart::PerfPercent, WidgetPart::PerfMemory,
            WidgetPart::PerfMessages};

        // The frame rate, each of the connection's figures and the memory, after "Mem" with Show Mem Text.
        std::vector<PartContent> PerformanceParts(const BarState& state, const WidgetOptions& o, WidgetContent& base)
        {
            base.hasPopup = true;
            base.figures  = true;
            std::vector<PartContent> parts{{WidgetPart::PerfFps, FpsFigures(state.frames)}};
            for (int p = 0; p < kPerfPartCount; ++p)
                if (const uint8_t bit = PerfBit(static_cast<PerfPart>(p)); (bit & kConnectionParts) != 0 && state.connection)
                    parts.push_back({kPerfWidgetParts[p], ConnectionFigures(state.connection, bit)});
            std::vector<Span> memory = o.memText ? ListOf(Text("Mem ", Tone::Dim)) : std::vector<Span>{};
            for (Span& span : MemoryFigures(state.memory))
                memory.push_back(std::move(span));
            parts.push_back({WidgetPart::PerfMemory, std::move(memory)});
            return parts;
        }

        PopupContent PerformancePopup(const BarState& state)
        {
            PopupContent popup;
            popup.title    = ListOf(Text("Performance"));
            popup.sections = ConnectionSections(state.connection);
            for (PopupSection& section : MemorySections(state.memory, state.cpuPercent, state.frames, state.linuxxi))
                popup.sections.push_back(std::move(section));
            return popup;
        }

        // A rank's item and its high quality: the one Phoenix's recipes make at high quality, or for one they do not
        // name, the +1, or else the one worth more, or else the second.
        struct RankTurnIn
        {
            const GuildTurnIn* item = nullptr;
            const GuildTurnIn* high = nullptr;
        };
        std::vector<RankTurnIn> ByRank(const std::vector<GuildTurnIn>& turnIns)
        {
            const auto plusOne = [](const GuildTurnIn& t) { return t.itemName.ends_with(" +1"); };
            std::vector<RankTurnIn> ranks;
            for (const GuildTurnIn& turnIn : turnIns)
            {
                const auto same = std::ranges::find_if(ranks, [&](const RankTurnIn& r) { return r.item->rank == turnIn.rank; });
                if (same == ranks.end())
                    ranks.push_back(RankTurnIn{&turnIn});
                else if (same->high == nullptr)
                {
                    const bool known = HighQualityTurnIn(turnIn.item) || HighQualityTurnIn(same->item->item);
                    const bool high  = known ? HighQualityTurnIn(turnIn.item)
                                             : plusOne(turnIn) || (!plusOne(*same->item) && turnIn.points >= same->item->points);
                    if (high)
                        same->high = &turnIn;
                    else
                    {
                        same->high = same->item;
                        same->item = &turnIn;
                    }
                }
            }
            return ranks;
        }

        // The rank's entry a crafter of craftRank is asked for today; none when the table has none.
        const RankTurnIn* AskedOf(const std::vector<RankTurnIn>& ranks, uint8_t craftRank, int64_t unixMs)
        {
            const uint8_t asked = AskedRank(craftRank, unixMs);
            const auto rank     = std::ranges::find_if(ranks, [&](const RankTurnIn& r) { return r.item->rank == asked; });
            return rank == ranks.end() ? nullptr : &*rank;
        }

        std::string TurnInName(const GuildTurnIn& t) { return t.itemName.empty() ? "Item " + std::to_string(t.item) : t.itemName; }

        std::string TurnInPoints(int points) { return Grouped(static_cast<uint64_t>(std::max(points, 0))); }

        // What World Info can tell, a part each: the Tracked Ship's next sailing, the Tracked Shop's hours and the ores'
        // moon, each its name and then its countdown in parentheses; each Tracked Guild's item your rank is asked for
        // today, its picture and name and then its points; and each nation's crest and how many regions it holds.
        std::vector<PartContent> WorldParts(const BarState& state, const WidgetOptions& o, WidgetContent& base)
        {
            base.hasPopup = true;
            const auto told = [](std::vector<Span> name, std::vector<Span> details) {
                // RmlUi drops a span of spaces alone: the space goes with the parenthesis.
                name.push_back(Text(" (", Tone::Dim));
                for (Span& span : details)
                {
                    span.tone = Tone::Dim;
                    name.push_back(std::move(span));
                }
                name.push_back(Text(")", Tone::Dim));
                return name;
            };
            const std::optional<size_t> tracked =
                o.worldRoute == kNearestRoute ? state.nearestRoute : std::optional(static_cast<size_t>(o.worldRoute));
            std::vector<Span> ship;
            if (tracked)
            {
                const TravelRoute& route = TravelRoutes()[*tracked];
                ship                     = told(ListOf(Text(route.name)), SailingText(route, state.unixMs));
            }
            const GuildShop& shop    = GuildShops()[static_cast<size_t>(o.worldShop)];
            const GuildHours hours   = GuildAt(shop, state.unixMs);
            const MoonSpan ores      = OreMoon(state.unixMs);
            std::vector<PartContent> parts{
                {WidgetPart::WorldShip, std::move(ship)},
                {WidgetPart::WorldShop, told(ListOf(Text(shop.guild)), OpenText(hours.open, hours.changeIn))},
                {WidgetPart::WorldOres, told(ListOf(Text("Ores")), OpenText(ores.now, ores.changeIn))}};
            for (size_t n = 0; n < o.worldTurnIns.size(); ++n)
            {
                const auto part = static_cast<WidgetPart>(static_cast<int>(WidgetPart::WorldTurnIn1) + static_cast<int>(n));
                std::vector<Span> turnIn;
                if (state.crafts && state.turnIns)
                {
                    const int guild = o.worldTurnIns[n] == kAutoGuild ? AutoGuild(*state.crafts, static_cast<int>(n)) : o.worldTurnIns[n];
                    const std::vector<RankTurnIn> ranks = ByRank(state.turnIns->guilds[static_cast<size_t>(guild)]);
                    if (const RankTurnIn* rank = AskedOf(ranks, (*state.crafts)[static_cast<size_t>(guild)].rank, state.unixMs))
                    {
                        Span mark = Text("");
                        mark.item = rank->item->item;
                        turnIn    = told(ListOf(std::move(mark), Text(" " + TurnInName(*rank->item))),
                            ListOf(Text(TurnInPoints(rank->item->points) + (rank->high ? "/" + TurnInPoints(rank->high->points) : ""))));
                    }
                }
                parts.push_back({part, std::move(turnIn)});
            }
            for (int n = 0; n < kContenderNations; ++n)
            {
                const auto nation = static_cast<Nation>(static_cast<int>(Nation::SanDoria) + n);
                const auto part   = static_cast<WidgetPart>(static_cast<int>(WidgetPart::WorldSanDoria) + n);
                std::vector<Span> count;
                if (state.owners)
                {
                    Span held    = Colored(" " + std::to_string(std::ranges::count(*state.owners, nation)), NationColor(nation));
                    held.picture = NationCrest(nation);
                    count.push_back(std::move(held));
                }
                parts.push_back({part, std::move(count)});
            }
            return parts;
        }

        size_t ScrolledBy(const BarState& state, const std::string& key)
        {
            if (state.scrolled == nullptr) return 0;
            const auto scrolled = state.scrolled->find(key);
            return scrolled == state.scrolled->end() ? 0 : scrolled->second;
        }

        // A socket's first row: the key its scrolling is kept by, and how far it is scrolled.
        void ScrollsBy(PopupRow& first, const BarState& state, std::string key)
        {
            first.scrolled      = ScrolledBy(state, key);
            first.scroll        = std::move(key);
        }

        // The card's tab of this name, or its first.
        size_t TabNamed(const PopupSection& section, std::string_view name)
        {
            const auto tab = std::ranges::find(section.tabs, name, [](const PopupTab& t) { return std::string_view(t.name.text); });
            return tab == section.tabs.end() ? 0 : static_cast<size_t>(tab - section.tabs.begin());
        }

        // The tab the player picked last in the card, or its first.
        size_t Picked(const BarState& state, const PopupSection& section)
        {
            if (state.pickedTabs == nullptr) return 0;
            const auto picked = state.pickedTabs->find(std::string(CardKey(section.heading)));
            return picked == state.pickedTabs->end() ? 0 : TabNamed(section, picked->second);
        }

        // A zone's first weather of an element on a day and when it starts, after its icon, then how many more; hovered,
        // all of them. A dash for none. Some zones get one ten times a day, too many for a line.
        PopupCell RollCell(const ZoneRoll* roll)
        {
            if (roll == nullptr) return Cell(Text("-", Tone::Dim));
            const std::vector<TimedWeather>& all = roll->weathers;
            PopupCell cell = Cell(ListOf(Text(StartingText(all.front()))), WeatherIcon(all.front().weather));
            if (all.size() == 1) return cell;
            cell.text.push_back(Text(" (+" + std::to_string(all.size() - 1) + " more)", Tone::Dim));
            for (const TimedWeather& w : all)
                cell.tip.push_back(ListOf(Text(StartingText(w))));
            return cell;
        }

        // A tab for each element: how many zones get it today and tomorrow, and which ones and when, those that get it
        // longest today first, then tomorrow. The server tells only your own zone's weather.
        PopupSection ByElement(const BarState& state, uint32_t today)
        {
            PopupSection section = Section(CardKind::WeatherByElement, "By Element");
            // Each element's zones rolling it today and tomorrow, which change only with the day.
            using Rolls = std::array<std::pair<std::vector<ZoneRoll>, std::vector<ZoneRoll>>, kElementCount>;
            static Memo<uint32_t, Rolls> days;
            const Rolls& rolls = days.Get(today, [](uint32_t day) {
                Rolls out;
                for (int e = 0; e < kElementCount; ++e)
                    out[e] = {ZonesRolling(static_cast<Element>(e), day), ZonesRolling(static_cast<Element>(e), day + 1)};
                return out;
            });
            for (int e = 0; e < kElementCount; ++e)
            {
                const auto element = static_cast<Element>(e);
                const std::vector<ZoneRoll>& now = rolls[e].first, &next = rolls[e].second;
                PopupTab tab{Colored(ElementName(element), ElementColor(element)), {}, SdtIcon(kFirstElementSdt + e)};
                std::map<uint16_t, std::pair<const ZoneRoll*, const ZoneRoll*>> zones;
                for (const ZoneRoll& roll : now)
                    zones[roll.zone].first = &roll;
                for (const ZoneRoll& roll : next)
                    zones[roll.zone].second = &roll;
                std::vector<std::pair<uint16_t, std::pair<const ZoneRoll*, const ZoneRoll*>>> order(zones.begin(), zones.end());
                const auto lasts = [](const ZoneRoll* roll) { return roll == nullptr ? int64_t{0} : roll->lastsMs; };
                std::ranges::stable_sort(order, [&](const auto& a, const auto& b) {
                    return std::pair{lasts(a.second.first), lasts(a.second.second)} >
                           std::pair{lasts(b.second.first), lasts(b.second.second)};
                });
                PopupRow grid = Grid(kZoneRollColumns, (order.size() + 1) * kZoneRollColumns);
                grid.nested   = true;
                grid.header   = true;
                ScrollsBy(grid, state, section.heading + "/" + ElementName(element));
                // Each head counts its column: the zones listed, then those that get it today and tomorrow.
                for (const auto& [heading, count] : {std::pair{"Zone", order.size()}, {"Today", now.size()}, {"Tomorrow", next.size()}})
                    grid.cells.push_back(Cell(Text(std::string(heading) + " (" + std::to_string(count) + ")", Tone::Dim)));
                for (const auto& [zone, rolls] : order)
                {
                    grid.cells.push_back(Cell(Text(ZoneById(zone)->name)));
                    grid.cells.push_back(RollCell(rolls.first));
                    grid.cells.push_back(RollCell(rolls.second));
                }
                tab.rows.push_back(std::move(grid));
                section.tabs.push_back(std::move(tab));
            }
            section.tab = Picked(state, section);
            return section;
        }

        // A craft guild's turn-ins today, from Phoenix's site, under a line of their own beside the shops: the item each
        // rank from Novice to Expert is asked for today and its high quality, each with its picture and its points, and
        // the most a day, your rank starred and lit; until the site answers, a line saying so.
        std::vector<PopupRow> TurnIns(const BarState& state, int craft, const std::string& guild)
        {
            const double reset = SecondsToDailyReset(state.unixMs);
            const std::string resets = " (resets in " + Countdown(reset) + ")";
            PopupRow heading{RowKind::Line, 0, {Cell(ListOf(Text("Today's Turn-ins", Tone::Heading),
                                                   reset < kResetNearSeconds ? Colored(resets, kAlarmColor)
                                                   : reset < kResetSoonSeconds ? Colored(resets, kWarningColor)
                                                                               : Text(resets, Tone::Heading)))}};
            heading.beside = true;
            std::vector<PopupRow> rows = ListOf(std::move(heading));
            if (state.turnIns == nullptr)
            {
                PopupRow waiting = LineOf(state.turnInsFailed ? "phoenix-xi.com did not answer; trying again soon"
                                                              : "They come from phoenix-xi.com",
                    Tone::Dim);
                waiting.nested = true;
                rows.push_back(std::move(waiting));
                return rows;
            }
            const std::vector<RankTurnIn> ranks = ByRank(state.turnIns->guilds[static_cast<size_t>(craft)]);
            PopupRow grid = Grid(kTurnInColumns, (kExpert - kNovice + 2) * kTurnInColumns);
            grid.nested   = true;
            grid.header   = true;
            grid.roomy    = true;
            ScrollsBy(grid, state, "Guilds/" + guild + "/Turn-ins");
            for (const char* heading : {"Rank", "NQ Item", "Points", "HQ Item", "Points", "Max Points"})
                grid.cells.push_back(Cell(Text(heading, Tone::Dim)));
            for (uint8_t craftRank = kNovice; craftRank <= kExpert; ++craftRank)
            {
                const RankTurnIn* rank = AskedOf(ranks, craftRank, state.unixMs);
                if (rank == nullptr) continue;
                const GuildTurnIn& item = *rank->item;
                const GuildTurnIn* high = rank->high;
                const bool yours =
                    state.crafts && std::clamp((*state.crafts)[static_cast<size_t>(craft)].rank, kNovice, kExpert) == craftRank;
                // An item with its picture; a rank without a high quality has its cells empty.
                const auto named = [&](const GuildTurnIn* t) {
                    if (t == nullptr) return PopupCell{};
                    PopupCell cell = Cell(Text(TurnInName(*t), yours ? Tone::Heading : Tone::Normal));
                    cell.item = t->item;
                    return cell;
                };
                PopupCell level = Cell(Text(kCraftRankNames[craftRank], yours ? Tone::Normal : Tone::Dim));
                level.star      = yours;
                grid.cells.push_back(std::move(level));
                grid.cells.push_back(named(&item));
                grid.cells.push_back(Cell(Text(TurnInPoints(item.points))));
                grid.cells.push_back(named(high));
                grid.cells.push_back(high ? Cell(Text(TurnInPoints(high->points))) : PopupCell{});
                grid.cells.push_back(Cell(Text(TurnInPoints(item.maxPoints) +
                                                   (high && high->maxPoints != item.maxPoints ? " [" + TurnInPoints(high->maxPoints) + "]" : ""),
                    Tone::Dim)));
            }
            rows.push_back(std::move(grid));
            return rows;
        }

        // Gil's picture, then each of the two currencies' name, amount and picture where it has one.
        std::vector<PartContent> CurrencyParts(const BarState& state, const WidgetOptions& o, WidgetContent& base)
        {
            base.hasPopup     = true;
            const Nation yours = state.nation.value_or(Nation::None);
            std::vector<PartContent> parts{{WidgetPart::CurrencyCoin, ListOf(Mark(Icon::Gil))}};
            const WidgetPart names[] = {WidgetPart::Currency1Name, WidgetPart::Currency2Name},
                             amounts[] = {WidgetPart::Currency1Amount, WidgetPart::Currency2Amount},
                             icons[] = {WidgetPart::Currency1Icon, WidgetPart::Currency2Icon};
            const int picked[] = {o.currency, o.secondCurrency};
            for (size_t i = 0; i < std::size(picked); ++i)
            {
                const std::optional<int> c = ResolvedCurrency(picked[i], yours);
                const std::optional<uint32_t> amount = !c ? std::nullopt : *c == kGilCurrency ? state.gil : state.currencies[*c];
                const Span icon = CurrencyMark(picked[i], yours);
                parts.push_back({names[i], ListOf(Text(CurrencyName(picked[i], yours)))});
                parts.push_back({amounts[i], ListOf(Text(amount ? Grouped(*amount) : "-"))});
                parts.push_back({icons[i], HasMark(icon) ? ListOf(icon) : std::vector<Span>{}});
            }
            return parts;
        }

        // A skill's level with its tenths over its cap, in the game's blue while capped.
        Span SkillLevelSpan(const BarState& state, int id, const SkillNow& skill)
        {
            const size_t slot = *TenthsSlot(id);
            std::string text  = SkillInfoOf(id)->group == SkillGroup::Crafting
                                    ? CraftLevelText(CraftSkillOf(state.skills->crafts[slot]), state.skillTenths[slot])
                                    : SkillLevelText(skill, state.skillTenths[slot]);
            return skill.capped ? Colored(std::move(text), kSkillCappedColor) : Text(std::move(text));
        }

        JobSample JobsOf(const BarState& state) { return state.job ? state.job->sample : JobSample{}; }

        float SkillBarDoneOf(const BarState& state, int id, const SkillNow& skill)
        {
            const size_t slot = *TenthsSlot(id);
            return SkillInfoOf(id)->group == SkillGroup::Crafting
                       ? CraftBarDone(CraftSkillOf(state.skills->crafts[slot]), state.skillTenths[slot])
                       : SkillBarDone(skill, state.skillTenths[slot]);
        }

        // The icon, then the pick's name and level over its cap: Main Weapon is the main hand's skill, Hand-to-Hand
        // with nothing there, and Auto the last skill to rise while your jobs have it, else Main Weapon's.
        std::vector<PartContent> SkillParts(const BarState& state, const WidgetOptions& o, WidgetContent& base)
        {
            base.hasPopup = state.skills.has_value();
            const int weapon = state.mainWeaponSkill != kSkillNone ? state.mainWeaponSkill : kEmptyHandSkill;
            const SkillInfo* latest = SkillInfoOf(state.latestSkill);
            const bool usable = latest != nullptr && (latest->group == SkillGroup::Crafting || SkillCapOf(latest->id, JobsOf(state)));
            const int id = o.skill == kSkillAuto ? (usable ? latest->id : weapon) : o.skill == kMainWeapon ? weapon : o.skill;
            const SkillInfo* skill = SkillInfoOf(id);
            if (skill == nullptr)
                return {{WidgetPart::SkillsIcon, ListOf(Mark(Icon::Skill))}, {WidgetPart::SkillName, {}}, {WidgetPart::SkillLevel, {}},
                    {WidgetPart::SkillBar, {}}};
            const std::optional<SkillNow> now = state.skills ? SkillOf(*state.skills, id, JobsOf(state)) : std::nullopt;
            Span bar = Text("");
            bar.bar  = InlineBar{now ? SkillBarDoneOf(state, id, *now) : 0.0f, 0, kDefaultExpBarHeight, "", Align::Center,
                std::nullopt, std::nullopt, kSkillBarSegments}; // 0 wide: the whole line
            return {{WidgetPart::SkillsIcon, ListOf(Mark(Icon::Skill))},
                {WidgetPart::SkillName, ListOf(Text(skill->name)), Align::Left, {}, true},
                {WidgetPart::SkillLevel, ListOf(now ? SkillLevelSpan(state, id, *now) : Text(kNoSkillMark)), Align::Right, {}, true},
                {WidgetPart::SkillBar, ListOf(std::move(bar))}};
        }

        // A card each for combat, magic and crafting, or one card with no heading when condensed: each skill with its
        // rank, level and bar as the copy's order picks and sorts them, and no card with none of them.
        PopupContent SkillsPopup(const BarState& state, const WidgetOptions& o)
        {
            PopupContent popup;
            popup.title = ListOf(Text("Skills"));
            if (!state.skills) return popup;
            struct SkillCard
            {
                SkillGroup group;
                CardKind card;
                const char* heading;
            };
            constexpr int kSkillColumns = 4; // the name, its rank, the level over the cap, its bar
            constexpr SkillCard kSkillCards[] = {{SkillGroup::Combat, CardKind::SkillsCombat, "Combat Skills"},
                {SkillGroup::Magic, CardKind::SkillsMagic, "Magic Skills"}, {SkillGroup::Crafting, CardKind::SkillsCrafts, "Crafting"}};
            const JobSample jobs   = JobsOf(state);
            const bool condensed   = o.skillOrder == SkillOrder::Condensed;
            const bool usableOnly  = condensed || o.skillOrder == SkillOrder::RelevantOnly;
            using Listed = std::vector<std::pair<const SkillInfo*, std::optional<SkillNow>>>;
            const auto crafting = [](const SkillInfo* skill) { return skill->group == SkillGroup::Crafting; };
            // Crafts after the rest, then the best rank first, then the highest level; ties keep the game's order and
            // a skill your jobs can't use goes last.
            const auto sorted = [&](Listed& listed) {
                std::ranges::stable_sort(listed, {}, [&](const auto& s) {
                    const auto& [skill, now] = s;
                    const int rank = !now ? std::numeric_limits<int>::max() : crafting(skill) ? -now->rank : *SkillRankOf(skill->id, jobs);
                    return std::tuple{crafting(skill), rank, now ? -now->level : 0};
                });
            };
            const auto rows = [&](const Listed& listed) {
                PopupRow grid = Grid(kSkillColumns, 0);
                for (const auto& [skill, now] : listed)
                {
                    grid.cells.push_back(Cell(Text(skill->name)));
                    PopupCell bar;
                    bar.barSegments = kSkillBarSegments;
                    if (!now)
                    {
                        grid.cells.push_back(Cell(Text(kNoSkillMark, Tone::Dim)));
                        PopupCell level = Cell(Text(kNoSkillMark, Tone::Dim));
                        level.align     = Align::Right;
                        grid.cells.push_back(std::move(level));
                        bar.bar = 0.0f;
                        grid.cells.push_back(std::move(bar));
                        continue;
                    }
                    const char* rank = crafting(skill) ? kCraftRankNames[std::min<uint8_t>(now->rank, kExpert)]
                                                       : kSkillRankNames[*SkillRankOf(skill->id, jobs) - 1];
                    grid.cells.push_back(Cell(Text(rank, Tone::Dim)));
                    PopupCell level = Cell(SkillLevelSpan(state, skill->id, *now));
                    level.align     = Align::Right;
                    grid.cells.push_back(std::move(level));
                    bar.bar = SkillBarDoneOf(state, skill->id, *now);
                    grid.cells.push_back(std::move(bar));
                }
                return grid;
            };
            Listed all;
            for (const SkillCard& card : kSkillCards)
            {
                const bool crafts = card.group == SkillGroup::Crafting;
                Listed listed;
                for (const SkillInfo& skill : Skills())
                {
                    if (skill.group != card.group) continue;
                    const std::optional<SkillNow> now = SkillOf(*state.skills, skill.id, jobs);
                    const bool touched = now && (!crafts || now->level > 0 || state.skillTenths[*TenthsSlot(skill.id)].lowest > 0);
                    if (usableOnly && !touched) continue;
                    listed.emplace_back(&skill, now);
                }
                if (card.group == SkillGroup::Magic && !o.skillsShowMagic && std::ranges::none_of(listed, [](const auto& s) { return s.second.has_value(); }))
                    continue;
                if (condensed)
                {
                    all.insert(all.end(), listed.begin(), listed.end());
                    continue;
                }
                if (o.skillOrder != SkillOrder::Basic) sorted(listed);
                if (!listed.empty()) popup.sections.push_back(Section(card.card, card.heading, ListOf(rows(listed))));
            }
            if (!all.empty())
            {
                sorted(all);
                // Where the first skills card in the copy's design sits.
                const auto first = [&] {
                    for (const std::vector<CardKind>& row : o.popup.rows)
                        for (const CardKind card : row)
                            if (WidgetOfCard(card) == BarWidget::Skills) return card;
                    return CardKind::SkillsCombat;
                };
                popup.sections.push_back(Section(first(), "", ListOf(rows(all))));
            }
            return popup;
        }

        // The favorites at the top, then every currency in a scrolling list sorted as its tab says, each with a star
        // that adds it to the favorites or takes it off.
        PopupContent CurrencyPopup(const BarState& state, const Settings& settings)
        {
            PopupContent popup;
            popup.title = ListOf(Text("Currencies"));
            const auto amount = [&](int c) { return c == kGilCurrency ? state.gil : state.currencies[c]; };
            const std::vector<int> favorites = FavoriteCurrencies(settings.currencyFavorites, state.nation.value_or(Nation::None));
            const auto add = [&](PopupRow& grid, int c) {
                const bool favorite = std::ranges::find(favorites, c) != favorites.end();
                PopupCell star;
                star.icon  = favorite ? Icon::Star : Icon::StarEmpty;
                star.tint  = favorite ? Colored("", kStarColor) : Text("", Tone::Dim);
                star.press = kFavoritePress + std::string(kCurrencyTable[c].key);
                grid.cells.push_back(std::move(star));
                const Span mark = CurrencyMark(c, Nation::None);
                PopupCell picture;
                if (mark.coin) picture.icon = Icon::Gil;
                picture.picture = mark.picture;
                picture.item    = mark.item;
                grid.cells.push_back(std::move(picture));
                grid.cells.push_back(Cell(Text(kCurrencyTable[c].name)));
                const std::optional<uint32_t> held = amount(c);
                PopupCell value = Cell(held ? Text(Grouped(*held)) : Text("-", Tone::Dim));
                value.align     = Align::Right;
                grid.cells.push_back(std::move(value));
            };
            constexpr int kColumns = 4; // the star, the picture, the name and the amount
            PopupSection top = Section(CardKind::CurrencyFavorites, "Favorites");
            if (favorites.empty())
                top.rows.push_back(LineOf("Click a currency's star to keep it here.", Tone::Dim));
            else
            {
                PopupRow grid = Grid(kColumns, favorites.size() * kColumns);
                for (const int c : favorites)
                    add(grid, c);
                grid.nested = true;
                grid.spread = true;
                ScrollsBy(grid, state, top.heading);
                top.rows.push_back(std::move(grid));
            }
            PopupSection all = Section(CardKind::CurrencyAll, "All Currencies");
            if (std::ranges::none_of(state.currencies, [](const std::optional<uint32_t>& a) { return a.has_value(); }))
                all.rows.push_back(LineOf("Their amounts show once the server sends them.", Tone::Dim));
            else
                for (const char* line : {"Gil, conquest points, Imperial Standing and Sparks stay current.",
                         "Deeds update when your Sparks do.", "Seals, beastcoins and guild points update at their NPC.",
                         "What you take out or spend shows when you next talk to the NPC.",
                         "Assault points update as you enter and finish an assault.",
                         "The rest are from when you logged in."})
                    all.rows.push_back(LineOf(line, Tone::Dim));
            std::vector<int> order(kCurrencyCount);
            for (int c = 0; c < kCurrencyCount; ++c)
                order[static_cast<size_t>(c)] = c;
            const auto byName = [](int a, int b) { return std::string_view(kCurrencyTable[a].name) < kCurrencyTable[b].name; };
            for (const bool byAmount : {true, false})
            {
                // Most first, those held alike by name.
                std::ranges::sort(order, [&](int a, int b) {
                    const uint32_t x = amount(a).value_or(0), y = amount(b).value_or(0);
                    return byAmount && x != y ? x > y : byName(a, b);
                });
                PopupTab tab{Text(byAmount ? "By Amount" : "Alphabetically"), {}};
                PopupRow grid = Grid(kColumns, order.size() * kColumns);
                for (const int c : order)
                    add(grid, c);
                grid.nested = true;
                grid.spread = true;
                tab.rows.push_back(std::move(grid));
                ScrollsBy(tab.rows.front(), state, all.heading + "/" + tab.name.text);
                all.tabs.push_back(std::move(tab));
            }
            all.tab        = Picked(state, all);
            popup.sections  = ListOf(std::move(top), std::move(all));
            return popup;
        }

        constexpr uint32_t kSupplyToDoColor = 0xFFF2D45C, kSupplyDoneColor = kBarGreen, kSupplyUnavailableColor = 0xFFE35F5F;

        // The regions each nation holds, a tab each in two rows of two, yours first and picked each time the popup
        // opens. Your nation's say which outposts you have run supplies to, as far as overseers told.
        PopupSection ConquestSection(const BarState& state)
        {
            PopupSection conquest =
                Section(CardKind::WorldConquest, "Conquest (Next Tally in " + Countdown(SecondsToTally(state.unixMs)) + ")");
            conquest.tabsAcross  = 2;
            conquest.tabEachOpen = true;
            if (!state.owners)
            {
                conquest.rows.push_back(LineOf("The standings show once the server sends them.", Tone::Dim));
                return conquest;
            }
            std::vector<Nation> nations;
            if (state.nation && *state.nation >= Nation::SanDoria && *state.nation <= Nation::Windurst) nations.push_back(*state.nation);
            for (const Nation nation : {Nation::SanDoria, Nation::Bastok, Nation::Windurst, Nation::Beastmen})
                if (std::ranges::find(nations, nation) == nations.end()) nations.push_back(nation);
            for (const Nation nation : nations)
            {
                const bool yours = state.nation == nation && state.outposts != nullptr;
                bool unknown     = false;
                PopupTab held{Colored(NationName(nation), NationColor(nation)), {}};
                held.picture = NationCrest(nation);
                std::vector<uint8_t> regions;
                for (int region = 0; region < kConquestRegionCount; ++region)
                    if ((*state.owners)[region] == nation) regions.push_back(static_cast<uint8_t>(region));
                if (yours && !regions.empty())
                {
                    PopupRow grid = Grid(kSupplyColumns, (regions.size() + 1) * kSupplyColumns);
                    grid.header   = true;
                    grid.trailing = true;
                    for (const char* heading : {"Region", "Supply Run"})
                        grid.cells.push_back(Cell(Text(heading, Tone::Dim)));
                    for (const uint8_t r : regions)
                    {
                        const bool runs               = HasSupplyRun(r);
                        const std::optional<bool> ran = runs ? state.outposts->Ran(nation, r) : std::nullopt;
                        unknown                       = unknown || (runs && !ran);
                        grid.cells.push_back(Cell(Text(std::string(RegionName(r)))));
                        PopupCell run;
                        if (!runs || ran)
                        {
                            run.text = ListOf(!runs ? Text("Unavailable", Tone::Dim) : *ran ? Text("Complete", Tone::Dim) : Text("Available"));
                            run.icon = Icon::Flag;
                            run.tint = Colored("", !runs ? kSupplyUnavailableColor : *ran ? kSupplyDoneColor : kSupplyToDoColor);
                        }
                        grid.cells.push_back(std::move(run));
                    }
                    held.rows.push_back(std::move(grid));
                }
                else
                    for (const uint8_t r : regions)
                        held.rows.push_back(LineOf(std::string(RegionName(r))));
                if (held.rows.empty()) held.rows.push_back(LineOf("None", Tone::Dim));
                if (unknown)
                    held.rows.push_back(LineOf("Talk to a conquest overseer in your nation's city to see your supply runs.", Tone::Dim));
                for (PopupRow& row : held.rows)
                    row.nested = true;
                ScrollsBy(held.rows.front(), state, std::string(CardKey(conquest.heading)) + "/" + held.name.text);
                conquest.tabs.push_back(std::move(held));
            }
            conquest.tab = Picked(state, conquest);
            return conquest;
        }

        // A route's row of a Travel grid: the route, whether its ship boards or departs next against how long until it does.
        constexpr int kTravelColumns = 3;
        void AddSailing(PopupRow& grid, const TravelRoute& route, const char* label, int64_t unixMs)
        {
            const Sailing next = NextSailing(route, unixMs);
            PopupCell stage    = Cell(Text(next.boarding ? "Departing in" : "Boarding in", Tone::Dim));
            stage.align        = Align::Right;
            PopupCell time     = Cell(Text(Countdown(next.boarding ? next.leaveIn : next.boardIn)));
            time.align         = Align::Center;
            grid.cells.push_back(Cell(Text(label)));
            grid.cells.push_back(std::move(stage));
            grid.cells.push_back(std::move(time));
        }

        Span ShopNow(const GuildHours& hours)
        {
            return Text(hours.open ? "Open" : hours.holiday ? "Holiday" : "Closed", hours.open ? Tone::Normal : Tone::Dim);
        }

        // A guild shop's row of an hours grid: open or closed against when that changes, then where.
        void AddShopHours(PopupRow& grid, const GuildShop& shop, int64_t unixMs, std::vector<Span> where)
        {
            const GuildHours hours = GuildAt(shop, unixMs);
            PopupCell now = Cell(ShopNow(hours));
            now.align = Align::Right;
            PopupCell change = Cell(Text((hours.open ? "closes in " : "opens in ") + Countdown(hours.changeIn)));
            change.align = Align::Center;
            grid.cells.push_back(std::move(now));
            grid.cells.push_back(std::move(change));
            grid.cells.push_back(Cell(std::move(where)));
        }
        Span ShopPlace(const GuildShop& shop) { return Text(std::string(shop.shops) + ", " + shop.zone, Tone::Dim); }

        // The Conquest card, Travel and the Calendar in a column beside it, and Guilds under them all.
        PopupContent WorldPopup(const BarState& state, std::string_view guildTab)
        {
            PopupContent popup;
            popup.title = ListOf(Text("World Info"));
            popup.sections.push_back(ConquestSection(state));
            {
                // A tab for each kind of ship, its routes together in the data.
                PopupSection travel = Section(CardKind::WorldTravel, "Travel");
                const std::span<const TravelRoute> routes = TravelRoutes();
                for (size_t first = 0, last = 0; first < routes.size(); first = last)
                {
                    PopupTab kind{Text(routes[first].group), {}};
                    PopupRow grid{RowKind::Grid, kTravelColumns, {}};
                    for (last = first; last < routes.size() && std::string_view(routes[last].group) == routes[first].group; ++last)
                        AddSailing(grid, routes[last], routes[last].name, state.unixMs);
                    grid.nested   = true;
                    grid.trailing = true;
                    kind.rows.push_back(std::move(grid));
                    ScrollsBy(kind.rows.front(), state, travel.heading + "/" + kind.name.text);
                    travel.tabs.push_back(std::move(kind));
                }
                travel.tab = Picked(state, travel);
                popup.sections.push_back(std::move(travel));
            }
            {
                const Rse now = RseAt(state.unixMs), next = RseAt(state.unixMs, 1);
                PopupSection calendar = Section(CardKind::WorldCalendar, "Calendar");
                // Each line's name and who on the left; where and when on the right, the time last.
                const auto race = [](const char* label, const Rse& rse) {
                    PopupRow row = Labeled(label, Text(rse.place));
                    row.cells.front().text.push_back(Text(std::string(rse.race) + " "));
                    return row;
                };
                calendar.rows.push_back(race("RSE", now));
                PopupRow coming = race("Next RSE", next);
                coming.cells.back().text.push_back(Text(kDot, Tone::Dim));
                coming.cells.back().text.push_back(Text(Countdown(now.endsIn)));
                calendar.rows.push_back(std::move(coming));
                const auto until = [](const char* label, const char* words, double seconds) {
                    PopupRow row = Labeled(label, Text(words));
                    row.cells.back().text.push_back(Text(Countdown(seconds)));
                    return row;
                };
                const MoonSpan ores = OreMoon(state.unixMs);
                calendar.rows.push_back(until("Elemental Ores", OpenWords(ores.now), ores.changeIn));
                const std::span<const char* const> phases = MoonPhases();
                const size_t first = static_cast<size_t>(std::ranges::find(phases, std::string_view(MoonText(VanaAt(state.unixMs))),
                                         [](const char* phase) { return std::string_view(phase); }) - phases.begin());
                for (size_t n = 0; n < phases.size(); ++n)
                {
                    const char* phase = phases[(first + n) % phases.size()];
                    calendar.rows.push_back(until(phase, n == 0 ? "Ends in " : "In ", PhaseSpan(state.unixMs, phase).changeIn));
                }
                popup.sections.push_back(std::move(calendar));
            }
            {
                // A tab for each guild, its shops together in the data: each shop on two lines, who and where over
                // open or closed and when that changes, in a list as tall as the turn-ins beside it; then a craft's
                // turn-ins.
                PopupSection guilds = Section(CardKind::WorldGuilds, kGuildsCard);
                const std::span<const GuildShop> shops = GuildShops();
                for (size_t first = 0, last = 0; first < shops.size(); first = last)
                {
                    for (last = first; last < shops.size() && std::string_view(shops[last].guild) == shops[first].guild; ++last) {}
                    PopupTab guild{Text(shops[first].guild), {}};
                    guild.rows.push_back(LineOf("Shop Hours", Tone::Heading));
                    for (size_t i = first; i < last; ++i)
                    {
                        const GuildHours hours = GuildAt(shops[i], state.unixMs);
                        PopupRow shop = Grid(1, kShopLines);
                        shop.nested   = true;
                        shop.stacked  = true;
                        shop.cells.push_back(Cell(Text(std::string(shops[i].shops) + ", " + shops[i].zone)));
                        // RmlUi drops a span of spaces alone: the space goes with the parenthesis.
                        shop.cells.push_back(Cell(ShopNow(hours)));
                        shop.cells.back().text.push_back(
                            Text(std::string(hours.open ? " (closes in " : " (opens in ") + Countdown(hours.changeIn) + ")", Tone::Dim));
                        guild.rows.push_back(std::move(shop));
                    }
                    PopupRow& top = guild.rows[1];
                    ScrollsBy(top, state, guilds.heading + "/" + shops[first].guild);
                    top.most = kShopsShown;
                    if (const std::optional<int> craft = CraftGuildNamed(shops[first].guild))
                        for (PopupRow& row : TurnIns(state, *craft, shops[first].guild))
                            guild.rows.push_back(std::move(row));
                    guilds.tabs.push_back(std::move(guild));
                }
                guilds.tab = TabNamed(guilds, guildTab);
                popup.sections.push_back(std::move(guilds));
            }
            return popup;
        }

        // The widgets of the pill head names, or head alone when it heads none, as a widget linked into another's does.
        std::vector<PanelWidget> PillOf(const PanelGroups& panel, PanelWidget head)
        {
            std::vector<PanelWidget> pill = Members(panel, head);
            if (pill.empty()) pill.push_back(head);
            return pill;
        }

        // Whether a created widget shows one of widget's parts.
        bool HoldsPartOn(const WidgetOptions& created, BarWidget widget)
        {
            return std::ranges::any_of(created.design.lines, [&](const std::vector<DesignChip>& line) {
                return std::ranges::any_of(line, [&](const DesignChip& chip) { return ChipOn(chip) && WidgetOfPart(chip.part) == widget; });
            });
        }

        // Calls each with the options of every copy of a widget that Shows, and for each created widget that shows its
        // parts, its first copy's with that widget's design.
        template <typename Each>
        void EachShownCopy(const Settings& settings, BarWidget widget, const Each& each)
        {
            for (int copy = 0; copy < CopiesOf(widget); ++copy)
                if (const PanelWidget w{widget, copy}; Shows(settings, w)) each(settings.Widget(w));
            for (int copy = 0; copy < kMostCreatedWidgets && widget != BarWidget::Custom; ++copy)
                if (const PanelWidget w{BarWidget::Custom, copy}; Shows(settings, w) && HoldsPartOn(settings.Widget(w), widget))
                {
                    WidgetOptions first = settings.Widget(PanelWidget{widget});
                    first.design        = settings.Widget(w).design;
                    each(first);
                }
        }

        // Red when full; dim for a bag with no room yet, which is not full.
        Span BagFill(const BagCount& bag)
        {
            return Text(std::to_string(bag.used) + " / " + std::to_string(bag.max),
                bag.max == 0 ? Tone::Dim : bag.used >= bag.max ? Tone::Resist : Tone::Normal);
        }

        std::vector<PartContent> TargetParts(const BarState& state, const Settings& settings, const WidgetOptions& o,
            WidgetContent& base)
        {
            // A kind its Visibility leaves out takes no room, but shows while its settings are open so it can be put back.
            base.idle = (o.targetShows & TargetShowBit(TargetShowOf(state.target))) == 0;
            if (state.target == nullptr) return {{WidgetPart::TargetName, ListOf(Text("No Target", Tone::Dim))}};
            std::vector<PartContent> parts;
            if (TargetShowOf(state.target) != TargetShow::Mobs)
            {
                parts.push_back({WidgetPart::TargetName, ListOf(Colored(state.target->name,
                                                             ToArgb(settings.palette.type[static_cast<int>(TypeOf(state.target->state))])))});
                if (state.target->kind == EntityKind::Player)
                {
                    // What is known of their jobs, the newest first; a check alone has a popup to show.
                    const std::optional<PlayerJobs>& jobs = state.target->jobs;
                    std::string said;
                    if (jobs && jobs->mainJob != 0)
                        said = JobsText(jobs->mainJob, jobs->mainLevel, jobs->subJob, jobs->subLevel);
                    else if (state.target->status && state.target->status->anonymous)
                        said = kAnonymousJobs;
                    else if (state.targetCheck)
                        said = CheckedJobs(state.targetCheck->general);
                    if (!said.empty()) parts.push_back({WidgetPart::TargetPlayer, ListOf(Text(said))});
                    base.hasPopup = state.targetCheck.has_value();
                }
                base.hasPopup = base.hasPopup || NpcOf(state.target) != nullptr;
            }
            else
            {
                const IconSet aggro = IconsFor(state.target->mob, DetectionBit(DetectionIcon::Aggro));
                const IconSet senses = IconsFor(state.target->mob, o.targetDetection & ~DetectionBit(DetectionIcon::Aggro));
                parts.push_back({WidgetPart::TargetAggro, Marks(aggro.icons, aggro.count)});
                parts.push_back({WidgetPart::TargetDetection, Marks(senses.icons, senses.count)});
                parts.push_back({WidgetPart::TargetName, ListOf(Colored(state.target->name, NameColor(*state.target, settings)))});
                if (HasLevel(*state.target))
                    parts.push_back({WidgetPart::TargetLevel,
                        ListOf(Colored(state.target->level.text, ShadeColor(*state.target, settings)))});
                if (IsMob(state.target))
                {
                    // Weaknesses by SDT or rank, as the badges find them by default.
                    std::vector<Span> weak;
                    const InfoIconSet found = InfoIconsFor(&ResistancesOf(*state.target->mob), BadgeRules{});
                    for (int i = 0; i < found.count; ++i)
                        if (found.icons[i].badge == BadgeKind::Weak || found.icons[i].badge == BadgeKind::WeakRank)
                            weak.push_back(Mark(found.icons[i].icon));
                    parts.push_back({WidgetPart::TargetWeak, std::move(weak)});
                    if (state.targetExp) parts.push_back({WidgetPart::TargetExp, ListOf(Text(KillExpText(*state.targetExp)))});
                }
                base.hasPopup = IsMob(state.target); // a mob the data lacks gets its name, level and con, no popup
            }
            if (state.targetDistance && std::isfinite(*state.targetDistance))
            {
                constexpr float kFarthest = 99.9f; // the farthest a target's distance reads
                Span far = Text(DistanceText(*state.targetDistance), Tone::Dim);
                far.room = {DistanceText(kFarthest)};
                // Starting a line it is a figure of its own, not an aside to the name.
                Span plain = Text(Decimal(*state.targetDistance, 1));
                plain.room = {Decimal(kFarthest, 1)};
                parts.push_back({WidgetPart::TargetDistance, ListOf(std::move(far)), std::nullopt, ListOf(std::move(plain))});
            }
            return parts;
        }

        std::vector<DpsRow> DpsRowsOf(const BarState& state, const WidgetOptions& o)
        {
            return state.damage != nullptr ? state.damage->Rows(o.dpsPets) : std::vector<DpsRow>{};
        }

        struct FishingLists
        {
            std::vector<FishRow> here;
            std::vector<FishRow> skillUps;
        };
        FishingLists FishingOf(const BarState& state, const WidgetOptions& o)
        {
            if (!state.angler) return {};
            const auto held = [&](uint16_t key) { return state.hasKeyItem != nullptr && state.hasKeyItem(key); };
            const FishFilter filter{o.fishingBait, o.fishingRod};
            return {FishHere(*state.angler, state.fishingCapped, state.legendaryRods, held, filter),
                SkillUpFish(*state.angler, state.fishingCapped, state.legendaryRods, held, filter)};
        }

        std::string TypedIn(const BarState& state, const std::string& key)
        {
            if (state.typed == nullptr) return {};
            const auto typed = state.typed->find(key);
            return typed == state.typed->end() ? std::string() : typed->second;
        }

        // What each part of a widget shows now, base taking whether it shows at all, its popup and its figures.
        std::vector<PartContent> PartsNow(PanelWidget widget, const BarState& state, const Settings& settings,
            WidgetContent& base)
        {
            const WidgetOptions& o = settings.Widget(widget);
            switch (widget.kind)
            {
            case BarWidget::Zone:
            {
                const ZoneRecord* zone = KnownZone(state.zone);
                const std::string_view region = ZoneRegion(zone);
                std::vector<PartContent> parts{{WidgetPart::ZoneName, ListOf(Text(ZoneTitle(state.zone)))},
                    {WidgetPart::ZoneRegion, region.empty() ? std::vector<Span>{} : ListOf(Text(std::string(region)))}};
                // Who holds its region, by their crest and by name; Jeuno's and Aht Urhgan's crests alone in their own.
                if (const Nation owner = OwnerOf(zone, state); owner != Nation::None)
                {
                    if (const GamePicture crest = NationCrest(owner); crest != GamePicture::None)
                        parts.push_back({WidgetPart::ZoneCrest, ListOf(Mark(crest))});
                    parts.push_back({WidgetPart::ZoneNation, ListOf(Colored(std::string(NationName(owner)), NationColor(owner)))});
                }
                else if (const GamePicture crest = HomeCrest(zone); crest != GamePicture::None)
                    parts.push_back({WidgetPart::ZoneCrest, ListOf(Mark(crest))});
                if (!state.mapSquare.empty() && state.mapSquare != kNoMapSquare)
                    parts.push_back({WidgetPart::ZoneCoordinates, ListOf(Text(state.mapSquare, Tone::Dim))});
                base.hasPopup = state.zone != 0;
                return parts;
            }
            case BarWidget::Weather:
            {
                // The weather now and when it ends, the zone's before the game's is known; Vana'diel's date, day, time,
                // moon and season.
                const VanaTime t = VanaAt(state.unixMs);
                const std::vector<TimedWeather> ahead = WeatherAhead(state, t);
                std::vector<PartContent> parts{{WidgetPart::WeatherIcon, {}}, {WidgetPart::WeatherName, {}},
                    {WidgetPart::VanaDate, ListOf(Text(VanaDate(t)))}, {WidgetPart::VanaDay, ListOf(WeekdayText(t))},
                    {WidgetPart::VanaTime, ListOf(HourMinuteSpan(t.hour, t.minute))},
                    {WidgetPart::VanaMoon, ListOf(Text(MoonText(t) + " " + std::to_string(t.moonPercent) + "%"))},
                    {WidgetPart::VanaSeason, ListOf(Text(SeasonName(SeasonOf(t.month))))}};
                if (state.weather || !ahead.empty())
                {
                    const Weather now = state.weather ? *state.weather : ahead.front().weather;
                    for (const Icon icon : WeatherIcons(now, o.weatherIcons))
                        parts[0].spans.push_back(Mark(icon));
                    parts[1].spans = ListOf(Text(UntilText(now, ahead)));
                }
                base.hasPopup = true;
                return parts;
            }
            case BarWidget::Target: return TargetParts(state, settings, o, base);
            case BarWidget::Currency: return CurrencyParts(state, o, base);
            case BarWidget::Bags:
            {
                const auto count = [&](int c) {
                    const std::optional<BagCount>& bag = state.bags[static_cast<size_t>(c)];
                    return ListOf(bag ? BagFill(*bag) : Text("-"));
                };
                base.hasPopup = true;
                return {{WidgetPart::BagIcon, ListOf(Mark(Icon::Bag))}, {WidgetPart::Bag1Count, count(o.bag)},
                    {WidgetPart::Bag2Count, count(o.secondBag)}, {WidgetPart::Bag1Name, ListOf(Text(ContainerName(o.bag)))},
                    {WidgetPart::Bag2Name, ListOf(Text(ContainerName(o.secondBag)))}};
            }
            case BarWidget::EarthTime:
                base.hasPopup = true;
                return {{WidgetPart::ClockIcon, ListOf(Mark(Icon::Clock))}, {WidgetPart::ClockTime,
                            o.clockZone ? ZoneClockSpans(ZoneAt(*o.clockZone, state.unixMs), o.clock24, o.clockSeconds)
                                        : ClockSpans(state.earthHour, state.earthMinute, o.clock24,
                                              o.clockSeconds ? state.earthSecond : -1)},
                    {WidgetPart::ClockServer,
                        o.clockSecondZone ? ZoneClockSpans(ZoneAt(*o.clockSecondZone, state.unixMs), o.clock24, false)
                                          : [&] {
                                                std::vector<Span> spans = ClockSpans(state.earthHour, state.earthMinute, o.clock24);
                                                spans.insert(spans.begin(), Text(LocalZoneName(state.unixMs, state.earthYear,
                                                    state.earthMonth, state.earthDay, state.earthHour, state.earthMinute) + " "));
                                                return spans;
                                            }()},
                    {WidgetPart::ClockVana, ListOf(VanaClock(state.unixMs))},
                    {WidgetPart::ClockDate,
                        ListOf(Text(DateText(o.dateFormat, CalendarDay{state.earthYear, state.earthMonth, state.earthDay})))}};
            case BarWidget::GameHelp: return {};
            case BarWidget::Performance: return PerformanceParts(state, o, base);
            case BarWidget::Job: return JobParts(state.job, o, base);
            case BarWidget::Party:
            {
                std::vector<PartContent> parts = PartyParts(state.party, base);
                parts.push_back({WidgetPart::PartyIcon, ListOf(Mark(Icon::Person))});
                return parts;
            }
            case BarWidget::StatusTimers:
                base.hasPopup = true;
            {
                // A created widget's Pinned Status buttons, each the status pinned at its rank.
                std::vector<PartContent> parts;
                for (const WidgetPart part : PartsOf(BarWidget::StatusTimers))
                {
                    const auto rank = static_cast<size_t>(part) - static_cast<size_t>(WidgetPart::StatusPin1);
                    parts.push_back({part, rank < settings.statusPins.size()
                                               ? PinnedStatus(state.statuses, settings.statusPins[rank], o.statusDisplay, o.timerFormat, o.statusActiveOnly, settings.statusIcons, o.statusBackground)
                                               : std::vector<Span>{}});
                }
                return parts;
            }
            case BarWidget::World: return WorldParts(state, o, base);
            case BarWidget::Settings: base.cog = true; return {};
            case BarWidget::PhTimers:
            case BarWidget::Update: return {};
            case BarWidget::Dps:
                return DpsParts(DpsRowsOf(state, o), state.damage != nullptr ? state.damage->Group() : DpsGroup::Alone, o.dpsDamage, base);
            case BarWidget::Skills: return SkillParts(state, o, base);
            case BarWidget::Fishing:
            {
                const FishingLists lists = FishingOf(state, o);
                return FishingParts(lists.skillUps, lists.here, state.itemName, base);
            }
            case BarWidget::HomePoint:
                base.wrap = o.wrapText;
                return {{WidgetPart::HomePointIcon, ListOf(Mark(Icon::HomePoint))},
                    {WidgetPart::HomePointName, ListOf(Text(ZoneTitle(state.homePoint)))}};
            case BarWidget::Custom:
            {
                // Its Name, then the parts of each widget it holds, as that widget's first copy shows them.
                std::vector<PartContent> parts{{WidgetPart::CustomName, o.name.empty() ? std::vector<Span>{} : ListOf(Text(o.name))}};
                std::vector<BarWidget> from;
                for (const std::vector<DesignChip>& line : o.design.lines)
                    for (const DesignChip& chip : line)
                        if (const BarWidget kind = WidgetOfPart(chip.part);
                            kind != BarWidget::Custom && std::ranges::find(from, kind) == from.end())
                            from.push_back(kind);
                for (const BarWidget kind : from)
                {
                    WidgetContent theirs;
                    std::vector<PartContent> lent = PartsNow(PanelWidget{kind}, state, settings, theirs);
                    if (theirs.idle) continue; // a Target its Visibility hides lends nothing
                    for (PartContent& part : lent)
                        parts.push_back(std::move(part));
                    base.figures = base.figures || theirs.figures;
                }
                base.hasPopup = !o.popup.rows.empty();
                return parts;
            }
            }
            return {};
        }

        WidgetContent ContentOf(PanelWidget widget, const BarState& state, const Settings& settings)
        {
            WidgetContent base;
            base.shown = Shows(settings, widget);
            const WidgetOptions& o = settings.Widget(widget);
            if (widget.kind == BarWidget::GameHelp) return WidgetContent{}; // its own bar, never a widget
            if (!base.shown) return base;
            std::vector<PartContent> parts = PartsNow(widget, state, settings, base);
            if (widget.kind == BarWidget::StatusTimers)
            {
                std::array<std::vector<Span>, kDesignLines> lines;
                const StatusDesign pinned = PinnedLines(o.pinDesign, settings.statusPins);
                for (size_t line = 0; line < lines.size(); ++line)
                    for (const uint16_t id : pinned[line])
                        AddPart(lines[line], PinnedStatus(state.statuses, id, o.statusDisplay, o.timerFormat, o.statusActiveOnly, settings.statusIcons, o.statusBackground));
                if (lines[0].empty()) std::swap(lines[0], lines[1]);
                base.title    = std::move(lines[0]);
                base.subtitle = std::move(lines[1]);
                return base;
            }
            if (widget.kind == BarWidget::PhTimers)
            {
                // The first, third and so on on top, as the Status Timers' pins are.
                std::array<std::vector<Span>, kDesignLines> lines;
                const uint32_t upColor = ToArgb(settings.palette.aggression[static_cast<int>(Nature::Placeholder)]);
                for (size_t i = 0; i < state.phTimers.size(); ++i)
                {
                    const TimerLine& timer = state.phTimers[i];
                    AddPart(lines[i % kDesignLines], ListOf(timer.up ? Colored(timer.text, upColor) : Text(timer.text)));
                }
                base.idle     = lines[0].empty();
                base.title    = base.idle ? ListOf(Text("-")) : std::move(lines[0]);
                base.subtitle = std::move(lines[1]);
                return base;
            }
            if (widget.kind == BarWidget::Update)
            {
                base.idle  = state.update.empty();
                base.icons = {Icon::Update};
                if (!base.idle) base.title = ListOf(Text(state.update));
                return base;
            }
            // The widget's icon goes beside both lines, where its Icon setting puts it.
            if (const std::optional<WidgetPart> icon = IconPartOf(widget.kind))
                if (const auto part = std::ranges::find(parts, *icon, &PartContent::part); part != parts.end())
                {
                    if (o.iconSide != IconSide::Hide)
                        for (const Span& s : part->spans)
                        {
                            if (s.icon) base.icons.push_back(*s.icon);
                            if (s.picture != GamePicture::None) base.picture = s.picture;
                        }
                    base.iconsRight = o.iconSide == IconSide::Right;
                    parts.erase(part);
                }
            // The pins decide which Pinned Status buttons show, not their switches.
            WidgetDesign design = o.design;
            for (std::vector<DesignChip>& line : design.lines)
                for (DesignChip& chip : line)
                    chip.on = ChipOn(chip);
            WidgetContent w = ComposeContent(design, std::move(parts), std::move(base));
            if (widget.kind == BarWidget::Skills && o.skillBarBottom) std::swap(w.title, w.subtitle);
            if (w.title.empty() && w.icons.empty() && !w.cog && w.picture == GamePicture::None)
            {
                // With every part off it is an empty box; Performance with no messages waiting, and Fishing and a created
                // widget with nothing to show, take no room.
                if (AnyPartOn(design))
                {
                    w.idle  = w.idle || widget.kind == BarWidget::Performance || widget.kind == BarWidget::Fishing || widget.kind == BarWidget::Custom;
                    w.title = ListOf(Text("-"));
                }
            }
            return w;
        }
    }

    bool TakesRoom(const WidgetContent& content, PanelWidget pill, std::optional<PanelWidget> settingsShown)
    {
        return content.shown && (!content.idle || settingsShown == pill);
    }

    uint32_t ElementColor(Element element) { return kElementColors[static_cast<int>(element)]; }

    Span CurrencyMark(int currency, Nation yours)
    {
        Span mark                  = Text("");
        const std::optional<int> c = ResolvedCurrency(currency, yours);
        if (!c) return mark;
        mark.coin = *c == kGilCurrency;
        mark.item = kCurrencyTable[*c].item;
        for (const Nation nation : {Nation::SanDoria, Nation::Bastok, Nation::Windurst})
            if (c == NationPoints(nation)) mark.picture = NationCrest(nation);
        return mark;
    }

    std::optional<Span> StripBagFill(const BarState& state)
    {
        return state.stripBag ? std::optional<Span>(BagFill(*state.stripBag)) : std::nullopt;
    }

    std::optional<uint32_t> GilOf(uint16_t item, uint32_t count)
    {
        return item == kGilItem ? std::optional<uint32_t>(count) : std::nullopt;
    }

    std::optional<BagCount> BagOf(uint32_t used, uint32_t max)
    {
        return max > 0 ? std::optional<BagCount>(BagCount{used, max}) : std::nullopt;
    }

    std::string ContainerName(int container)
    {
        std::string_view name = kContainerNames[std::clamp(container, 0, kContainerCount - 1)];
        if (name.starts_with(kMogWord)) name.remove_prefix(kMogWord.size());
        const size_t space = name.rfind(' ');
        if (space == std::string_view::npos || !std::isdigit(static_cast<unsigned char>(name[space + 1]))) return std::string(name);
        return std::string(name.substr(0, space)) + " (" + std::string(name.substr(space + 1)) + ")";
    }

    const std::vector<int>& BagChoices()
    {
        static const std::vector<int> choices = [] {
            std::vector<int> all{static_cast<int>(kInventory), kStorage, kMogSafe, kMogSafe2};
            for (int c = 0; c < kContainerCount; ++c)
                if (c != kTemporaryItems && std::ranges::find(all, c) == all.end()) all.push_back(c);
            return all;
        }();
        return choices;
    }

    std::optional<int> ContainerNamed(const std::string& caption)
    {
        for (int c = 0; c < kContainerCount; ++c)
            if (caption == kContainerNames[c]) return c;
        // The Items menu opens on the inventory under its own name.
        if (caption == kItemsMenu) return static_cast<int>(kInventory);
        for (const ShortCaption& shortened : kShortCaptions)
            if (caption == shortened.caption) return shortened.container;
        return std::nullopt;
    }

    bool ApplyPopupPress(Settings& settings, std::string_view press, Nation nation)
    {
        // A status's star or pin; a status taken off the favorites leaves the panel too, as only they have pins.
        for (const std::string_view kind : {kStatusFavoritePress, kStatusPinPress})
        {
            if (!press.starts_with(kind)) continue;
            const std::string number(press.substr(kind.size()));
            char* end           = nullptr;
            const unsigned long id = std::strtoul(number.c_str(), &end, 10);
            if (number.empty() || *end != '\0' || id > UINT16_MAX || *StatusName(static_cast<uint16_t>(id)) == '\0')
                return false;
            const auto status = static_cast<uint16_t>(id);
            // Every pin keeps the place it shows at in each copy, before and after the change.
            const auto place = [&] {
                for (int copy = 0; copy < CopiesOf(BarWidget::StatusTimers); ++copy)
                    PlacePins(settings.Widget(PanelWidget{BarWidget::StatusTimers, copy}).pinDesign, settings.statusPins);
            };
            std::vector<uint16_t>& list = kind == kStatusPinPress ? settings.statusPins : settings.statusFavorites;
            const auto at = std::ranges::find(list, status);
            place();
            if (at != list.end())
            {
                list.erase(at);
                if (kind == kStatusFavoritePress) std::erase(settings.statusPins, status);
            }
            else
                list.push_back(status);
            place();
            return true;
        }
        if (press.starts_with(kTrackRespawnPress))
        {
            const std::string number(press.substr(std::string_view(kTrackRespawnPress).size()));
            char* end                   = nullptr;
            const unsigned long long id = std::strtoull(number.c_str(), &end, 10);
            const MobRecord* mob        = id <= UINT32_MAX ? MobById(static_cast<uint32_t>(id)) : nullptr;
            if (number.empty() || *end != '\0' || mob == nullptr || !CanTrack(*mob)) return false;
            // Untracking takes every saved spawn of the kind, as each one tracks it.
            if (TracksKind(settings.respawnTracked, *mob))
                std::erase_if(settings.respawnTracked, [&](uint32_t saved) { return TracksKind(std::span(&saved, 1), *mob); });
            else
                settings.respawnTracked.push_back(mob->id);
            return true;
        }
        if (press.starts_with(kPopupResetPress))
        {
            const std::string number(press.substr(std::string_view(kPopupResetPress).size()));
            char* end = nullptr;
            const long slot = std::strtol(number.c_str(), &end, 10);
            if (number.empty() || *end != '\0' || slot < 0 || slot >= kPanelSlots) return false;
            settings.widgets[static_cast<size_t>(slot)].popupSpot.reset();
            return true;
        }
        if (press.starts_with(kFishSortPress))
        {
            std::istringstream words{std::string(press.substr(std::string_view(kFishSortPress).size()))};
            int slot = -1, card = -1, column = -1;
            char more = 0;
            if (!(words >> slot >> card >> column) || words >> more || slot < 0 || slot >= kPanelSlots ||
                WidgetInSlot(slot).kind != BarWidget::Fishing || card < 0 || card >= kFishCardCount || column < 0 ||
                column >= kFishColumnCount)
                return false;
            // A column comes in best first, then flips, then goes.
            std::vector<FishSortKey>& sort = settings.widgets[static_cast<size_t>(slot)].fishingSorts[static_cast<size_t>(card)];
            const auto at = std::ranges::find(sort, static_cast<FishColumn>(column), &FishSortKey::column);
            if (at == sort.end()) sort.push_back({static_cast<FishColumn>(column)});
            else if (!at->flipped) at->flipped = true;
            else sort.erase(at);
            return true;
        }
        if (press.starts_with(kCollapsePress))
        {
            const std::string key(press.substr(std::string_view(kCollapsePress).size()));
            if (key.empty() || key.find(' ') != std::string::npos) return false;
            if (const auto at = std::ranges::find(settings.collapsedSections, key); at != settings.collapsedSections.end())
                settings.collapsedSections.erase(at);
            else
                settings.collapsedSections.push_back(key);
            return true;
        }
        if (!press.starts_with(kFavoritePress)) return false;
        const std::string key(press.substr(std::string_view(kFavoritePress).size()));
        if (!CurrencyOfKey(key)) return false;
        // Your nation's points by their own key once it is known, so its star takes them off.
        std::vector<std::string> favorites;
        for (const std::string& held : settings.currencyFavorites)
        {
            const std::optional<int> yours = held == kYourConquestPoints ? NationPoints(nation) : std::nullopt;
            std::string named = yours ? kCurrencyTable[*yours].key : held;
            if (std::ranges::find(favorites, named) == favorites.end()) favorites.push_back(std::move(named));
        }
        if (const auto at = std::ranges::find(favorites, key); at != favorites.end())
            favorites.erase(at);
        else
            favorites.push_back(key);
        settings.currencyFavorites = std::move(favorites);
        return true;
    }

    bool WidgetShown(const Settings& settings, BarWidget widget)
    {
        bool shown = AnyCopyShown(settings, widget);
        EachShownCopy(settings, widget, [&](const WidgetOptions&) { shown = true; });
        return shown;
    }

    bool StandingsShown(const Settings& settings, const std::vector<PanelWidget>& showing)
    {
        bool shown = WidgetShown(settings, BarWidget::Zone) || PopupShows(settings, showing, BarWidget::Zone) ||
                     PopupShows(settings, showing, BarWidget::World);
        EachShownCopy(settings, BarWidget::World,
            [&](const WidgetOptions& o) {
                for (int n = 0; n < kContenderNations; ++n)
                    shown = shown || PartOn(o.design, static_cast<WidgetPart>(static_cast<int>(WidgetPart::WorldSanDoria) + n));
            });
        return shown;
    }

    bool TurnInsShown(const Settings& settings, const std::vector<PanelWidget>& showing)
    {
        bool shown = AnyCopyShown(settings, BarWidget::World) || PopupShows(settings, showing, BarWidget::World);
        EachShownCopy(settings, BarWidget::World, [&](const WidgetOptions& o) {
            shown = shown || PartOn(o.design, WidgetPart::WorldTurnIn1) || PartOn(o.design, WidgetPart::WorldTurnIn2);
        });
        return shown;
    }

    bool PopupShows(const Settings& settings, const std::vector<PanelWidget>& shown, BarWidget widget)
    {
        const PanelGroups panel = Panel(settings);
        return std::ranges::any_of(shown, [&](PanelWidget open) {
            return std::ranges::any_of(PillOf(panel, open), [&](PanelWidget w) {
                return Shows(settings, w) && (w.kind == widget || std::ranges::any_of(CardsOf(widget), [&](CardKind card) {
                    return HoldsCard(settings.Widget(w).popup, card);
                }));
            });
        });
    }

    bool CardShows(const Settings& settings, const std::vector<PanelWidget>& shown, CardKind card)
    {
        const PanelGroups panel = Panel(settings);
        return std::ranges::any_of(shown, [&](PanelWidget open) {
            return std::ranges::any_of(PillOf(panel, open), [&](PanelWidget w) {
                return Shows(settings, w) && HoldsCard(settings.Widget(w).popup, card);
            });
        });
    }

    void HoldWhileLoading(BarState& state, CharacterReadings& held, bool loaded, bool skillsSent)
    {
        if (loaded)
        {
            if (!skillsSent && state.angler && held.angler)
            {
                state.angler->skill = held.angler->skill;
                state.fishingCapped = held.fishingCapped;
            }
            if (!skillsSent && held.skills) state.skills = held.skills;
            if (!skillsSent && !state.job) state.job = held.job; // the jobs read none with the skills, for Auto's check
            // For about 3 s before a zone change, still loaded, the game reads your job's own level as 0: the last job
            // read is kept.
            if (state.job && held.job && state.job->sample.mainJob == held.job->sample.mainJob &&
                (state.job->sample.mainLevel == 0 || state.job->sample.syncedMainLevel == 0))
                state.job = held.job;
            const CharacterReadings was = std::exchange(held, {state.zone, state.weather, state.job, state.gil, state.bags, state.statuses,
                state.unixMs, state.homePoint, state.skills, state.mainWeaponSkill, state.angler, state.fishingCapped, state.legendaryRods});
            // From the zone-out, still loaded, the game reads no rod, bait or legendary rod: the last rod read is kept.
            // shortcut: a rod taken off before zoning still counts while the zone loads; read the zone-out to tell them apart.
            if (held.angler && held.angler->rod == 0 && was.angler)
            {
                held.angler->rod   = was.angler->rod;
                held.angler->bait  = was.angler->bait;
                held.legendaryRods = was.legendaryRods;
            }
            return;
        }
        const double since = static_cast<double>(state.unixMs - held.unixMs) / kMsPerSecond;
        state.zone     = held.zone;
        state.weather  = held.weather;
        state.job      = held.job;
        state.gil      = held.gil;
        state.bags     = held.bags;
        state.statuses = held.statuses;
        state.homePoint = held.homePoint;
        state.skills    = held.skills;
        state.mainWeaponSkill = held.mainWeaponSkill;
        state.angler          = held.angler;
        state.fishingCapped   = held.fishingCapped;
        state.legendaryRods   = held.legendaryRods;
        for (ActiveStatus& status : state.statuses)
            if (status.secondsLeft) status.secondsLeft = std::max(0.0, *status.secondsLeft - since);
    }

    BarNeeds NeedsOf(const Settings& settings, const std::vector<PanelWidget>& showing)
    {
        const auto shown  = [&](BarWidget widget) { return WidgetShown(settings, widget); };
        const auto opened = [&](BarWidget widget) { return PopupShows(settings, showing, widget); };
        BarNeeds needs;
        // A Clock in a zone of its own goes by the time alone, as its server line and its popup's resets do; in the
        // computer's zone, by what Windows makes of the time.
        bool zonedClock = false, localClock = false, serverClock = false;
        EachShownCopy(settings, BarWidget::EarthTime, [&](const WidgetOptions& o) {
            (o.clockZone ? zonedClock : localClock) = true;
            localClock = localClock || PartOn(o.design, WidgetPart::ClockDate); // the computer's date
            // The computer's zone is named by comparing its time with the time alone.
            const bool second = PartOn(o.design, WidgetPart::ClockServer);
            serverClock = serverClock || second || PartOn(o.design, WidgetPart::ClockVana);
            localClock  = localClock || (second && !o.clockSecondZone);
        });
        // A widget's cards read what its widget does wherever they are placed (PopupShows).
        const auto either = [&](BarWidget widget) { return shown(widget) || opened(widget); };
        needs.unixTime   = either(BarWidget::Weather) || zonedClock || serverClock ||
                           either(BarWidget::World) || opened(BarWidget::EarthTime) ||
                           opened(BarWidget::Zone); // the Zone popup counts down to the tally
        needs.localTime  = localClock;
        needs.zone       = either(BarWidget::Zone) || either(BarWidget::Weather);
        EachShownCopy(settings, BarWidget::Zone, [&](const WidgetOptions& o) {
            needs.mapSquare = needs.mapSquare || PartOn(o.design, WidgetPart::ZoneCoordinates);
        });
        EachShownCopy(settings, BarWidget::World, [&](const WidgetOptions& o) {
            needs.nearestShip = needs.nearestShip || (PartOn(o.design, WidgetPart::WorldShip) && o.worldRoute == kNearestRoute);
        });
        needs.unixTime   = needs.unixTime || needs.nearestShip;
        needs.target     = either(BarWidget::Target) || CardShows(settings, showing, CardKind::PartyControls);
        EachShownCopy(settings, BarWidget::Target, [&](const WidgetOptions& o) {
            needs.targetExp = needs.targetExp || PartOn(o.design, WidgetPart::TargetExp);
        });
        needs.gil        = either(BarWidget::Currency);
        needs.strip      = shown(BarWidget::GameHelp);
        // The Performance widget reads what its copies show on the panel, and everything for its popup.
        uint8_t perf = 0;
        EachShownCopy(settings, BarWidget::Performance, [&](const WidgetOptions& o) {
            for (int p = 0; p < kPerfPartCount; ++p)
                if (PartOn(o.design, kPerfWidgetParts[p])) perf |= PerfBit(static_cast<PerfPart>(p));
        });
        const bool perfPopup = opened(BarWidget::Performance);
        needs.conquest   = opened(BarWidget::World) || opened(BarWidget::Currency);
        needs.frames     = (perf & PerfBit(PerfPart::Fps)) != 0 || perfPopup;
        needs.skills     = either(BarWidget::Skills);
        needs.job        = either(BarWidget::Job) || needs.skills;
        needs.connection = (perf & kConnectionParts) != 0 || perfPopup;
        needs.party      = either(BarWidget::Party);
        needs.dps        = either(BarWidget::Dps);
        needs.fishing    = either(BarWidget::Fishing);
        needs.statuses   = (shown(BarWidget::StatusTimers) && !settings.statusPins.empty()) || opened(BarWidget::StatusTimers);
        needs.memory     = (perf & PerfBit(PerfPart::Memory)) != 0 || perfPopup;
        needs.cpu        = perfPopup;
        needs.linuxxi    = perfPopup;
        // Ashita counts a container's items by walking its slots, so the others wait for the popup that lists them.
        if (either(BarWidget::Bags))
        {
            needs.containers = opened(BarWidget::Bags) ? kContainerCount : 1;
            EachShownCopy(settings, BarWidget::Bags, [&](const WidgetOptions& o) {
                if (PartOn(o.design, WidgetPart::Bag1Count)) needs.containers = std::max(needs.containers, o.bag + 1);
                if (PartOn(o.design, WidgetPart::Bag2Count)) needs.containers = std::max(needs.containers, o.secondBag + 1);
            });
        }
        return needs;
    }

    WidgetContent BarWidgetContent(PanelWidget widget, const BarState& state, const Settings& settings)
    {
        return ContentOf(widget, state, settings);
    }

    std::array<PartMark, kWidgetPartCount> PartMarksNow(const std::vector<PanelWidget>& widgets, const BarState& state,
        const Settings& settings)
    {
        std::array<PartMark, kWidgetPartCount> marks;
        for (int p = 0; p < kWidgetPartCount; ++p)
            marks[static_cast<size_t>(p)] = DefaultMark(static_cast<WidgetPart>(p));
        const auto take = [&](PanelWidget widget) {
            WidgetContent base;
            for (const PartContent& part : PartsNow(widget, state, settings, base))
                if (const std::optional<PartMark> mark = MarkOf(part.spans)) marks[static_cast<size_t>(part.part)] = *mark;
        };
        for (const PanelWidget widget : widgets)
            if (widget.kind != BarWidget::Custom)
                take(widget);
            else // it offers every widget's parts
                for (int k = 0; k < static_cast<int>(BarWidget::Custom); ++k)
                    take(PanelWidget{static_cast<BarWidget>(k)});
        return marks;
    }

    namespace
    {
        // A copy's cards as its design rows them, each from its own widget's pop-out (another widget's as its first copy
        // has it), a card with nothing to show now left out of its row.
        std::vector<std::vector<PopupSection>> DesignedRows(PanelWidget widget, const std::vector<PopupSection>& own,
            const BarState& state, const Settings& settings)
        {
            std::map<BarWidget, std::vector<PopupSection>> others;
            std::vector<std::vector<PopupSection>> rows;
            const PopupDesign& popup = settings.Widget(widget).popup;
            for (const std::vector<CardKind>& design : popup.rows)
            {
                std::vector<PopupSection>& row = rows.emplace_back();
                for (const CardKind card : design)
                {
                    const BarWidget kind = WidgetOfCard(card);
                    if (kind != widget.kind && !others.contains(kind))
                        others[kind] = BarPopupContent(PanelWidget{kind}, state, settings).sections;
                    const std::vector<PopupSection>& from = kind == widget.kind ? own : others[kind];
                    const auto section = std::ranges::find(from, std::optional(card), &PopupSection::card);
                    if (section == from.end()) continue;
                    row.push_back(*section);
                    row.back().under = IsUnder(popup, card);
                }
            }
            return rows;
        }

        // Every popup of a pill's widgets, joined, each widget's cards as its design rows them: a title or card shown
        // already, as two copies of a widget have, is left out.
        PopupContent JoinedPopupContent(PanelWidget head, const BarState& state, const Settings& settings)
        {
            const std::vector<PanelWidget> pill = PillOf(Panel(settings), head);
            PopupContent joined;
            std::vector<std::vector<Span>> titles;
            std::vector<PopupSection> seen;
            for (const PanelWidget w : pill)
            {
                if (pill.size() > 1 && !ContentOf(w, state, settings).hasPopup) continue;
                PopupContent own = BarPopupContent(w, state, settings);
                if (!own.settings) return own; // Game help's, which links with nothing and has no design
                if (!own.title.empty() && std::ranges::find(titles, own.title) == titles.end())
                {
                    if (joined.title.empty())
                        joined.icon = own.icon;
                    else
                        joined.title.push_back(Text(kDot, Tone::Dim));
                    joined.title.insert(joined.title.end(), own.title.begin(), own.title.end());
                    titles.push_back(std::move(own.title));
                    if (!joined.subtitle.empty() && !own.subtitle.empty()) joined.subtitle.push_back(Text(kDot, Tone::Dim));
                    joined.subtitle.insert(joined.subtitle.end(), own.subtitle.begin(), own.subtitle.end());
                }
                for (std::vector<PopupSection>& row : DesignedRows(w, own.sections, state, settings))
                {
                    bool first = true;
                    for (PopupSection& section : row)
                    {
                        const bool under = std::exchange(section.under, false); // a copy's card is seen wherever it sits
                        if (std::ranges::find(seen, section) != seen.end()) continue;
                        seen.push_back(section);
                        section.under  = under && !first;
                        section.beside = !first && !section.under;
                        first          = false;
                        joined.sections.push_back(std::move(section));
                    }
                }
            }
            return joined;
        }
    }

    std::vector<Icon> WeatherIcons(Weather weather, CustomIcons use)
    {
        const std::optional<Icon> game = WeatherIcon(weather);
        if (use == CustomIcons::Always || (use == CustomIcons::NoVanilla && !game))
            return {kCustomWeather[std::clamp(static_cast<int>(weather), 0, kWeatherCount - 1)]};
        if (!game) return {};
        return std::vector<Icon>(IsDoubleWeather(weather) ? 2 : 1, *game);
    }

    std::optional<PanelWidget> ApplyWidgetPress(Settings& settings, std::string_view press)
    {
        for (const std::string_view kind : {kWidgetClonePress, kWidgetRemovePress})
        {
            if (!press.starts_with(kind)) continue;
            const std::string number(press.substr(kind.size()));
            char* end         = nullptr;
            const long slot   = std::strtol(number.c_str(), &end, 10);
            if (number.empty() || *end != '\0' || slot < 0 || slot >= kPanelSlots) return std::nullopt;
            const PanelWidget widget = WidgetInSlot(static_cast<int>(slot));
            if (kind == kWidgetClonePress) return HasCopies(widget.kind) ? CloneWidget(settings, widget) : std::nullopt;
            if (IsFirstCopy(widget) || !Placed(settings.barSections, widget)) return std::nullopt;
            RemoveWidgetCopy(settings, widget);
            // A created widget has no first copy: its own settings, gone from the panel, close.
            return widget.kind == BarWidget::Custom ? widget : PanelWidget{widget.kind};
        }
        return std::nullopt;
    }

    std::string CollapseKey(PanelWidget head, std::string_view heading)
    {
        heading = CardKey(heading);
        std::string key = PanelWidgetName(head) + ".";
        for (const char c : heading)
            key += c == ' ' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return key;
    }

    PopupContent PanelPopupContent(PanelWidget head, const BarState& state, const Settings& settings)
    {
        PopupContent content = JoinedPopupContent(head, state, settings);
        for (PopupSection& section : content.sections)
        {
            if (section.heading.empty()) continue;
            const std::string key = CollapseKey(head, section.heading);
            section.collapsePress = kCollapsePress + key;
            section.collapsed     = std::ranges::find(settings.collapsedSections, key) != settings.collapsedSections.end();
        }
        if (HasCopies(head.kind)) content.clonePress = kWidgetClonePress + std::to_string(SlotOf(head));
        if (!IsFirstCopy(head)) content.removePress = kWidgetRemovePress + std::to_string(SlotOf(head));
        if (settings.Widget(head).popupSpot) content.resetPress = kPopupResetPress + std::to_string(SlotOf(head));
        return content;
    }

    PopupContent PreviewPopupContent(PanelWidget head, const BarState& state, const Settings& settings)
    {
        if (state.target != nullptr) return PanelPopupContent(head, state, settings);
        // Alive and unchecked, as the tracker fills a mob it sees with your level unknown.
        static const ActorInfo mob = [] {
            ActorInfo a;
            a.kind     = EntityKind::Mob;
            a.alive    = true;
            a.serverId = kPreviewMob;
            a.index    = kPreviewMob & kTargetIndexBits;
            a.mob      = MobById(kPreviewMob);
            a.level    = MakeLabel(a.mob, nullptr, 0);
            std::snprintf(a.name, sizeof(a.name), "%s", a.mob->name);
            EntityState& st = a.state;
            st.kind       = EntityKind::Mob;
            st.alive      = true;
            st.classified = Classify(a.mob, 0, PlayerState{});
            st.nature     = NatureOf(st.classified, false);
            st.row        = MobRowOf(st.nature, false, false, true);
            st.toughness  = a.level.shade;
            return a;
        }();
        BarState previewed = state;
        previewed.target   = &mob;
        return PanelPopupContent(head, previewed, settings);
    }

    PopupContent BarPopupContent(PanelWidget widget, const BarState& state, const Settings& settings)
    {
        PopupContent popup;
        const WidgetOptions& o = settings.Widget(widget);
        switch (widget.kind)
        {
        case BarWidget::Zone:
        {
            const ZoneRecord* zone = KnownZone(state.zone);
            const std::string_view region = ZoneRegion(zone);
            popup.title = ListOf(Text(ZoneTitle(state.zone)));
            // A zone past the data has its number for a title already.
            if (zone != nullptr && o.zoneId) popup.title.push_back(Text(" (Zone #" + std::to_string(state.zone) + ")", Tone::Dim));
            if (!region.empty()) popup.subtitle = ListOf(Text(std::string(region), Tone::Dim));
            if (InConquest(zone) && state.shares)
            {
                PopupSection influence = Section(CardKind::ZoneInfluence, "Influence");
                const Nation owner = OwnerOf(zone, state);
                // The tally gives the region only to one strictly ahead; shares come largest first.
                const RegionShares& shares = *state.shares;
                const Nation leader = shares[0].percent > shares[1].percent ? shares[0].nation : Nation::None;
                for (const RegionShare& share : shares)
                {
                    PopupRow row = Labeled(Colored(NationName(share.nation), NationColor(share.nation)),
                        Text(std::to_string(share.percent) + "%"));
                    PopupCell& nation = row.cells[0];
                    nation.star       = share.nation == owner;
                    nation.leads      = share.nation == leader;
                    nation.picture    = NationCrest(share.nation);
                    if (nation.star) nation.tip.push_back(ListOf(Text(kHolderTip)));
                    if (nation.leads) nation.tip.push_back(ListOf(Text(kLeaderTip)));
                    influence.rows.push_back(std::move(row));
                }
                influence.rows.push_back(Labeled("Tally in", Text(SpanText(SecondsToTally(state.unixMs)))));
                popup.sections.push_back(std::move(influence));
            }
            // A ship is in no region, nor is every ship's shop.
            if (zone == nullptr || zone->region == kUnknownRegion) break;
            const auto inRegion = [&](uint16_t id) {
                const ZoneRecord* there = KnownZone(id);
                return there != nullptr && there->region == zone->region;
            };
            if (state.friends != nullptr)
            {
                // Friends playing in the region, by name, each with their zone as the game's list last had it.
                std::vector<const FriendEntry*> here;
                for (const FriendEntry& f : *state.friends)
                    if (f.playing && inRegion(f.zone)) here.push_back(&f);
                std::ranges::sort(here, {}, [](const FriendEntry* f) { return FriendName(*f); });
                if (!here.empty())
                {
                    constexpr int kFriendColumns = 2;
                    PopupSection players = Section(CardKind::ZoneFriends, "Nearby Friends");
                    PopupRow grid        = Grid(kFriendColumns, here.size() * kFriendColumns);
                    for (const FriendEntry* f : here)
                    {
                        grid.cells.push_back(Cell(Text(FriendName(*f))));
                        grid.cells.push_back(Cell(Text(ZoneTitle(f->zone), Tone::Dim)));
                    }
                    ScrollsBy(grid, state, "Zone/Friends");
                    players.rows.push_back(std::move(grid));
                    popup.sections.push_back(std::move(players));
                }
            }
            PopupRow sailings{RowKind::Grid, kTravelColumns, {}};
            for (const TravelRoute& route : TravelRoutes())
                if (route.region == zone->region) AddSailing(sailings, route, route.leg, state.unixMs);
            if (!sailings.cells.empty())
            {
                PopupSection travel = Section(CardKind::ZoneTravel, "Travel");
                sailings.trailing   = true;
                ScrollsBy(sailings, state, "Zone/Travel");
                travel.rows.push_back(std::move(sailings));
                popup.sections.push_back(std::move(travel));
            }
            PopupRow hours = Grid(kWorldGuildColumns, 0);
            for (const GuildShop& shop : GuildShops())
                if (shop.region == zone->region)
                    AddShopHours(hours, shop, state.unixMs, ListOf(Text(shop.guild), Text(kDot, Tone::Dim), ShopPlace(shop)));
            if (!hours.cells.empty())
            {
                PopupSection shops = Section(CardKind::ZoneShops, "Shop Hours");
                ScrollsBy(hours, state, "Zone/Shop Hours");
                shops.rows.push_back(std::move(hours));
                popup.sections.push_back(std::move(shops));
            }
            break;
        }
        case BarWidget::Weather:
        {
            const VanaTime t = VanaAt(state.unixMs);
            const std::vector<TimedWeather> ahead = WeatherAhead(state, t);
            const auto iconOf = [&](Weather weather) {
                const std::vector<Icon> icons = WeatherIcons(weather, o.weatherIcons);
                return icons.empty() ? std::nullopt : std::optional(icons.front());
            };
            // The weather now for a title, with its icon and when it ends.
            if (state.weather || !ahead.empty())
            {
                const Weather now = state.weather ? *state.weather : ahead.front().weather;
                popup.title = ListOf(Text(UntilText(now, ahead)));
                popup.icon  = iconOf(now);
            }
            // Today, by Vana'diel's date: the day and time, the zone's weathers today, then the moon and the season, each with what is next.
            PopupSection day = Section(CardKind::WeatherToday, "Today (" + VanaDate(t) + ")", ListOf(Line(Cell(ListOf(WeekdayText(t),
                Text(" " + HourMinute(t.hour, t.minute)),
                Text(" (Next Day in " + Countdown(SecondsToNextDay(state.unixMs)) + ")", Tone::Dim))))));
            // Its weathers in order, each with when it starts, a slash between those on a line.
            const std::vector<TimedWeather> today = WeatherOf(state, DayStartMs(t.day), DayStartMs(t.day + 1));
            for (size_t i = 0; i < today.size(); ++i)
            {
                if (i % kForecastWeathers == 0)
                    day.rows.push_back(PopupRow{RowKind::Line, 0, {}});
                else
                    day.rows.back().cells.push_back(Cell(Text("/", Tone::Dim)));
                day.rows.back().cells.push_back(Cell(Text(StartingText(today[i])), iconOf(today[i].weather)));
            }
            day.rows.push_back(Line(Cell(ListOf(Text(MoonText(t) + ", " + std::to_string(t.moonPercent) + "%"),
                Text(" (Next Phase in " + Countdown(SecondsToNextPhase(state.unixMs)) + ")", Tone::Dim)))));
            const Season season = SeasonOf(t.month);
            day.rows.push_back(Line(Cell(ListOf(Text(SeasonName(season)), Text(" (" + std::string(SeasonName(NextSeason(season))) +
                " in " + Countdown(SecondsToNextSeason(state.unixMs)) + ")", Tone::Dim)))));
            // The days after it, beside it: each day and its weathers in order, each with when it starts.
            constexpr int kColumns = kForecastWeathers + 1;
            PopupRow grid = Grid(kColumns, (kForecastDays - 1) * kColumns);
            for (uint32_t d = 1; d < kForecastDays; ++d)
            {
                const std::vector<TimedWeather> later = WeatherOf(state, DayStartMs(t.day + d), DayStartMs(t.day + d + 1));
                const int weekday = (t.weekday + static_cast<int>(d)) % kVanaDaysPerWeek;
                const std::string name = WeekdayName(weekday);
                for (size_t first = 0; first == 0 || first < later.size(); first += kForecastWeathers)
                {
                    PopupCell named = first == 0 ? Cell(Colored(d == 1 ? name + " (Tomorrow)" : name,
                                                        ElementColor(WeekdayElement(weekday))))
                                                 : PopupCell{};
                    named.align = Align::Right;
                    grid.cells.push_back(std::move(named));
                    for (size_t c = first; c < first + kForecastWeathers; ++c)
                    {
                        PopupCell weather;
                        if (c < later.size()) weather = Cell(Text(StartingText(later[c])), iconOf(later[c].weather));
                        weather.align = Align::Left;
                        grid.cells.push_back(std::move(weather));
                    }
                }
            }
            // Zone 0 is the data's "unknown": the heading names no zone for it.
            const ZoneRecord* zone = state.zone != 0 ? ZoneById(state.zone) : nullptr;
            PopupSection forecast = Section(CardKind::WeatherForecast,
                zone != nullptr ? "Weather Forecast (" + std::string(zone->name) + ")" : "Weather Forecast", ListOf(std::move(grid)));
            popup.sections  = ListOf(std::move(day), std::move(forecast), ByElement(state, t.day));
            break;
        }
        case BarWidget::Target: return TargetPopup(state, settings);
        case BarWidget::Currency: return CurrencyPopup(state, settings);
        case BarWidget::Bags:
        {
            popup.title   = ListOf(Text("Inventory"));
            PopupRow grid = Grid(kBagColumns, kBagColumns * kContainerCount);
            grid.roomy    = true;
            for (int c = 0; c < kContainerCount; ++c)
            {
                if (c == kTemporaryItems) continue;
                // Storage shows before its furniture gives it room. The server gives Mog Safe 2 its room before the
                // second floor is open: only what is in it says it can be used.
                const std::optional<BagCount> bag = c == kStorage && !state.bags[c] ? std::optional(BagCount{}) : state.bags[c];
                if (!bag || (c == kMogSafe2 && bag->used == 0)) continue;
                grid.cells.push_back(Cell(Text(ContainerName(c))));
                grid.cells.push_back(Cell(BagFill(*bag)));
            }
            popup.sections = ListOf(Section(CardKind::BagsList, "", ListOf(std::move(grid))));
            break;
        }
        case BarWidget::EarthTime:
        {
            CalendarDay day{state.earthYear, state.earthMonth, state.earthDay};
            int hour = state.earthHour, minute = state.earthMinute, second = state.earthSecond;
            if (o.clockZone)
            {
                const ZoneTime there = ZoneAt(*o.clockZone, state.unixMs);
                day = CalendarDay{there.year, there.month, there.day}, hour = there.hour, minute = there.minute,
                second = there.second;
            }
            popup.title = ListOf(Text(DateTimeTitle(day, hour, minute, o.clockSeconds ? second : -1, o.clock24)));
            popup.sections = ListOf(ServerTimeRows(state.unixMs));
            break;
        }
        case BarWidget::GameHelp:
            return GameHelpPopup(state.strip, StripBagFill(state));
        case BarWidget::Performance:
            return PerformancePopup(state);
        case BarWidget::Job:
            return JobPopup(state.job);
        case BarWidget::Party:
            return PartyPopup(state.party, state.partyLeads, state.target != nullptr, state.partyArmed);
        case BarWidget::StatusTimers:
            return StatusTimersPopup(state.statuses, settings.statusFavorites, settings.statusPins, settings.statusIcons, o.statusBackground,
                ScrolledBy(state, kBuffsKey), ScrolledBy(state, kDebuffsKey));
        case BarWidget::World:
            return WorldPopup(state, settings.guildTab);
        case BarWidget::Settings:
        case BarWidget::PhTimers:
        case BarWidget::Update: break;
        case BarWidget::Fishing:
        {
            const FishingLists lists = FishingOf(state, o);
            const std::string search = TypedIn(state, kFindFishKey);
            std::vector<FishRow> found;
            if (state.angler && !search.empty())
                found = FindFish(*state.angler, state.fishingCapped, state.legendaryRods,
                    [&](uint16_t item) { return NameHolds(state.itemName, item, search); }, FishFilter{o.fishingBait, o.fishingRod});
            return FishingPopup(lists.here, lists.skillUps, std::move(found), search, o.fishingBaits, o.fishingSorts,
                SlotOf(widget), state.itemName,
                {ScrolledBy(state, FoundFishKey(search)), ScrolledBy(state, kFishHereKey), ScrolledBy(state, kSkillUpsKey)}, state.ahPrice);
        }
        case BarWidget::Dps: return DpsPopup(DpsRowsOf(state, o));
        case BarWidget::Skills: return SkillsPopup(state, o);
        case BarWidget::HomePoint:
            popup.title = ListOf(Text("Home Point")); // its settings pop-out's
            break;
        case BarWidget::Custom:
            if (!o.name.empty()) popup.title = ListOf(Text(o.name));
            break;
        }
        return popup;
    }
}
