#include "settings.h"

#include "argb.h"
#include "cursor_picture.h"
#include "default_settings.h"
#include "fish_pool.h"
#include "fonts.h"
#include "game_font.h"
#include "ini_text.h"
#include "markup.h"
#include "pointer_keys.h"
#include "utf16.h"
#include "world_info.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <sstream>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>

namespace headsup
{
    namespace
    {
        struct BoolKey
        {
            const char* key;
            bool Settings::*field;
        };
        constexpr const char* kEnabledKey = "enabled"; // in every file any build saved: what tells a file from none
        constexpr BoolKey kBools[] = {{kEnabledKey, &Settings::enabled}, {"autoSave", &Settings::autoSave}, {"phTimers", &Settings::phTimers},
            {"phTimersInvisible", &Settings::phTimersInvisible}, {"phTimersNameHidden", &Settings::phTimersNameHidden},
            {"scaleWithDistance", &Settings::scaleWithDistance},
            {"fixPointer", &Settings::fixPointer}, {"lockCursor", &Settings::lockCursor}, {"countYourAccuracy", &Settings::countAccuracy}, {"showBar", &Settings::showBar},
            {"hideHelpBar", &Settings::hideHelpBar}, {"hideNetstat", &Settings::hideNetstat},
            {"hidePanelChatExpanded", &Settings::hidePanelChatExpanded},
            {"screenshotHidesGame", &Settings::screenshotHidesGame},
            {"stackNames", &Settings::stackNames}, {"stackLine", &Settings::stackLine}, {"snapInRange", &Settings::snapInRange}, {"forceVanillaText", &Settings::forceVanillaText}, {"hideInEvent", &Settings::hideInEvent},
            {"setupDone", &Settings::setupDone},
            {"debugMode", &Settings::debugMode},
            {"logging", &Settings::logging},
            {"nameplates", &Settings::nameplates}, {"outlines", &Settings::outlines},
            {"outlineFadeIn", &Settings::outlineFadeIn}, {"cursorFloat", &Settings::cursorFloat},
            {"autoCheck", &Settings::autoCheck}, {"lookUpPlayers", &Settings::lookUpPlayers},

            {"fishBarDraggable", &Settings::fishBarDraggable}, {"fishBarCatches", &Settings::fishBarCatches},
            {"fishBarBackground", &Settings::fishBarBackground},
            {"fishCase", &Settings::fishCase}, {"fishCaseBackground", &Settings::fishCaseBackground},
            {"noticeBar", &Settings::noticeBar},
            {"friendNoticeOnline", &Settings::friendNoticeOnline}, {"friendNoticeOffline", &Settings::friendNoticeOffline},
            {"partyNotice", &Settings::partyNotice}, {"partyNoticeButtons", &Settings::partyNoticeButtons},
            {"fishColorByCatch", &Settings::fishColorByCatch}, {"blueMagic", &Settings::blueMagic},
            {"combatPopupWords", &Settings::combatPopupWords},
            {"combatPopupLabels", &Settings::combatPopupLabels},
            {"combatPopupCustomColors", &Settings::combatPopupCustomColors},
            {"combatPopupSkillchainNames", &Settings::combatPopupSkillchainNames},
            {"combatPopupRightAway", &Settings::combatPopupRightAway},
            {"moveGameHelp", &Settings::moveGameHelp}, {"helpBarBackground", &Settings::helpBarBackground},
            {"helpBarFullWidth", &Settings::helpBarFullWidth}, {"helpBarShrink", &Settings::helpBarShrink},
            {"widgetBackground", &Settings::widgetBackground}};

        // Whole numbers are stored as floats, like every other number in settings.ini.
        struct IntKey
        {
            const char* key;
            int Settings::*field;
            int lo, hi;
            int step = 1;
        };
        constexpr int kOldThemePadding = -1;
        constexpr const char* kOldSectionRoundingKey = "sectionRounding"; // the pop-outs' own, before Section Rounding
        constexpr int kOldDefaultSectionRounding     = 10; // pixels
        constexpr IntKey kInts[] = {{"smoothness", &Settings::smoothness, kMinSmoothness, kMaxSmoothness},
            {"outlineThickness", &Settings::outlineThickness, kMinOutlineThickness, kMaxOutlineThickness, kPercentStep},
            {"outlineOpacity", &Settings::outlineOpacity, kMinOpacity, kMaxOpacity, kPercentStep},
            {"menuOpacity", &Settings::menuOpacity, kMinMenuOpacity, kMaxOpacity, kPercentStep},
            {"pointerSize", &Settings::pointerSize, kMinPointerSize, kMaxPointerSize, kPercentStep},
            {"cursorRaise", &Settings::cursorRaise, -kMaxCursorRaise, kMaxCursorRaise},
            {"nameRaise", &Settings::nameRaise, kMinNameRaise, kMaxNameRaise},
            {"elementWeakRank", &Settings::elementWeakRank, kNoWeakRank, kMaxWeakRank},
            {"elementResistRank", &Settings::elementResistRank, kMinResistRank, kNoResistRank},
            {"maxElements", &Settings::maxElements, 0, kElementCount},
            {"barHeight", &Settings::barHeight, kMinBarHeight, kMaxBarHeight},
            {"barIconScale", &Settings::barIconScale, kMinIconScale, kMaxIconScale, kPercentStep},
            {"barWidgetSpacing", &Settings::barWidgetSpacing, 0, kMaxWidgetSpacing},
            {"barWidgetPadding", &Settings::barWidgetPadding, 0, kMaxWidgetPadding},
            {"barRounding", &Settings::barRounding, 0, kMaxRounding},
            {"widgetRounding", &Settings::widgetRounding, 0, kMaxRounding},
            {"popupRounding", &Settings::popupRounding, 0, kMaxRounding},
            {"contentRounding", &Settings::contentRounding, kUseWindowRounding, kMaxRounding},
            {"helpBarRounding", &Settings::helpBarRounding, kThemeRounding, kMaxRounding},
            {"panelSeparators", &Settings::panelSeparators, 0, kAllSeparators},
            {"helpBarTextSize", &Settings::helpBarTextSize, kAutoBarTextSize, kMaxBarTextSize},
            {"helpBarWidth", &Settings::helpBarWidth, kMinHelpBarWidth, kMaxHelpBarWidth},
            {"helpBarHeight", &Settings::helpBarHeight, kAutoHelpBarHeight, kMaxHelpBarHeight},
            {"fishBarHeight", &Settings::fishBarHeight, kMinFishBarHeight, kMaxFishBarHeight},
            {"fishSpentOpacity", &Settings::fishSpentOpacity, kMinOpacity, kMaxOpacity},
            {"fishBarTextSize", &Settings::fishBarTextSize, kMinFishTextSize, kMaxFishTextSize},
            {"baseSize", &Settings::baseSize, kMinTextSize, kMaxTextSize},
            {"baseIconSize", &Settings::baseIconSize, kMinTextSize, kMaxTextSize},
            {"pearlOutline", &Settings::pearlOutline, 0, kMaxPearlOutline, kPercentStep},
            {"scaleMin", &Settings::scaleMin, kMinSizePercent, kMaxSizePercent, kPercentStep},
            {"scaleMax", &Settings::scaleMax, kMinSizePercent, kMaxSizePercent, kPercentStep},
            {"timerPercent", &Settings::timerPercent, kMinSizePercent, kMaxSizePercent, kPercentStep},
            {"phUpMinutes", &Settings::phUpMinutes, 0, kMaxUpMinutes},
            {"screenshotKey", &Settings::screenshotKey, 0, UINT8_MAX},
            {"menuX", &Settings::menuX, -kMaxMenuSide, kMaxMenuSide}, // dragged partly off the screen's left
            {"menuY", &Settings::menuY, 0, kMaxMenuSide}, {"menuWidth", &Settings::menuWidth, 0, kMaxMenuSide},
            {"menuHeight", &Settings::menuHeight, 0, kMaxMenuSide},
            {"fishBarWidth", &Settings::fishBarWidth, kMinFishBarWidth, kMaxFishBarWidth},
            {"fishBarX", &Settings::fishBarX, kFishBarUnplaced, kMaxFishBarPlace},
            {"fishBarY", &Settings::fishBarY, kFishBarUnplaced, kMaxFishBarPlace},
            {"fishCaseAcross", &Settings::fishCaseAcross, kFishBarUnplaced, kCasePlaceWhole},
            {"fishCaseDown", &Settings::fishCaseDown, kFishBarUnplaced, kCasePlaceWhole},
            {"fishCaseScale", &Settings::fishCaseScale, kMinCaseScale, kMaxCaseScale},
            {"combatPopupTextSize", &Settings::combatPopupSize, kMinCombatPopupSize, kMaxCombatPopupSize},
            {"combatPopupFontWeight", &Settings::combatPopupFontWeight, std::ranges::min(kPopupFontWeights),
                std::ranges::max(kPopupFontWeights)},
            {"combatPopupHeight", &Settings::combatPopupHeight, 0, kMaxCombatPopupHeight},
            {"combatPopupSpread", &Settings::combatPopupSpread, 0, kMaxCombatPopupSpread},
            {"combatPopupOutline", &Settings::combatPopupOutline, kMinCombatPopupOutline, kMaxCombatPopupOutline},
            {"combatPopupY", &Settings::combatPopupY, -kMaxCombatPopupNudge, kMaxCombatPopupNudge},
            {"noticeWidth", &Settings::noticeWidth, kFlexibleNoticeWidth, kMaxNoticeWidth},
            {"noticeHeight", &Settings::noticeHeight, kFlexibleNoticeHeight, kMaxNoticeHeight},
            {"noticeRounding", &Settings::noticeRounding, kUseWindowRounding, kMaxRounding},
            {"noticeVolume", &Settings::noticeVolume, 0, kMaxNoticeVolume, kPercentStep},
            {"noticeSeconds", &Settings::noticeSeconds, kMinNoticeSeconds, kMaxNoticeSeconds},
            {"noticeMost", &Settings::noticeMost, kMinNoticeMost, kMaxNoticeMost},
            {"noticeAcross", &Settings::noticeAcross, kFishBarUnplaced, kCasePlaceWhole},
            {"noticeDown", &Settings::noticeDown, kFishBarUnplaced, kCasePlaceWhole},
            {"friendNoticeVolume", &Settings::friendNoticeVolume, 0, kMaxNoticeVolume, kPercentStep},
            {"partyNoticeVolume", &Settings::partyNoticeVolume, 0, kMaxNoticeVolume, kPercentStep},
            {"barY", &Settings::barY, 0, kMaxBarY},
            {"barWidth", &Settings::barWidth, kMinBarWidth, kMaxBarWidth},
            {"barX", &Settings::barX, 0, kMaxBarX},
            {"helpBarX", &Settings::helpBarX, -kMaxHelpBarOffset, kMaxHelpBarOffset},
            {"helpBarY", &Settings::helpBarY, -kMaxHelpBarOffset, kMaxHelpBarOffset}};

        // Numbers whose meaning changed and whose key changed with it: saved and bounded as the rest, and read through
        // Rebased.
        constexpr const char* kCursorWidthKey = "cursorWidth", *kCursorHeightKey = "cursorHeight";
        constexpr const char* kCursorEdgeKey  = "cursorOutlineThickness";
        constexpr const char* kMenuFontSizeKey = "menuFontSize";
        constexpr const char* kOldMenuScaleKey = "menuScale"; // a percent of Ashita's own font size
        constexpr float kOldMinMenuScale = 70.0f, kOldMaxMenuScale = 160.0f; // percent, the old key's range
        // Ashita's own font size, which the window's old size was a percent of: GetFontSize() in the game, 2026-10-14.
        constexpr float kAshitaFontPixels = 18.0f;
        constexpr const char* kWindowRoundingKey = "windowRounding", *kThemeSectionRoundingKey = "themeSectionRounding";
        constexpr IntKey kRebasedInts[] = {{kCursorWidthKey, &Settings::cursorWidth, kMinCursorSide, kMaxCursorSide},
            {kWindowRoundingKey, &Settings::windowRounding, 0, kMaxRounding},
            {kThemeSectionRoundingKey, &Settings::themeSectionRounding, kUseWindowRounding, kMaxRounding},
            {kMenuFontSizeKey, &Settings::menuFontSize, kMinMenuFontSize, kMaxMenuFontSize},
            {kCursorHeightKey, &Settings::cursorHeight, kMinCursorSide, kMaxCursorSide},
            {kCursorEdgeKey, &Settings::cursorOutlineThickness, kMinCursorEdge, kMaxCursorEdge, kPercentStep}};
        constexpr const char* kCursorStyleKey = "cursorStyle";
        constexpr const char* kCursorFileKey  = "cursorFile";
        const char* const kCursorStyleNames[kCursorStyleCount] = {"vanilla", "triangle", "feather", "chocobo", "file"};
        constexpr const char* kPointerIconKey        = "pointerIcon";
        constexpr const char* kPointerFileKey        = "pointerFile";
        constexpr const char* kOldChocoboPointerKey  = "chocoboPointer";
        const char* const kPointerIconNames[kPointerIconCount] = {"vanilla", "chocobo", "file"};
        // Before it had a style the cursor was on or off, and Phoenix's feather or an arrow.
        constexpr const char* kOldReplaceCursorKey = "replaceCursor";
        constexpr const char* kOldCursorFeatherKey = "cursorFeather";
        constexpr const char* kOldCursorSizeKey    = "cursorSize";    // its height in pixels, its width its shape's
        constexpr const char* kOldCursorOutlineKey = "cursorOutline"; // percent, of twice the edge
        constexpr float kCursorEdgeRebase          = 2.0f;
        constexpr std::string_view kPathCharacters = "\\/:";

        struct FloatKey
        {
            const char* key;
            float Settings::*field;
            float lo, hi;
        };
        constexpr FloatKey kFloats[] = {{"maxDistance", &Settings::maxDistance, kMinOutlineDistance, kMaxOutlineDistance},
            {"barFontRatio", &Settings::barFontRatio, kMinFontRatio, kMaxFontRatio},
            {"barLineSeparation", &Settings::barLineSeparation, kMinLineSeparation, kMaxLineSeparation},
            {"popupTextScale", &Settings::popupTextScale, kMinPopupScale, kMaxPopupScale},
            {"spellReachScale", &Settings::spellReachScale, kMinSpellReachScale, kMaxSpellReachScale},
            {"popupWidthScale", &Settings::popupWidthScale, kMinPopupBoxScale, kMaxPopupBoxScale},
            {"popupHeightScale", &Settings::popupHeightScale, kMinPopupBoxScale, kMaxPopupBoxScale},
            {"combatPopupDuration", &Settings::combatPopupDuration, kMinCombatPopupDuration, kMaxCombatPopupDuration},
            {"combatPopupFade", &Settings::combatPopupFade, kMinCombatPopupFade, kMaxCombatPopupFade},
            {"noticeFade", &Settings::noticeFade, kMinNoticeFade, kMaxNoticeFade}};

        struct ColorKey
        {
            const char* key;
            Color Settings::*field;
        };
        constexpr ColorKey kColors[] = {{"weakBadgeColor", &Settings::weakBadgeColor},
            {"resistBadgeColor", &Settings::resistBadgeColor}, {"rankBadgeColor", &Settings::rankBadgeColor},
            {"immuneBadgeColor", &Settings::immuneBadgeColor}, {"fishSmallColor", &Settings::fishSmallColor},
            {"fishLargeColor", &Settings::fishLargeColor}, {"fishItemColor", &Settings::fishItemColor},
            {"fishMonsterColor", &Settings::fishMonsterColor}, {"fishLineColor", &Settings::fishLineColor},
            {"fishRodColor", &Settings::fishRodColor}, {"blueMagicColor", &Settings::blueMagicColor},
            {"combatPopupOutlineColor", &Settings::combatPopupOutlineColor}};
        // The edge's custom color is under the keys the edge's one color had. The cursor's own cannot be under
        // cursorColor, where a file from before the designer holds the target's color.
        constexpr const char* kCursorEdgePickKey = "cursorEdgeColor";
        constexpr const char* kCursorPickKey     = "cursorPick";
        // By PopupType.
        constexpr const char* kCombatPopupColorKeys[kPopupTypeCount] = {"combatPopupDealtColor", "combatPopupTakenColor",
            "combatPopupRecoveryColor", "combatPopupMissColor", "combatPopupCriticalColor", "combatPopupBurstColor",
            "combatPopupSkillchainColor", "combatPopupSpellColor", "combatPopupBuffColor", "combatPopupDebuffColor"};
        // By PopupType, in the combatPopupColumns key: its columns' kinds left to right, " | " between columns.
        constexpr const char* kPopupTypeNames[kPopupTypeCount] = {"dealt", "taken", "recovery", "miss", "critical", "burst",
            "skillchain", "spell", "buff", "debuff"};
        // By PopupLanding: its columns and, a hex of PopupType bits, the kinds it shows.
        constexpr const char *kCombatPopupColumnsKey = "combatPopupColumns", *kCombatPopupShownKey = "combatPopupShown";
        constexpr std::pair<const char*, bool PopupFilter::*> kCombatPopupVisibilityKeys[] = {
            {"combatPopupOnSelf", &PopupFilter::onSelf}, {"combatPopupOnMobsByYou", &PopupFilter::onMobsByYou},
            {"combatPopupOnMobsByOthers", &PopupFilter::onMobsByOthers}, {"combatPopupOnPlayers", &PopupFilter::onPlayers}};
        // By PopupShowRow: the targets it pops on, a hex of PopupTarget bits.
        constexpr const char* kCombatPopupShowKeys[kPopupRowCount] = {"combatPopupShowDamage", "combatPopupShowCritical",
            "combatPopupShowBurst", "combatPopupShowSkillchain", "combatPopupShowSpell", "combatPopupShowMiss",
            "combatPopupShowRecovery", "combatPopupShowBuffs", "combatPopupShowDebuffs"};
        constexpr const char* kCombatPopupOnEnemiesKey = "combatPopupOnEnemies";
        const char* const kPopupActorsNames[kPopupActorsCount] = {"yours", "party", "everyone"};
        constexpr const char* kCombatPopupModeKey = "combatPopupMode";
        const char* const kPopupModeNames[kPopupModeCount] = {"hidden", "vanilla", "headsup"};

        constexpr const char* kBadgeFontKey = "badgeFontName";
        constexpr const char* kRankDisplayKey = "rankDisplay";
        const char* const kRankDisplayNames[kRankDisplayCount] = {"rank", "increased", "total"};
        // Before the chances a badge's rank read as the skillchain table's percent unless this was on.
        constexpr const char* kOldShowRanksKey = "showRanks";
        constexpr const char* kBarTitleFontKey = "barTitleFont";
        constexpr const char* kBarTextFontKey  = "barTextFont";
        // Saved files from before the cursor scaled on its own, when it scaled with the names, take the names'.
        constexpr const char* kScaleCursorKey = "scaleCursor";
        constexpr const char* kKeepPointerKey = "keepPointerKeys"; // hex virtual-key codes, a space apart
        constexpr const char* kCurrencyFavoritesKey = "currencyFavorites"; // kCurrencyTable's keys, a space apart
        constexpr const char* kNoCurrencies = "none"; // an emptied list, which a reader may take an empty value as no key for
        constexpr const char* kCollapsedKey = "popupCollapsed"; // the collapsed pop-out cards' keys, a space apart
        constexpr const char* kStatusFavoritesKey = "statusFavorites", *kStatusPinsKey = "statusPins"; // status ids
        constexpr const char* kRespawnTrackedKey = "respawnTracked"; // mob server ids, a space apart

        std::string SpaceApart(const std::vector<std::string>& words)
        {
            std::string text;
            for (const std::string& word : words)
                text += (text.empty() ? "" : " ") + word;
            return text;
        }
        template <typename Id> std::string SpaceApart(const std::vector<Id>& ids)
        {
            std::vector<std::string> words;
            for (const Id id : ids)
                words.push_back(std::to_string(id));
            return SpaceApart(words);
        }
        // Status ids a space apart, as SpaceApart writes them: one Phoenix lacks, or one repeated, is left out.
        std::vector<uint16_t> StatusIds(const std::string& text)
        {
            std::vector<uint16_t> ids;
            std::istringstream words(text);
            for (std::string word; words >> word;)
            {
                char* end              = nullptr;
                const unsigned long id = std::strtoul(word.c_str(), &end, 10);
                if (*end == '\0' && id <= UINT16_MAX && *StatusName(static_cast<uint16_t>(id)) != '\0' &&
                    std::ranges::find(ids, static_cast<uint16_t>(id)) == ids.end())
                    ids.push_back(static_cast<uint16_t>(id));
            }
            return ids;
        }
        // Mob server ids a space apart, as SpaceApart writes them: a word that is not one is left out.
        std::vector<uint32_t> MobIds(const std::string& text)
        {
            std::vector<uint32_t> ids;
            std::istringstream words(text);
            for (std::string word; words >> word;)
            {
                char* end                   = nullptr;
                const unsigned long long id = std::strtoull(word.c_str(), &end, 10);
                if (*end == '\0' && id <= UINT32_MAX) ids.push_back(static_cast<uint32_t>(id));
            }
            return ids;
        }
        StatusDesign StatusDesignFrom(const std::string& text)
        {
            StatusDesign design;
            const size_t bar = text.find(kDesignLineBreak);
            design[0] = StatusIds(text.substr(0, bar));
            if (bar != std::string::npos) design[1] = StatusIds(text.substr(bar + 1));
            std::erase_if(design[1], [&](uint16_t id) { return std::ranges::find(design[0], id) != design[0].end(); });
            return design;
        }
        std::string StatusDesignText(const StatusDesign& design)
        {
            std::string text = SpaceApart(design[0]);
            text += (text.empty() ? "" : " ") + std::string(1, kDesignLineBreak);
            return design[1].empty() ? text : text + " " + SpaceApart(design[1]);
        }
        constexpr const char* kPinnedWindowsKey = "pinnedWindows"; // "equip:100,200 statcom:0,40"
        constexpr const char* kHiddenWindowsKey = "hiddenWindows"; // "statcom inventor"
        constexpr const char* kMenuPlacesKey    = "menuPlaces";    // "testmenu:-40,300"
        constexpr const char* kGuildTabKey      = "guildTab";
        std::vector<WindowPlace> MenuPlacesFrom(std::string_view text)
        {
            return PlacesFrom(text, [](std::string_view name) { return !name.empty(); }, -kMaxMenuSide, kMaxMenuSide);
        }
        constexpr const char* kShiftVanillaUiKey = "shiftVanillaUi";
        // By HelpMode.
        constexpr const char* kPlacedUnderKeys[kHelpModes] = {"placedUnderHelpOff", "placedUnderHelpOn"};
        constexpr const char* kViewShiftsKeys[kHelpModes]  = {"viewShiftsHelpOff", "viewShiftsHelpOn"}; // "status:20"
        constexpr int kHex                    = 16;
        // A file's first save writes every key it lacks, so it keeps the defaults of its day, and each default that
        // changed is put right once in files from before. 1: the target cursor's became Phoenix's red. 2: the font's
        // became the bundled Marcellus SC. 3: the nameplate designer's settings took the place of the fixed plate's.
        // 4: the review's settings. A number whose meaning changed there has a new key, read through Rebased, and its
        // old key is never written again: the build before goes on reading its own.
        constexpr const char* kVersionKey = "settingsVersion";
        constexpr int kRedCursorVersion    = 1;
        constexpr int kBundledFontVersion  = 2;
        constexpr int kDesignerVersion     = 3;
        constexpr int kReviewVersion       = 4;
        constexpr int kSettingsVersion     = kReviewVersion;
        // Saved with the designer's keys. An older build's save takes the version back to its own and leaves this and
        // those keys in the file, so a file that has it is not migrated over them.
        constexpr const char* kDesignsSavedKey = "nameplateDesigns";
        constexpr const char* kBarThemeKey = "barTheme";
        // The Custom theme: this before each of kPaletteColors' names, and its shape and border.
        constexpr const char* kCustomThemeKey = "customTheme";
        constexpr const char* kShapeSuffix = "Shape";
        constexpr const char* kBorderSuffix = "Border";
        constexpr const char* kBackgroundSuffix = "Background";
        constexpr const char* kWindowTypeSuffix = "WindowType";
        constexpr const char* kOldWindowRoundingSuffix = "WindowRounding";
        constexpr const char* kSeparatorSuffix = "Separator";
        constexpr const char* kOldStatusIconsSuffix = "StatusIcons"; // by StatusIconsName
        constexpr const char* kOldStatusBackSuffix  = "StatusBackground";
        constexpr const char* kCustomThemeNameKey = "customThemeName";
        constexpr const char* kStatusIconsKey     = "statusIcons"; // by StatusIconsName
        constexpr const char* kBarCurrencyKey = "barCurrency";
        constexpr const char* kBarSecondCurrencyKey = "barCurrency2";
        constexpr const char* kBarBagKey      = "barBag";
        constexpr const char* kBarSecondBagKey = "barBag2";
        constexpr const char* kBarSkillKey       = "barSkill"; // the Skills widget's, by SkillKey
        constexpr const char* kSkillBarBottomKey = "barSkillBarBottom";
        constexpr const char* kSkillOrderKey     = "barSkillOrder";
        constexpr const char* kSkillsMagicKey    = "barSkillsMagic";
        constexpr const char* kWeatherIconsKey = "weatherIcons"; // the Forecast widget's, by kCustomIconsNames
        const char* const kCustomIconsNames[kCustomIconsCount] = {"never", "missing", "always"};
        constexpr const char* kWorldRouteKey    = "barWorldRoute";
        constexpr const char* kWorldShopKey     = "barWorldShop";
        constexpr const char* kWorldTurnInKeys[] = {"barWorldTurnIn1", "barWorldTurnIn2"};
        constexpr const char* kAutoGuildName    = "auto";
        constexpr const char* kNearestRouteName = "Nearest";
        constexpr const char* kTrue                = "true";
        constexpr const char* kAshitaTrue          = "1";
        constexpr const char* kClockZoneKey       = "clockZone"; // the Clock widget's: a kClockZoneNames or kLocalZone
        constexpr const char* kClockSecondZoneKey = "clockSecondZone"; // its Secondary Timezone's, the same way
        constexpr const char* kLocalZone          = "local";
        constexpr const char* kTargetDetectionKey = "barTargetDetection";
        constexpr const char* kTargetShowsKey    = "barTargetShows";
        constexpr const char* kMenuFontKey      = "menuFont";
        constexpr const char* kBlueMagicLearnedKey = "blueMagicLearned";
        constexpr const char* kBlueLearnedNames[kBlueLearnedCount] = {"star", "plain"};
        constexpr const char* kDropRatesThKey = "dropRatesTh", *kThLevelsListedKey = "thLevelsListed";
        constexpr const char* kDropRatesThNames[kDropRatesThCount]       = {"beside", "replace", "all"};
        constexpr const char* kThLevelsListedNames[kThLevelsListedCount] = {"4", "8", "12"};
        constexpr const char* kFishBarFontKey = "fishBarFont", *kFishBarLineKey = "fishBarLine";
        constexpr const char* kCombatPopupFontKey = "combatPopupFont";
        // The Status Timers' Design held the Pinned Status #1 to #6 buttons: never read it or give it another meaning.
        constexpr const char* kDesignSuffix     = "Design";
        constexpr const char* kPinDesignSuffix  = "PinDesign"; // the Status Timers' StatusDesign, "40 253 | 33"
        constexpr const char* kNameSuffix       = "Name";
        constexpr const char* kCombineSuffix    = "Combine";
        constexpr const char* kLinkPaddingSuffix = "LinkPadding";
        constexpr const char* kIconSideSuffix    = "Icon";
        constexpr const char* kAlignSuffix       = "Align";
        constexpr const char* kPopupSpotSuffix   = "PopupSpot"; // "left 10 top 200" or "right 120 bottom 80"
        constexpr const char* kPopupDesignSuffix = "PopupDesign"; // its pop-out's rows of cards (PopupDesignText)
        // A widget's own of the Widget Panel's looks, empty for the Widget Panel's. Testers' files from before 2026-11-05
        // hold widget keys ending in Spacing, Padding, Background, TitleFont, TextFont, TextSize and PopupTextSize of
        // another meaning: never take those names.
        constexpr const char* kOwnSpacingSuffix    = "WidgetSpacing";
        constexpr const char* kOwnPaddingSuffix    = "WidgetPadding";
        constexpr const char* kOwnBackgroundSuffix = "ShowBackground";
        constexpr const char* kOwnRoundingSuffix   = "CornerRounding";
        constexpr const char* kOwnTitleFontSuffix  = "PrimaryFont";
        constexpr const char* kOwnTextFontSuffix   = "SecondaryFont";
        constexpr const char* kOwnFontRatioSuffix  = "FontRatio";
        constexpr const char* kOwnLineSeparationSuffix = "LineSeparation";
        constexpr const char* kOwnIconScaleSuffix  = "IconScale";
        constexpr const char* kOwnPopupScaleSuffix = "PopupTextScale";
        constexpr const char* kOwnUniformFontSuffix = "UniformFontSize";
        constexpr const char* kOwnFontSizeSuffix   = "FontSize";
        constexpr const char* kSpotLeft = "left", *kSpotRight = "right", *kSpotTop = "top", *kSpotBottom = "bottom";
        const char* const kIconSideNames[kIconSideCount] = {"hide", "left", "right"};
        const char* const kWidgetAlignNames[kWidgetAlignCount] = {"location", "left", "center", "right"};
        // The EXP widget's: a place for each ExpText, and its bar's size.
        constexpr const char* kExpBarWidthKey = "barExpBarWidth", *kExpBarHeightKey = "barExpBarHeight";
        constexpr const char* kExpBarTextKey  = "barExpBarText";
        constexpr const char* kNoExpBarText   = "none";
        const char* const kExpTextNames[kExpTextCount] = {"earned", "toNext", "percent", "jobs"};
        constexpr const char* kExpBarTextAlignKey = "barExpBarTextAlign"; // by kAlignNames
        constexpr const char* kJobInfoAlignKey = "barJobInfoAlign", *kEarnedAlignKey = "barEarnedAlign"; // by kAlignNames
        constexpr const char* kToNextAlignKey = "barToNextAlign", *kPercentAlignKey = "barPercentAlign";
        constexpr const char* kPerHourAlignKey = "barPerHourAlign", *kChainAlignKey = "barChainAlign";
        constexpr const char* kExpBarBackKey = "barExpBarBack", *kExpBarFillKey = "barExpBarFill"; // ARGB in hex
        constexpr const char* kThemeColor = "theme"; // in place of a color: the theme's
        constexpr std::pair<const char*, Align WidgetOptions::*> kJobAligns[] = {{kExpBarTextAlignKey, &WidgetOptions::expBarTextAlign},
            {kJobInfoAlignKey, &WidgetOptions::jobInfoAlign}, {kEarnedAlignKey, &WidgetOptions::earnedAlign},
            {kToNextAlignKey, &WidgetOptions::toNextAlign}, {kPercentAlignKey, &WidgetOptions::percentAlign},
            {kPerHourAlignKey, &WidgetOptions::perHourAlign}, {kChainAlignKey, &WidgetOptions::chainAlign}};
        constexpr std::pair<const char*, std::optional<uint32_t> WidgetOptions::*> kExpBarColors[] = {
            {kExpBarBackKey, &WidgetOptions::expBarBack}, {kExpBarFillKey, &WidgetOptions::expBarFill}};
        constexpr const char* kZoneIdKey    = "zoneId";
        constexpr const char* kMemTextKey   = "memText";
        constexpr const char* kHomePointWrapKey = "homePointWrap";
        constexpr const char* kDpsPetsKey = "dpsPets", *kDpsDamageKey = "dpsDamage";
        constexpr const char* kFishingBaitsKey = "fishingBaits";
        constexpr const char* kFishingBaitKey = "fishingBait", *kFishingRodKey = "fishingRod";
        // The id if the list has it, else 0 for Any.
        uint16_t OneOf(const std::vector<uint16_t>& ids, int id)
        {
            return std::ranges::find(ids, id) != ids.end() ? static_cast<uint16_t>(id) : uint16_t{0};
        }
        const char* const kFishingBaitsNames[kFishBaitsCount] = {"all", "strongest", "top3"};
        const char* const kSkillOrderNames[kSkillOrderCount]  = {"basic", "relevantFirst", "relevantOnly", "condensed"};
        // Each card's sort, by FishCard: its columns' names a space apart, in the order clicked, a flipped one marked.
        const char* const kFishingSortKeys[kFishCardCount]    = {"fishingSortFind", "fishingSortHere", "fishingSortSkillUps"};
        const char* const kFishColumnNames[kFishColumnCount]  = {"level", "skillUp", "sell", "ah", "others"};
        constexpr char kFlippedMark = '-';
        constexpr const char* kStatusDisplayKey = "statusDisplay";
        constexpr const char* kStatusBackgroundKey = "statusBackground";
        const char* const kStatusDisplayNames[kStatusDisplayCount] = {"name", "icon", "both"};
        constexpr const char* kTimerFormatKey = "statusTimerFormat";
        const char* const kTimerFormatNames[kTimerFormatCount] = {"full", "simple", "short"};
        constexpr const char* kStatusActiveOnlyKey = "statusActiveOnly";
        constexpr const char* kJobTextKey   = "jobText";
        constexpr const char* kSyncedLevelKey = "jobSyncedLevel";
        const char* const kJobTextNames[kJobTextCount] = {"mainSub", "main", "levelFirst"};
        constexpr const char* kClock24Key   = "clock24";
        constexpr const char* kClockSecondsKey = "clockSeconds";
        constexpr const char* kDateFormatKey   = "clockDateFormat";
        const char* const kDateFormatNames[kDateFormatCount] = {"ymd", "monthDayYear", "dayMonthYear", "monthDay", "iso",
            "monthDayCommaYear", "shortMonthDay"};
        const char* const kClockZoneNames[kClockZoneCount] = {"japan", "utc", "usEastern", "usCentral", "usMountain",
            "usArizona", "usPacific", "usAlaska", "usHawaii", "ukIreland", "centralEurope", "easternEurope",
            "australiaEastern"};
        constexpr const char* kFishStaminaKey                   = "fishStamina";
        const char* const kFishStaminaNames[kFishStaminaCount]  = {"hide", "vanilla", "headsup"};
        constexpr const char* kHelpAnchorKey                    = "helpBarAnchor";
        const char* const kHelpAnchorNames[kHelpAnchorCount]    = {"left", "center", "right"};
        constexpr const char* kNoticeAnchorKey                  = "noticeAnchor";
        constexpr const char* kNoticeAlignKey                   = "noticeAlign";
        constexpr const char* kNoticeEdgeKey                    = "noticeEdge";
        constexpr const char* kBarPositionKey                   = "barPosition";
        const char* const kBarPositionNames[kBarPositionCount]  = {"top", "bottom", "custom"};
        const char* const kNoticeEdgeNames[kNoticeEdgeCount]    = {"top", "bottom"};
        constexpr const char* kInvitePlaceKey                   = "partyNoticePlace";
        const char* const kInvitePlaceNames[kInvitePlaceCount]  = {"auto", "top", "bottom"};
        constexpr const char* kNoticeFitKey                     = "noticeFit";
        const char* const kNoticeFitNames[kNoticeFitCount]      = {"shrink", "truncate"};
        constexpr const char* kNoticeStyleKey                   = "noticeStyle";
        const char* const kNoticeStyleNames[kNoticeStyleCount]  = {"full", "compact"};
        constexpr const char* kNoSoundKey = "none", *kChimeSoundKey = "chime", *kCallSoundPrefix = "call";
        // Each notification's sound pick, saved by NoticeSoundKey.
        constexpr int Settings::* kNoticeSoundFields[] = {&Settings::friendNoticeOnlineSound,
            &Settings::friendNoticeOfflineSound, &Settings::partyNoticeSound};
        constexpr const char* kNoticeSoundKeys[] = {"friendNoticeOnlineSound", "friendNoticeOfflineSound", "partyNoticeSound"};
        static_assert(std::size(kNoticeSoundFields) == std::size(kNoticeSoundKeys));
        const char* const kBarWidgetKeys[] = {"barZone", "barWeather", "barTarget", "barGil", "barBags",
            "barEarthTime", "barGameHelp", "barPerformance", "barJob", "barParty", "barStatusTimers", "barWorld", "barSettings", "barHomePoint", "barPhTimers", "barDps", "barUpdate", "barSkills", "barFishing", "barCustom"};
        static_assert(std::size(kBarWidgetKeys) == kBarWidgetCount);
        const char* const kBarSectionKeys[] = {"barLeft", "barCenter", "barRight"};
        static_assert(std::size(kBarSectionKeys) == kBarSectionCount);
        const char* const kChannelKeys[3]               = {"R", "G", "B"};
        // By StatusRank, each followed by kStatusShowSuffix and the cutoffs' suffixes.
        const char* const kStatusKeys[kStatusRankCount] = {"paralyze", "bind", "silence", "slow", "poison", "lightSleep",
            "darkSleep", "blind", "stun", "gravity"};
        constexpr const char* kStatusShowSuffix   = "Badge";
        constexpr const char* kWeakRankSuffix     = "WeakRank";
        constexpr const char* kResistRankSuffix   = "ResistRank";
        const char* const kLabelShadeKeys[kLabelShadeCount] = {"labelUnknown", "labelTooWeak", "labelEasyPrey",
            "labelDecentChallenge", "labelEvenMatch", "labelTough", "labelVeryTough", "labelIncrediblyTough"};

        const char* const kPlateModeNames[kPlateModeCount]       = {"hidden", "shown", "whenTargeted", "vanilla"};
        // A mode that is gone: its name alone, and the whole nameplate for a target. Such a row is Shown.
        constexpr const char* kExpandingName = "expanding";
        const char* const kOutlineModeNames[kOutlineModeCount]   = {"disabled", "shown", "whenTargeted", "byNature"};
        const char* const kSourceNames[kColorSourceCount]        = {"custom", "game", "aggression", "toughness", "claim", "target", "type",
            "element"};
        const char* const kAlignNames[kAlignCount]               = {"left", "center", "right"};
        const char* const kOrnamentPlaceNames[kOrnamentPlaceCount] = {"disabled", "top", "aboveMiddle", "belowMiddle", "bottom"};
        const char* const kPlateBarPlaceNames[kPlateBarPlaceCount] = {"line", "bottom", "ornament"};
        // Before it had a place over or under the plate, an ornament was a switch and one of two places between lines.
        constexpr const char* kOldOrnamentOnSuffix    = "On";
        constexpr const char* kOldOrnamentPlaceSuffix = "Place";
        constexpr const char* kOldOrnamentUpperPlace  = "lines12";
        const char* const kNatureKeys[kNatureCount] = {"passive", "aggressive", "passiveNm", "aggressiveNm", "placeholder", "noData"};
        const char* const kClaimKeys[kClaimStateCount]   = {"unclaimed", "others", "yours", "calledForHelp"};
        const char* const kTargetKeys[kTargetStateCount] = {"none", "targeted", "locked", "subTarget", "outOfRange"};
        const char* const kTypeKeys[kTargetTypeCount]    = {"mob", "player", "friend", "partyMember", "npc", "pet"};
        const char* const kPaletteKeys[]                 = {"paletteAggression", "paletteToughness", "paletteClaim", "paletteTarget", "paletteType"};
        constexpr const char* kLabelShadePrefix = "label"; // kLabelShadeKeys' prefix, which the palette's toughness keys drop
        constexpr const char* kRowInfix         = "Row";
        constexpr const char* kPlateOpacityBase = "plateOpacity";
        constexpr const char* kGlowOffSuffix    = "GlowOffInCombat";
        constexpr const char* kOldUntargetedKey = "untargetedOpacity";   // every mob's that was not your target
        constexpr const char* kOldGlowOffKey    = "glowOffWhenFighting"; // every line of a mob your party had claimed
        constexpr const char* kOldPetRow        = "Pet"; // the pets' one row of before, after kRowInfix
        constexpr const char* kLineInfix        = "Line";
        constexpr const char* kOrnamentInfix    = "Ornament";
        constexpr const char* kBarsInfix        = "Bars";
        // A design's keys after their base, a row's, a line's, an ornament's or the opacity's: read and written by
        // these names alone.
        constexpr const char *kPlateKey = "Plate", *kOutlineKey = "Outline", *kColorKey = "Color";
        constexpr const char *kTextKey = "Text", *kSyncKey = "Sync", *kAlwaysKey = "Always", *kWhenKey = "When",
                             *kAlignKey = "Align", *kFontKey = "Font", *kStyleKey = "Style", *kBoldKey = "Bold",
                             *kTextSizeKey = "TextSize", *kIconScaleKey = "IconScale", *kIconSizeKey = "IconSize",
                             *kPaddingKey = "Padding", *kOffsetKey = "Offset", *kShadowStrengthKey = "ShadowStrength", *kShadowKey = "Shadow",
                             *kShadowColorKey = "ShadowColor", *kGlowKey = "Glow", *kGlowSizeKey = "GlowSize",
                             *kGlowColorKey = "GlowColor";
        constexpr const char *kVisibilityKey = "Visibility", *kWidthKey = "Width", *kHeightKey = "Height";
        constexpr const char *kHpColorKey = "HpColor", *kMpColorKey = "MpColor", *kPositionKey = "Position";
        constexpr const char *kNoTargetKey = "NoTarget", *kNotTargetedKey = "NotTargeted", *kTargetedKey = "Targeted",
                             *kFadeInKey = "FadeIn", *kRangeKey = "Range";
        constexpr const char* kMaxIconsSuffix   = "MaxIcons";
        constexpr const char* kGrayNameByHpSuffix = "GrayNameByHp";
        // A kind's starred statuses (ids a space apart, kNoStatuses for none, as an empty value may read as no key)
        // and their background; on Players alone, whether they show only on your party.
        constexpr const char *kShownStatusesSuffix = "ShownStatuses", *kStatusBackgroundSuffix = "StatusBackground",
                             *kStatusPartyOnlySuffix = "StatusPartyOnly", *kNoStatuses = "none";
        constexpr const char* kDefaultFontKey   = "defaultFont";
        constexpr const char* kDetectionShownKey = "detectionShown";

        float ClampFloat(float v, float lo, float hi, float fallback)
        {
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
        }

        Color ClampColor(Color c, const Color& fallback)
        {
            for (int i = 0; i < 3; ++i)
                c.v[i] = ClampFloat(c.v[i], 0.0f, 1.0f, fallback.v[i]);
            return c;
        }

        // What a key the store lacks reads as: no line of a file holds a line break, so it differs from every text.
        constexpr const char* kNoText = "\n";
        // A key's number as the store holds it; nothing for a key it lacks or that holds no number.
        std::optional<float> HeldNumber(SettingsStore& store, const std::string& key)
        {
            const std::string text        = store.GetString(key.c_str(), kNoText);
            const std::optional<float> v = text == kNoText ? std::nullopt : NumberIn(text);
            return v && std::isfinite(*v) ? v : std::nullopt;
        }

        // A switch as the store holds it; nothing for a key it lacks. HeadsUp writes true or false, and Ashita wrote 1
        // or 0 for a key that the typed reads of builds before added.
        std::optional<bool> HeldSwitch(SettingsStore& store, const std::string& key)
        {
            const std::string text = store.GetString(key.c_str(), kNoText);
            if (text == kNoText) return std::nullopt;
            return text == kAshitaTrue || std::ranges::equal(text, std::string_view(kTrue), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) == b;
            });
        }

        void LoadColor(SettingsStore& store, const std::string& base, Color& c)
        {
            for (int i = 0; i < 3; ++i)
                c.v[i] = HeldNumber(store, base + kChannelKeys[i]).value_or(c.v[i]);
        }

        // Saturates rather than overflowing, so Clamp then takes a huge value to the nearest limit.
        int Whole(float v) { return static_cast<int>(std::clamp<double>(std::round(v), INT_MIN, INT_MAX)); }

        int LoadInt(SettingsStore& store, const std::string& key, int fallback)
        {
            const std::optional<float> held = HeldNumber(store, key);
            return held ? Whole(*held) : fallback;
        }

        // A number whose meaning changed: the file's own under its new key, else what the value under its old key
        // comes to, so a look from before is kept, else the default.
        template <typename Convert>
        int Rebased(SettingsStore& store, const std::string& key, const std::string& oldKey, int fallback, Convert convert)
        {
            if (const std::optional<float> held = HeldNumber(store, key)) return Whole(*held);
            if (const std::optional<float> old = HeldNumber(store, oldKey)) return Whole(convert(*old));
            return fallback;
        }

        // A shadow of the unit before, where 100 was the mockup's shadow, as a strength of this one.
        float ShadowStrengthOf(float before) { return before / kShadowUnit; }

        std::string Capitalized(const char* key)
        {
            std::string text = key;
            if (!text.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
            return text;
        }

        int NameIndex(const char* const* names, int count, const std::string& name, int fallback)
        {
            for (int i = 0; i < count; ++i)
                if (name == names[i]) return i;
            return fallback;
        }

        // An unknown or repeated column is left out.
        std::vector<FishSortKey> FishSortFrom(const std::string& text)
        {
            std::vector<FishSortKey> sort;
            std::istringstream words(text);
            for (std::string word; words >> word;)
            {
                const bool flipped = word.starts_with(kFlippedMark);
                const int column   = NameIndex(kFishColumnNames, kFishColumnCount, word.substr(flipped ? 1 : 0), -1);
                if (column >= 0 && std::ranges::find(sort, static_cast<FishColumn>(column), &FishSortKey::column) == sort.end())
                    sort.push_back({static_cast<FishColumn>(column), flipped});
            }
            return sort;
        }
        std::string FishSortText(const std::vector<FishSortKey>& sort)
        {
            std::vector<std::string> words;
            for (const FishSortKey& key : sort)
                words.push_back((key.flipped ? std::string(1, kFlippedMark) : "") + kFishColumnNames[static_cast<int>(key.column)]);
            return SpaceApart(words);
        }

        // A kind the text does not name keeps its side in sides, and one named again its first.
        PopupSides PopupColumnsFrom(const std::string& text, PopupSides sides)
        {
            std::istringstream words(text);
            std::array<bool, kPopupTypeCount> named{};
            int column = 0;
            for (std::string word; words >> word;)
            {
                if (word == std::string(1, kDesignLineBreak))
                {
                    column = std::min(column + 1, kPopupSideCount - 1);
                    continue;
                }
                const int type = NameIndex(kPopupTypeNames, kPopupTypeCount, word, -1);
                if (type < 0 || std::exchange(named[type], true)) continue;
                sides[type] = static_cast<PopupSide>(column);
            }
            return sides;
        }

        std::string PopupColumnsText(const PopupSides& sides)
        {
            std::string text;
            for (int column = 0; column < kPopupSideCount; ++column)
            {
                std::string words;
                for (int t = 0; t < kPopupTypeCount; ++t)
                    if (sides[t] == static_cast<PopupSide>(column)) words += (words.empty() ? "" : " ") + std::string(kPopupTypeNames[t]);
                text += (column > 0 ? std::string(" ") + kDesignLineBreak + " " : "") + words;
            }
            return text;
        }

        void StoreFloat(SettingsStore& store, const std::string& key, float v)
        {
            constexpr int kPlaces = 4, kExactDigits = 9; // nine significant digits hold any float
            std::string text = Decimal(v, kPlaces);
            // A value the four places do not hold, such as a color made from a hex code, keeps its precision.
            if (NumberIn(text) != v)
            {
                char exact[32];
                text.assign(exact, std::to_chars(exact, exact + sizeof(exact), v, std::chars_format::general, kExactDigits).ptr);
            }
            store.Set(key.c_str(), text.c_str());
        }

        void StoreColor(SettingsStore& store, const std::string& base, const Color& c)
        {
            for (int i = 0; i < 3; ++i)
                StoreFloat(store, base + kChannelKeys[i], c.v[i]);
        }

        void StoreBool(SettingsStore& store, const std::string& key, bool v) { store.Set(key.c_str(), v ? kTrue : "false"); }

        // None for a key missing or not in hex.
        std::optional<uint32_t> HeldHex(SettingsStore& store, const std::string& key)
        {
            const std::string text = store.GetString(key.c_str(), "");
            char* end              = nullptr;
            const unsigned long v  = std::strtoul(text.c_str(), &end, kHex);
            return text.empty() || *end != '\0' ? std::nullopt : std::optional(static_cast<uint32_t>(v));
        }

        uint32_t LoadHex(SettingsStore& store, const std::string& key, uint32_t fallback)
        {
            return HeldHex(store, key).value_or(fallback);
        }

        void StoreHex(SettingsStore& store, const std::string& key, uint32_t v)
        {
            char text[16];
            std::snprintf(text, sizeof(text), "%X", v);
            store.Set(key.c_str(), text);
        }

        void LoadPick(SettingsStore& store, const std::string& base, ColorPick& pick)
        {
            pick.source = static_cast<ColorSource>(
                NameIndex(kSourceNames, kColorSourceCount, store.GetString((base + "Source").c_str(), ""), static_cast<int>(pick.source)));
            LoadColor(store, base, pick.custom);
        }

        void SavePick(SettingsStore& store, const std::string& base, const ColorPick& pick)
        {
            store.Set((base + "Source").c_str(), kSourceNames[static_cast<int>(pick.source)]);
            StoreColor(store, base, pick.custom);
        }

        // Where each palette's entries live in Settings::palette, by key.
        struct PaletteEntry
        {
            std::string key;
            Color* color;
        };
        std::vector<PaletteEntry> PaletteEntries(Palette& p)
        {
            std::vector<PaletteEntry> entries;
            auto add = [&](const char* palette, const std::string& entry, Color& color) {
                entries.push_back({std::string(palette) + entry, &color});
            };
            for (int i = 0; i < kNatureCount; ++i)
                add(kPaletteKeys[0], Capitalized(kNatureKeys[i]), p.aggression[i]);
            for (int i = 0; i < kLabelShadeCount; ++i)
                add(kPaletteKeys[1], std::string(kLabelShadeKeys[i]).substr(std::string(kLabelShadePrefix).size()), p.toughness[i]);
            for (int i = 0; i < kClaimStateCount; ++i)
                add(kPaletteKeys[2], Capitalized(kClaimKeys[i]), p.claim[i]);
            for (int i = 0; i < kTargetStateCount; ++i)
                add(kPaletteKeys[3], Capitalized(kTargetKeys[i]), p.target[i]);
            for (int i = 0; i < kTargetTypeCount; ++i)
                add(kPaletteKeys[4], Capitalized(kTypeKeys[i]), p.type[i]);
            return entries;
        }

        std::string LineBase(PlateKind kind, int line) { return std::string(KindKey(kind)) + kLineInfix + std::to_string(line + 1); }

        // iconShare: what a file from before, whose icon sizes were percents of its base font size, has them
        // multiplied by to be percents of the base icon size.
        void LoadLine(SettingsStore& store, const std::string& base, LineDesign& line, float iconShare)
        {
            auto key = [&](const char* name) { return base + name; };
            line.text     = store.GetString(key(kTextKey).c_str(), line.text.c_str());
            line.syncWith = LoadInt(store, key(kSyncKey), line.syncWith);
            line.show.always = HeldSwitch(store, key(kAlwaysKey)).value_or(line.show.always);
            line.show.when   = LoadHex(store, key(kWhenKey), line.show.when);
            line.align = static_cast<Align>(NameIndex(kAlignNames, kAlignCount, store.GetString(key(kAlignKey).c_str(), ""), static_cast<int>(line.align)));
            line.font     = store.GetString(key(kFontKey).c_str(), line.font.c_str());
            // Bold was a switch of its own before a line had styles.
            if (store.GetString(key(kStyleKey).c_str(), kNoText) != kNoText)
                line.style = static_cast<uint8_t>(LoadHex(store, key(kStyleKey), line.style));
            else if (HeldSwitch(store, key(kBoldKey)).value_or(false))
                line.style = StyleBit(FontStyle::Bold);
            line.textSize = LoadInt(store, key(kTextSizeKey), line.textSize);
            line.iconSize = Rebased(store, key(kIconScaleKey), key(kIconSizeKey), line.iconSize,
                [&](float before) { return before * iconShare; });
            line.padding = LoadInt(store, key(kPaddingKey), line.padding);
            line.offset  = LoadInt(store, key(kOffsetKey), line.offset);
            LoadPick(store, key(kColorKey), line.color);
            line.shadow = Rebased(store, key(kShadowStrengthKey), key(kShadowKey), line.shadow, ShadowStrengthOf);
            LoadPick(store, key(kShadowColorKey), line.shadowColor);
            line.glow     = LoadInt(store, key(kGlowKey), line.glow);
            line.glowSize = LoadInt(store, key(kGlowSizeKey), line.glowSize);
            LoadPick(store, key(kGlowColorKey), line.glowColor);
        }

        void SaveLine(SettingsStore& store, const std::string& base, const LineDesign& line)
        {
            auto key = [&](const char* name) { return base + name; };
            store.Set(key(kTextKey).c_str(), line.text.c_str());
            StoreFloat(store, key(kSyncKey), static_cast<float>(line.syncWith));
            StoreBool(store, key(kAlwaysKey), line.show.always);
            StoreHex(store, key(kWhenKey), line.show.when);
            store.Set(key(kAlignKey).c_str(), kAlignNames[static_cast<int>(line.align)]);
            store.Set(key(kFontKey).c_str(), line.font.c_str());
            StoreHex(store, key(kStyleKey), line.style);
            StoreFloat(store, key(kTextSizeKey), static_cast<float>(line.textSize));
            StoreFloat(store, key(kIconScaleKey), static_cast<float>(line.iconSize));
            StoreFloat(store, key(kPaddingKey), static_cast<float>(line.padding));
            StoreFloat(store, key(kOffsetKey), static_cast<float>(line.offset));
            SavePick(store, key(kColorKey), line.color);
            StoreFloat(store, key(kShadowStrengthKey), static_cast<float>(line.shadow));
            SavePick(store, key(kShadowColorKey), line.shadowColor);
            StoreFloat(store, key(kGlowKey), static_cast<float>(line.glow));
            StoreFloat(store, key(kGlowSizeKey), static_cast<float>(line.glowSize));
            SavePick(store, key(kGlowColorKey), line.glowColor);
            StoreBool(store, key(kGlowOffSuffix), line.glowOffInCombat);
        }

        std::string RowBase(PlateKind kind, int row)
        {
            return std::string(KindKey(kind)) + kRowInfix + Capitalized(RowKey(kind, row));
        }

        void LoadKind(SettingsStore& store, PlateKind kind, KindSettings& k, float iconShare)
        {
            for (int r = 0; r < RowCountOf(kind); ++r)
            {
                // Pets had one row before they had four: a row the file has no keys for takes that row's.
                std::string base = RowBase(kind, r);
                if (kind == PlateKind::Pets && store.GetString((base + kPlateKey).c_str(), kNoText) == kNoText)
                    base = std::string(KindKey(kind)) + kRowInfix + kOldPetRow;
                RowSettings& row       = k.rows[r];
                const std::string plate = store.GetString((base + kPlateKey).c_str(), "");
                row.plate = plate == kExpandingName ? PlateMode::Shown
                                                    : static_cast<PlateMode>(NameIndex(kPlateModeNames, kPlateModeCount, plate, static_cast<int>(row.plate)));
                row.outline = static_cast<OutlineMode>(NameIndex(kOutlineModeNames, kOutlineModeCount, store.GetString((base + kOutlineKey).c_str(), ""), static_cast<int>(row.outline)));
                LoadPick(store, base + kColorKey, row.outlineColor);
            }
            // Dead mobs had no row before: each went by the row it had alive. Where a file's rows all agree, as
            // with every mob on the game's own names, the dead keep that; rows that differ say nothing for them.
            const int dead = static_cast<int>(Category::Dead);
            if (kind == PlateKind::Mobs && store.GetString((RowBase(kind, dead) + kPlateKey).c_str(), kNoText) == kNoText)
            {
                const auto differs = [&](const RowSettings& row) { return row.plate != k.rows[0].plate; };
                if (std::none_of(k.rows, k.rows + dead, differs)) k.rows[dead].plate = k.rows[0].plate;
            }
            for (int n = 0; n < kPlateLines; ++n)
                LoadLine(store, LineBase(kind, n), k.lines[n], iconShare);
            const std::string base = std::string(KindKey(kind)) + kOrnamentInfix;
            OrnamentSettings& o    = k.ornament;
            const std::string visibility  = store.GetString((base + kVisibilityKey).c_str(), kNoText);
            const std::optional<bool> wasOn = HeldSwitch(store, base + kOldOrnamentOnSuffix);
            if (visibility != kNoText)
                o.place = static_cast<OrnamentPlace>(NameIndex(kOrnamentPlaceNames, kOrnamentPlaceCount, visibility, static_cast<int>(o.place)));
            else if (wasOn)
                o.place = !*wasOn ? OrnamentPlace::Disabled
                          : store.GetString((base + kOldOrnamentPlaceSuffix).c_str(), "") == kOldOrnamentUpperPlace ? OrnamentPlace::AboveMiddle
                                                                                                                     : OrnamentPlace::BelowMiddle;
            o.width  = LoadInt(store, base + kWidthKey, o.width);
            o.height = LoadInt(store, base + kHeightKey, o.height);
            LoadPick(store, base + kColorKey, o.color);
            if (!HasPlateBars(kind)) return;
            const std::string bars = std::string(KindKey(kind)) + kBarsInfix;
            const std::string place = store.GetString((bars + kPositionKey).c_str(), "");
            k.bars.place   = static_cast<PlateBarPlace>(NameIndex(kPlateBarPlaceNames, kPlateBarPlaceCount, place, static_cast<int>(k.bars.place)));
            k.bars.padding = LoadInt(store, bars + kPaddingKey, k.bars.padding);
            k.bars.width  = LoadInt(store, bars + kWidthKey, k.bars.width);
            k.bars.height = LoadInt(store, bars + kHeightKey, k.bars.height);
            LoadPick(store, bars + kHpColorKey, k.bars.hpColor);
            if (HasMpBar(kind)) LoadColor(store, bars + kMpColorKey, k.bars.mpColor);
        }

        // The nameplates' opacities: their own keys, else for Not Targeted the one opacity of before.
        void LoadOpacity(SettingsStore& store, OpacitySettings& o)
        {
            const std::string own = kPlateOpacityBase;
            const auto percent = [&](const char* suffix, int fallback) {
                return Whole(HeldNumber(store, own + suffix).value_or(static_cast<float>(fallback)));
            };
            o.noTarget    = percent(kNoTargetKey, o.noTarget);
            o.notTargeted = Rebased(store, own + kNotTargetedKey, kOldUntargetedKey, o.notTargeted, [](float before) { return before; });
            o.targeted    = percent(kTargetedKey, o.targeted);
            o.range       = HeldNumber(store, own + kRangeKey).value_or(o.range);
            o.fadeIn      = HeldSwitch(store, own + kFadeInKey).value_or(o.fadeIn);
        }

        // A kind's lines' glow in combat, from a file of any age: the lines' own keys, else the one switch of before,
        // which was the mobs'.
        void LoadGlowOff(SettingsStore& store, PlateKind kind, KindSettings& k)
        {
            const std::optional<bool> before = kind == PlateKind::Mobs ? HeldSwitch(store, kOldGlowOffKey) : std::nullopt;
            for (int n = 0; n < kPlateLines; ++n)
            {
                LineDesign& line = k.lines[n];
                line.glowOffInCombat =
                    HeldSwitch(store, LineBase(kind, n) + kGlowOffSuffix).value_or(before.value_or(line.glowOffInCombat));
            }
        }

        void SaveKind(SettingsStore& store, PlateKind kind, const KindSettings& k)
        {
            for (int r = 0; r < RowCountOf(kind); ++r)
            {
                const std::string base = RowBase(kind, r);
                store.Set((base + kPlateKey).c_str(), kPlateModeNames[static_cast<int>(k.rows[r].plate)]);
                store.Set((base + kOutlineKey).c_str(), kOutlineModeNames[static_cast<int>(k.rows[r].outline)]);
                SavePick(store, base + kColorKey, k.rows[r].outlineColor);
            }
            for (int n = 0; n < kPlateLines; ++n)
                SaveLine(store, LineBase(kind, n), k.lines[n]);
            const std::string base = std::string(KindKey(kind)) + kOrnamentInfix;
            store.Set((base + kVisibilityKey).c_str(), kOrnamentPlaceNames[static_cast<int>(k.ornament.place)]);
            StoreFloat(store, base + kWidthKey, static_cast<float>(k.ornament.width));
            StoreFloat(store, base + kHeightKey, static_cast<float>(k.ornament.height));
            SavePick(store, base + kColorKey, k.ornament.color);
            if (HasPlateBars(kind))
            {
                const std::string bars = std::string(KindKey(kind)) + kBarsInfix;
                store.Set((bars + kPositionKey).c_str(), kPlateBarPlaceNames[static_cast<int>(k.bars.place)]);
                StoreFloat(store, bars + kPaddingKey, static_cast<float>(k.bars.padding));
                StoreFloat(store, bars + kWidthKey, static_cast<float>(k.bars.width));
                StoreFloat(store, bars + kHeightKey, static_cast<float>(k.bars.height));
                SavePick(store, bars + kHpColorKey, k.bars.hpColor);
                if (HasMpBar(kind)) StoreColor(store, bars + kMpColorKey, k.bars.mpColor);
            }
            if (HasStatusIcons(kind)) StoreFloat(store, std::string(KindKey(kind)) + kMaxIconsSuffix, static_cast<float>(k.maxIcons));
            if (HasPlateBars(kind)) StoreBool(store, std::string(KindKey(kind)) + kGrayNameByHpSuffix, k.grayByHp);
            if (!HasPlateStatuses(kind)) return;
            const std::string own = KindKey(kind);
            store.Set((own + kShownStatusesSuffix).c_str(), k.shownStatuses.empty() ? kNoStatuses : SpaceApart(k.shownStatuses).c_str());
            StoreBool(store, own + kStatusBackgroundSuffix, k.statusBack);
            if (kind == PlateKind::Players) StoreBool(store, own + kStatusPartyOnlySuffix, k.statusPartyOnly);
        }

        void LoadPlateStatuses(SettingsStore& store, PlateKind kind, KindSettings& k)
        {
            const std::string own = KindKey(kind);
            if (const std::string ids = store.GetString((own + kShownStatusesSuffix).c_str(), kNoText); ids != kNoText)
                k.shownStatuses = StatusIds(ids); // kNoStatuses holds no id
            k.statusBack = HeldSwitch(store, own + kStatusBackgroundSuffix).value_or(k.statusBack);
            if (kind == PlateKind::Players)
                k.statusPartyOnly = HeldSwitch(store, own + kStatusPartyOnlySuffix).value_or(k.statusPartyOnly);
        }

        void LoadDesigner(SettingsStore& store, Settings& s)
        {
            const float iconShare = static_cast<float>(s.baseSize) / kDefaultIconSize;
            for (int k = 0; k < kPlateKindCount; ++k)
                LoadKind(store, static_cast<PlateKind>(k), s.kinds[k], iconShare);
            for (const PaletteEntry& e : PaletteEntries(s.palette))
                LoadColor(store, e.key, *e.color);
            s.defaultFont    = store.GetString(kDefaultFontKey, s.defaultFont.c_str());
            s.detectionShown = LoadHex(store, kDetectionShownKey, s.detectionShown);
        }

        void SaveDesigner(SettingsStore& store, const Settings& s)
        {
            for (int k = 0; k < kPlateKindCount; ++k)
                SaveKind(store, static_cast<PlateKind>(k), s.kinds[k]);
            const std::string opacity = kPlateOpacityBase;
            StoreFloat(store, opacity + kNoTargetKey, static_cast<float>(s.opacity.noTarget));
            StoreFloat(store, opacity + kNotTargetedKey, static_cast<float>(s.opacity.notTargeted));
            StoreFloat(store, opacity + kTargetedKey, static_cast<float>(s.opacity.targeted));
            StoreBool(store, opacity + kFadeInKey, s.opacity.fadeIn);
            StoreFloat(store, opacity + kRangeKey, s.opacity.range);
            Palette palette = s.palette;
            for (const PaletteEntry& e : PaletteEntries(palette))
                StoreColor(store, e.key, *e.color);
            store.Set(kDefaultFontKey, s.defaultFont.c_str());
            StoreHex(store, kDetectionShownKey, s.detectionShown);
            StoreBool(store, kDesignsSavedKey, true);
        }

        // A file from before the designer (kDesignerVersion): what the migration reads of it, each field with the default
        // of its day, under the key such a file carries.
        enum class OldIconSide : uint8_t { Left, Right, Hidden };
        const char* const kOldIconSideNames[] = {"left", "right", "hide"};
        constexpr int kOldSideCount           = static_cast<int>(std::size(kOldIconSideNames));
        enum class OldMobId : uint8_t { Off, LastThree, Full };
        const char* const kOldMobIdNames[] = {"off", "lastThree", "full"};
        // The player icons as such a file numbers them, GM first: each one's key and the tag that stands for it.
        struct OldPlayerIcon
        {
            const char* key;
            const char* tag;
        };
        constexpr OldPlayerIcon kOldPlayerIcons[] = {{"iconGm", kTagGm}, {"iconMentor", kTagMentor},
            {"iconNewAdventurer", kTagNew}, {"iconLevelSync", kTagSync}, {"iconAway", kTagAway},
            {"iconLinkshell", kTagLinkshell}, {"iconBazaar", kTagBazaar}, {"iconSeekingParty", kTagSeeking}};
        constexpr int kOldPlayerIconCount = static_cast<int>(std::size(kOldPlayerIcons));
        constexpr int kOldGmIcon          = 0;

        constexpr int kOldCategoryCount = static_cast<int>(Category::Placeholder) + 1;
        constexpr int kOldLabelShadeCount = static_cast<int>(LabelShade::VeryTough) + 1; // Incredibly Tough came later
        struct OldSettings
        {
            bool showLabels = true, replaceMobNames = true, replacePlayerNames = true, replaceNpcNames = true;
            bool showIcons = true;
            bool hideClaimedByParty = false, hideClaimed = false;
            OldMobId mobId          = OldMobId::Off;
            bool markPlaceholders   = true;
            std::string fontName = kDefaultFont, labelFontName = kDefaultFont;
            bool fontBold = false, labelFontBold = false;
            bool nameGlow = true, ownGlowColor = false;
            int glowStrength = 100, glowSize = 100;
            Color glowColor = ColorFromRgb(0xFFB45A);
            bool showOrnament = true, ownOrnamentColor = false;
            int ornamentWidth = 90, ornamentThickness = 6;
            Color ornamentColor = ColorFromRgb(0xD9B46A);
            int nameShadow = 100, labelShadow = 100; // of the mockup's shadow
            Color labelShadowColor = {{0.00f, 0.00f, 0.00f}};
            int mobNameSize = 15, playerNameSize = 15, selfNameSize = 15, npcNameSize = 15;
            int labelSize = 13, timerSize = 13, iconSize = 16;
            int playerIconSize   = 100; // percent of the name's letter height
            bool showPlayerIcons = true;
            OldIconSide playerIconSide[kOldPlayerIconCount] = {};
            Color cursorColor           = ColorFromRgb(kPhoenixRed);
            Color lockedCursorColor     = {{0.65f, 0.40f, 1.00f}};
            Color subCursorColor        = {{0.99f, 0.82f, 0.09f}};
            Color outOfRangeCursorColor = {{1.00f, 0.25f, 0.25f}};
            bool ownNameColor = false;
            Color nameColor   = {{1.00f, 1.00f, 1.00f}};
            Color labelColor[kOldLabelShadeCount] = {
                {{0.60f, 0.60f, 0.60f}}, // unknown
                {{0.60f, 0.60f, 0.60f}}, // Too Weak
                {{0.40f, 1.00f, 0.40f}}, // Easy Prey
                {{0.45f, 0.70f, 1.00f}}, // Decent Challenge
                {{1.00f, 1.00f, 1.00f}}, // Even Match
                {{1.00f, 1.00f, 0.35f}}, // Tough
                {{1.00f, 0.35f, 0.35f}}, // Very Tough
            };
            Color textOutline = {{0.00f, 0.00f, 0.00f}};
            // By Category, the six such a file knew: whether its mobs were outlined, and in what color.
            bool show[kOldCategoryCount]   = {true, false, false, true, true, true};
            Color color[kOldCategoryCount] = {
                {{1.00f, 0.15f, 0.15f}}, // aggressive
                {{0.20f, 1.00f, 0.30f}}, // passive
                {{0.70f, 0.70f, 0.70f}}, // unknown
                {{1.00f, 0.60f, 0.10f}}, // aggressive NM
                {{1.00f, 0.84f, 0.00f}}, // passive NM
                {{0.70f, 0.30f, 1.00f}}, // lottery placeholder
            };
        };

        struct OldBoolKey
        {
            const char* key;
            bool OldSettings::*field;
        };
        constexpr OldBoolKey kOldBools[] = {{"showLabels", &OldSettings::showLabels},
            {"replaceMobNames", &OldSettings::replaceMobNames}, {"showIcons", &OldSettings::showIcons},
            // The setting's first name, which saved files carry.
            {"hideInCombat", &OldSettings::hideClaimedByParty}, {"hideClaimed", &OldSettings::hideClaimed},
            {"markPlaceholders", &OldSettings::markPlaceholders}, {"fontBold", &OldSettings::fontBold},
            {"nameGlow", &OldSettings::nameGlow}, {"showOrnament", &OldSettings::showOrnament},
            {"ownGlowColor", &OldSettings::ownGlowColor}, {"ownOrnamentColor", &OldSettings::ownOrnamentColor},
            {"replacePlayerNames", &OldSettings::replacePlayerNames}, {"replaceNpcNames", &OldSettings::replaceNpcNames},
            {"showPlayerIcons", &OldSettings::showPlayerIcons}, {"ownNameColor", &OldSettings::ownNameColor}};

        struct OldIntKey
        {
            const char* key;
            int OldSettings::*field;
        };
        constexpr OldIntKey kOldInts[] = {{"mobNameSize", &OldSettings::mobNameSize},
            {"playerNameSize", &OldSettings::playerNameSize}, {"selfNameSize", &OldSettings::selfNameSize},
            {"npcNameSize", &OldSettings::npcNameSize}, {"labelSize", &OldSettings::labelSize},
            {"timerSize", &OldSettings::timerSize}, {"iconSize", &OldSettings::iconSize},
            {"playerIconSize", &OldSettings::playerIconSize}, {"glowStrength", &OldSettings::glowStrength},
            {"glowSize", &OldSettings::glowSize}, {"ornamentWidth", &OldSettings::ornamentWidth},
            {"ornamentThickness", &OldSettings::ornamentThickness}, {"nameShadow", &OldSettings::nameShadow},
            {"labelShadow", &OldSettings::labelShadow}};

        struct OldColorKey
        {
            const char* key;
            Color OldSettings::*field;
        };
        constexpr OldColorKey kOldColors[] = {{"cursorColor", &OldSettings::cursorColor},
            {"subCursorColor", &OldSettings::subCursorColor}, {"outOfRangeCursorColor", &OldSettings::outOfRangeCursorColor},
            {"lockedCursorColor", &OldSettings::lockedCursorColor}, {"nameColor", &OldSettings::nameColor},
            {"textOutline", &OldSettings::textOutline}, {"glowColor", &OldSettings::glowColor},
            {"ornamentColor", &OldSettings::ornamentColor}};

        constexpr const char* kOldFontKey = "fontName";
        // Files from before the level line had its own font and shadow take the name's.
        constexpr const char* kOldLabelFontKey        = "labelFontName";
        constexpr const char* kOldLabelBoldKey        = "labelFontBold";
        constexpr const char* kOldLabelShadowColorKey = "labelShadowColor";
        // And from before each kind of name had its own size, one for all of them.
        constexpr const char* kOldOneNameSizeKey = "nameSize";
        constexpr Color kOldCursorColor          = {{1.0f, 1.0f, 1.0f}};
        constexpr const char* kOldFont           = "Trebuchet MS";
        constexpr const char* kOldShowSuffix     = "Show";
        const char* const kOldCategoryKeys[kOldCategoryCount] = {"willAttack", "wontAttack", "unknown", "nmWillAttack",
            "nmWontAttack", "placeholder"};
        constexpr const char* kOldMobIdKey = "mobId";

        // saved is the file's version: the defaults that changed before it are put right, as kVersionKey says.
        OldSettings LoadOld(SettingsStore& store, float saved)
        {
            OldSettings o;
            for (const OldBoolKey& b : kOldBools)
                o.*b.field = HeldSwitch(store, b.key).value_or(o.*b.field);
            o.mobNameSize = o.playerNameSize = o.selfNameSize = o.npcNameSize = LoadInt(store, kOldOneNameSizeKey, o.mobNameSize);
            for (const OldIntKey& i : kOldInts)
                o.*i.field = LoadInt(store, i.key, o.*i.field);
            for (const OldColorKey& c : kOldColors)
                LoadColor(store, c.key, o.*c.field);
            o.fontName         = store.GetString(kOldFontKey, kDefaultFont);
            o.labelFontName    = store.GetString(kOldLabelFontKey, o.fontName.c_str());
            o.labelFontBold    = HeldSwitch(store, kOldLabelBoldKey).value_or(o.fontBold);
            o.labelShadowColor = o.textOutline;
            LoadColor(store, kOldLabelShadowColorKey, o.labelShadowColor);
            for (int k = 0; k < kOldLabelShadeCount; ++k)
                LoadColor(store, kLabelShadeKeys[k], o.labelColor[k]);
            for (int c = 0; c < kOldCategoryCount; ++c)
            {
                const std::string base = kOldCategoryKeys[c];
                o.show[c] = HeldSwitch(store, base + kOldShowSuffix).value_or(o.show[c]);
                LoadColor(store, base, o.color[c]);
            }
            for (int i = 0; i < kOldPlayerIconCount; ++i)
                o.playerIconSide[i] = static_cast<OldIconSide>(NameIndex(kOldIconSideNames, kOldSideCount,
                    store.GetString(kOldPlayerIcons[i].key, ""), static_cast<int>(o.playerIconSide[i])));
            o.mobId = static_cast<OldMobId>(NameIndex(kOldMobIdNames, static_cast<int>(std::size(kOldMobIdNames)),
                store.GetString(kOldMobIdKey, ""), static_cast<int>(o.mobId)));
            if (saved < kRedCursorVersion && o.cursorColor == kOldCursorColor) o.cursorColor = OldSettings{}.cursorColor;
            if (saved < kBundledFontVersion)
            {
                if (o.fontName == kOldFont) o.fontName = kDefaultFont;
                if (o.labelFontName == kOldFont) o.labelFontName = kDefaultFont;
            }
            return o;
        }

        // The icons beside a name, as the fixed plate laid them: those on the left in their order, GM always last
        // of them and so nearest the name whatever its side says, then the name, then those on the right.
        std::string PlayerNameText(const OldSettings& o)
        {
            if (!o.showPlayerIcons) return kTagName;
            std::string left, right;
            for (int icon = 0; icon < kOldPlayerIconCount; ++icon)
            {
                if (icon == kOldGmIcon) continue;
                if (o.playerIconSide[icon] == OldIconSide::Left) left += kOldPlayerIcons[icon].tag;
                else if (o.playerIconSide[icon] == OldIconSide::Right) right += kOldPlayerIcons[icon].tag;
            }
            return left + kTagGm + kTagName + right;
        }

        // The look such a file had, as the designer's settings.
        void MigrateDesigner(const OldSettings& o, Settings& s)
        {
            KindSettings& mobs      = s.Kind(PlateKind::Mobs);
            KindSettings& players   = s.Kind(PlateKind::Players);
            KindSettings& self      = s.Kind(PlateKind::Self);
            KindSettings& npcs      = s.Kind(PlateKind::Npcs);
            KindSettings& pets      = s.Kind(PlateKind::Pets); // drawn as mobs then: the mobs' keys covered them
            s.detectionShown        = kAllDetection;           // such a file showed every icon, the aggression one too
            LineDesign& mobIcons    = mobs.lines[kTopLine];
            LineDesign& mobLevel    = mobs.lines[kMiddleLine];
            LineDesign& mobName     = mobs.lines[kBottomLine];
            const int base          = std::clamp(o.mobNameSize, kMinTextSize, kMaxTextSize);
            auto percent            = [&](int px) {
                const float pixels = static_cast<float>(std::clamp(px, kMinTextSize, kMaxTextSize));
                return static_cast<int>(std::lround(kPercent * pixels / static_cast<float>(base)));
            };
            // An icon's pixels as a percent of the base icon size, which such a file leaves at its default.
            auto iconScale          = [](float pixels) { return static_cast<int>(std::lround(kPercent * pixels / kDefaultIconSize)); };
            // The icons are playerIconSize percent of the name they stand beside.
            auto IconPercent        = [&](int nameSize) {
                const float pixels = static_cast<float>(std::clamp(nameSize, kMinTextSize, kMaxTextSize));
                return iconScale(static_cast<float>(o.playerIconSize) / kPercent * pixels);
            };
            auto fontOf             = [](const std::string& font) { return font == kDefaultFont ? std::string() : font; };
            auto boldOf             = [](bool bold) { return bold ? StyleBit(FontStyle::Bold) : uint8_t{0}; };
            auto setVanilla         = [](KindSettings& k, PlateKind kind) {
                for (int r = 0; r < RowCountOf(kind); ++r)
                    k.rows[r].plate = PlateMode::Vanilla;
            };
            // Such a file drew a pet's name as any mob's, where a pet row of today shows it when targeted.
            for (int r = 0; r < RowCountOf(PlateKind::Pets); ++r)
                pets.rows[r].plate = PlateMode::Shown;
            if (!o.replaceMobNames)
            {
                setVanilla(mobs, PlateKind::Mobs);
                setVanilla(pets, PlateKind::Pets);
            }
            if (!o.replacePlayerNames)
            {
                setVanilla(players, PlateKind::Players);
                setVanilla(self, PlateKind::Self);
            }
            if (!o.replaceNpcNames) setVanilla(npcs, PlateKind::Npcs);

            const Category natureCategory[kNatureCount] = {Category::WontAttack, Category::WillAttack, Category::NmWontAttack,
                Category::NmWillAttack, Category::Placeholder, Category::Unknown};
            for (int n = 0; n < kNatureCount; ++n)
            {
                const int c = CategoryIndex(natureCategory[n]);
                const bool steps = CanOutlineByNature(PlateKind::Mobs, c);
                mobs.rows[c].outline = o.show[c] ? OutlineMode::Shown : steps ? OutlineMode::ByNature : OutlineMode::Disabled;
                s.palette.aggression[n] = o.color[c];
            }
            std::ranges::copy(o.labelColor, s.palette.toughness);
            s.palette.target[static_cast<int>(TargetState::Targeted)]   = o.cursorColor;
            s.palette.target[static_cast<int>(TargetState::Locked)]     = o.lockedCursorColor;
            s.palette.target[static_cast<int>(TargetState::SubTarget)]  = o.subCursorColor;
            s.palette.target[static_cast<int>(TargetState::OutOfRange)] = o.outOfRangeCursorColor;
            s.cursorEdgeColor.custom = o.textOutline;
            // Every shadow such a file drew was of the unit before, a line's it never set included.
            auto strength = [](int before) { return Whole(ShadowStrengthOf(static_cast<float>(before))); };
            for (KindSettings& k : s.kinds)
                for (LineDesign& line : k.lines)
                {
                    line.shadowColor.custom = o.textOutline;
                    line.shadow             = strength(OldSettings{}.nameShadow);
                }
            mobLevel.shadowColor.custom = o.labelShadowColor;
            mobLevel.shadow             = strength(o.labelShadow);

            mobIcons.font = mobName.font = pets.lines[kBottomLine].font = fontOf(o.fontName);
            mobIcons.style = mobName.style = pets.lines[kBottomLine].style = boldOf(o.fontBold);
            mobLevel.font = fontOf(o.labelFontName);
            mobLevel.style = boldOf(o.labelFontBold);
            for (const PlateKind kind : {PlateKind::Players, PlateKind::Self})
            {
                LineDesign& line = s.Kind(kind).lines[kBottomLine];
                line.font        = fontOf(o.fontName);
                line.style       = boldOf(o.fontBold);
                line.text        = PlayerNameText(o);
            }
            players.lines[kBottomLine].iconSize = IconPercent(o.playerNameSize);
            self.lines[kBottomLine].iconSize    = IconPercent(o.selfNameSize);
            npcs.lines[kBottomLine].font = fontOf(o.fontName);
            npcs.lines[kBottomLine].style = boldOf(o.fontBold);

            s.baseSize                         = base;
            mobLevel.textSize                  = percent(o.labelSize);
            mobIcons.iconSize                  = iconScale(static_cast<float>(std::clamp(o.iconSize, kMinTextSize, kMaxTextSize)));
            players.lines[kBottomLine].textSize  = percent(o.playerNameSize);
            self.lines[kBottomLine].textSize     = percent(o.selfNameSize);
            npcs.lines[kBottomLine].textSize     = percent(o.npcNameSize);
            s.timerPercent                     = percent(o.timerSize);

            std::string level;
            auto append = [](std::string& text, const std::string& part) { text += (text.empty() || part.empty() ? "" : " ") + part; };
            if (o.showLabels) append(level, kTagLevelCon);
            if (o.mobId == OldMobId::LastThree) append(level, kTagId);
            if (o.mobId == OldMobId::Full) append(level, std::string(kTagServerId) + " " + kTagId);
            if (o.mobId != OldMobId::Off && o.markPlaceholders) append(level, kTagPlaceholder);
            mobLevel.text = level;
            mobIcons.text = o.showIcons ? kTagDetect : "";
            auto condition = [&]() -> LineShow {
                if (o.hideClaimed) return LineShow{false, ConditionBit(ShowCondition::Unclaimed)};
                if (o.hideClaimedByParty)
                    return LineShow{false, ConditionBit(ShowCondition::Unclaimed) | ConditionBit(ShowCondition::OthersClaim)};
                return LineShow{};
            };
            mobLevel.show = condition();
            if (!mobIcons.text.empty()) mobIcons.show = mobLevel.show;

            for (KindSettings& k : s.kinds) // such a file glowed the mobs' names alone
                for (LineDesign& line : k.lines)
                    line.glow = 0;
            mobName.glow     = o.nameGlow ? o.glowStrength : 0;
            mobName.glowSize = o.glowSize;
            if (o.ownGlowColor) mobName.glowColor = ColorPick{ColorSource::Custom, o.glowColor};
            mobs.ornament.place  = o.showOrnament ? OrnamentPlace::BelowMiddle : OrnamentPlace::Disabled;
            mobs.ornament.width  = o.ornamentWidth;
            mobs.ornament.height = o.ornamentThickness;
            if (o.ownOrnamentColor) mobs.ornament.color = ColorPick{ColorSource::Custom, o.ornamentColor};
            for (KindSettings& k : s.kinds)
            {
                k.lines[kBottomLine].shadow = strength(o.nameShadow);
                if (o.ownNameColor) k.lines[kBottomLine].color = ColorPick{ColorSource::Custom, o.nameColor};
            }
        }
    }

    bool NameplatesOn(const Settings& s)
    {
        return s.enabled && (s.nameplates || s.cursorStyle != CursorStyle::Vanilla || s.phTimers);
    }

    const char* OutlineModeKey(OutlineMode mode) { return kOutlineModeNames[static_cast<int>(mode)]; }

    void UseHeadsUpWindowDefaults(Settings& s)
    {
        const Settings d;
        s.shiftVanillaUi = true;
        s.placedUnder   = d.placedUnder;
        s.viewShifts    = d.viewShifts;
        s.pinnedWindows = {};
    }

    void UseGameWindowDefaults(Settings& s)
    {
        s.shiftVanillaUi = false;
        s.moveGameHelp  = false;
        s.pinnedWindows = {};
    }

    void UseHelpTextDefaults(Settings& s)
    {
        UseHeadsUpWindowDefaults(s);
        s.moveGameHelp = false;
        s.hideHelpBar  = true;
        s.Widget(BarWidget::GameHelp).on = true;
    }

    HelpMode WindowHelpMode(const Settings& s)
    {
        return ModeOf(s.showBar && s.Widget(BarWidget::GameHelp).on, s.hideHelpBar);
    }

    void AutoAdjustWindows(Settings& s, int band, int barOnly)
    {
        if (band == 0) return;
        const auto place = [&](HelpMode mode, int under) {
            s.placedUnder[static_cast<size_t>(mode)] = std::clamp(under, 0, kMaxWindowOffset);
            s.viewShifts[static_cast<size_t>(mode)].clear();
        };
        place(HelpMode::Off, barOnly);
        place(WindowHelpMode(s), band);
    }

    bool BarOn(const Settings& s)
    {
        return s.enabled && s.showBar;
    }

    bool ShiftsWindows(const Settings& s) { return s.shiftVanillaUi && s.barPosition != BarPosition::Custom; }
    bool ShiftsTopWindows(const Settings& s) { return s.shiftVanillaUi && s.barPosition == BarPosition::Top; }

    bool BarRuns(const Settings& s, uint8_t loginStatus)
    {
        return BarOn(s) && loginStatus == kLoginInGame;
    }

    std::vector<std::string> FontChoices(std::vector<std::string> installed, const std::string& current)
    {
        installed.push_back(current);
        installed.erase(std::remove_if(installed.begin(), installed.end(),
                            [](const std::string& name) { return name.empty() || name[0] == '@' || GameFontVariantOf(name); }),
            installed.end());
        auto lower = [](const std::string& name) {
            std::string l = name;
            for (char& ch : l)
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return l;
        };
        std::sort(installed.begin(), installed.end(), [&](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        installed.erase(std::unique(installed.begin(), installed.end(), [](const std::string& a, const std::string& b) { return SameFamily(a, b); }), installed.end());
        std::vector<std::string> choices = BundledFamilies();
        for (const std::string& name : installed)
            if (std::none_of(choices.begin(), choices.end(), [&](const std::string& had) { return SameFamily(had, name); }))
                choices.push_back(name);
        return choices;
    }

    std::vector<std::string> NameplateFontChoices(const std::vector<std::string>& fonts)
    {
        std::vector<std::string> choices{kGameFontName, kGameFontNarrowName};
        choices.insert(choices.end(), fonts.begin(), fonts.end());
        return choices;
    }

    const BarPalette& OwnPalette(const Settings& s)
    {
        return s.barTheme == BarTheme::Custom ? s.customPalette : PaletteOf(s.barTheme);
    }

    bool UsesGameFont(const Settings& s)
    {
        const auto game = [](const std::string& font) { return GameFontVariantOf(font).has_value(); };
        return game(s.defaultFont) || game(s.badgeFontName) || game(s.combatPopupFont) || std::ranges::any_of(s.kinds, [&](const KindSettings& k) {
            return std::ranges::any_of(k.lines, [&](const LineDesign& line) { return game(line.font); });
        });
    }

    namespace
    {
        // A source the pick's own dropdown does not offer, as a file from before may hold, goes back to the default.
        void ClampPick(ColorPick& pick, const ColorPick& fallback, const std::vector<ColorSource>& offered)
        {
            if (std::ranges::find(offered, pick.source) == offered.end()) pick.source = fallback.source;
            pick.custom = ClampColor(pick.custom, fallback.custom);
        }

        // conditions holds the bits of the conditions the line's kind offers: one it does not could show the line
        // while the menu, which lists only those, reads Never.
        void ClampLine(LineDesign& line, const LineDesign& d, const std::vector<ColorSource>& offered, uint32_t conditions)
        {
            std::ranges::replace(line.text, '\n', ' ');
            if (line.text.size() > kMaxTemplate)
            {
                size_t end = kMaxTemplate;
                while (end > 0 && ContinuesCharacter(line.text[end])) --end;
                line.text.resize(end);
            }
            if (line.font.size() > kMaxFontName) line.font.clear();
            if (static_cast<int>(line.align) >= kAlignCount) line.align = d.align;
            line.style &= kAllFontStyles;
            line.show.when &= conditions;
            line.textSize  = std::clamp(Stepped(line.textSize, kPercentStep), kMinSizePercent, kMaxSizePercent);
            line.iconSize  = std::clamp(Stepped(line.iconSize, kPercentStep), kMinSizePercent, kMaxSizePercent);
            line.padding   = std::clamp(line.padding, kMinLinePadding, kMaxLinePadding);
            line.offset    = std::clamp(line.offset, kMinLineOffset, kMaxLineOffset);
            line.shadow    = std::clamp(Stepped(line.shadow, kPercentStep), kMinShadow, kMaxShadow);
            line.glow      = std::clamp(Stepped(line.glow, kPercentStep), kMinGlow, kMaxGlow);
            line.glowSize  = std::clamp(Stepped(line.glowSize, kPercentStep), kMinGlowSize, kMaxGlowSize);
            ClampPick(line.color, d.color, offered);
            ClampPick(line.shadowColor, d.shadowColor, offered);
            ClampPick(line.glowColor, d.glowColor, offered);
            if (line.syncWith < 0 || line.syncWith >= kPlateLines) line.syncWith = kNoSync;
        }

        // A cycle of syncs is cut at its highest-numbered line, so the lower line keeps its source.
        void BreakSyncCycles(LineDesign (&lines)[kPlateLines])
        {
            for (int start = 0; start < kPlateLines; ++start)
            {
                int at = start, highest = start;
                for (int step = 0; step < kPlateLines; ++step)
                {
                    at = lines[at].syncWith;
                    if (at == kNoSync) break;
                    highest = std::max(highest, at);
                    if (at == start)
                    {
                        lines[highest].syncWith = kNoSync;
                        break;
                    }
                }
            }
        }

        void ClampDesigner(Settings& s, const Settings& d)
        {
            s.scaleMax = std::max(s.scaleMax, s.scaleMin);
            for (int k = 0; k < kPlateKindCount; ++k)
            {
                KindSettings& kind = s.kinds[k];
                const KindSettings& defaults = d.kinds[k];
                const std::vector<ColorSource> text = SourcesFor(static_cast<PlateKind>(k), true);
                const std::vector<ColorSource> plain = SourcesFor(static_cast<PlateKind>(k), false);
                uint32_t conditions = 0;
                for (const ShowCondition condition : ConditionsFor(static_cast<PlateKind>(k)))
                    conditions |= ConditionBit(condition);
                for (int r = 0; r < kMaxRows; ++r)
                {
                    RowSettings& row = kind.rows[r];
                    if (static_cast<int>(row.plate) >= kPlateModeCount) row.plate = defaults.rows[r].plate;
                    if (static_cast<int>(row.outline) >= kOutlineModeCount ||
                        (row.outline == OutlineMode::ByNature && !CanOutlineByNature(static_cast<PlateKind>(k), r)))
                        row.outline = defaults.rows[r].outline;
                    ClampPick(row.outlineColor, defaults.rows[r].outlineColor, plain);
                }
                for (int n = 0; n < kPlateLines; ++n)
                    ClampLine(kind.lines[n], defaults.lines[n], text, conditions);
                BreakSyncCycles(kind.lines);
                OrnamentSettings& o = kind.ornament;
                if (static_cast<int>(o.place) >= kOrnamentPlaceCount) o.place = defaults.ornament.place;
                o.width  = std::clamp(o.width, kMinOrnamentWidth, kMaxOrnamentWidth);
                o.height = std::clamp(o.height, kMinOrnamentThickness, kMaxOrnamentThickness);
                ClampPick(o.color, defaults.ornament.color, plain);
                PlateBarSettings& bars = kind.bars;
                if (static_cast<int>(bars.place) >= kPlateBarPlaceCount) bars.place = defaults.bars.place;
                bars.padding = std::clamp(bars.padding, kMinPlateBarPadding, kMaxPlateBarPadding);
                bars.width   = std::clamp(bars.width, kMinPlateBarWidth, kMaxPlateBarWidth);
                bars.height  = std::clamp(bars.height, kMinPlateBarHeight, kMaxPlateBarHeight);
                ClampPick(bars.hpColor, defaults.bars.hpColor, plain);
                bars.mpColor = ClampColor(bars.mpColor, defaults.bars.mpColor);
                kind.maxIcons = std::clamp(kind.maxIcons, 1, kCountedIcons);
            }
            for (int OpacitySettings::*percent : {&OpacitySettings::noTarget, &OpacitySettings::notTargeted, &OpacitySettings::targeted})
                s.opacity.*percent = std::clamp(Stepped(s.opacity.*percent, kPercentStep), kMinOpacity, kMaxOpacity);
            s.opacity.range = ClampFloat(s.opacity.range, kMinOutlineDistance, kMaxOutlineDistance, d.opacity.range);
            Palette fallback = d.palette;
            const std::vector<PaletteEntry> entries = PaletteEntries(s.palette), defaults = PaletteEntries(fallback);
            for (size_t i = 0; i < entries.size(); ++i)
                *entries[i].color = ClampColor(*entries[i].color, *defaults[i].color);
            if (s.defaultFont.empty() || s.defaultFont.size() > kMaxFontName) s.defaultFont = d.defaultFont;
            s.detectionShown &= kAllDetection;
        }
    }

    std::string NoticeSoundKey(int choice)
    {
        if (choice == kChimeSound) return kChimeSoundKey;
        if (choice < kFirstCallChoice || choice >= kNoticeSoundCount) return kNoSoundKey;
        return kCallSoundPrefix + std::to_string(choice - kFirstCallChoice);
    }

    int NoticeSoundChoice(std::string_view key)
    {
        for (int choice = 0; choice < kNoticeSoundCount; ++choice)
            if (NoticeSoundKey(choice) == key) return choice;
        return kNoSound;
    }

    int DefaultCursorWidth() { return NaturalCursorWidth(CursorStyle::Feather, kDefaultCursorHeight); }

    const char* CursorStyleName(CursorStyle style) { return kCursorStyleNames[static_cast<int>(style)]; }

    bool IsFolderFileName(std::string_view name)
    {
        return !name.empty() && name.size() <= kMaxFileName && name.find_first_of(kPathCharacters) == std::string_view::npos;
    }

    std::vector<ColorSource> CombatPopupSources(PopupType type)
    {
        if (type == PopupType::Skillchain) return {ColorSource::Custom, ColorSource::Game, ColorSource::Element};
        return {ColorSource::Custom, ColorSource::Game};
    }

    Settings Clamp(Settings s)
    {
        const Settings d;
        for (const FloatKey& f : kFloats)
            s.*f.field = ClampFloat(s.*f.field, f.lo, f.hi, d.*f.field);
        for (const IntKey& i : kInts)
            s.*i.field = std::clamp(Stepped(s.*i.field, i.step), i.lo, i.hi);
        for (const IntKey& i : kRebasedInts)
            s.*i.field = std::clamp(Stepped(s.*i.field, i.step), i.lo, i.hi);
        s.smoothness = SmoothnessCopies(SmoothnessLevelOf(s.smoothness));
        if (s.badgeFontName.size() > kMaxFontName) s.badgeFontName = d.badgeFontName;
        if (s.barTitleFont.size() > kMaxFontName) s.barTitleFont = d.barTitleFont;
        if (s.barTextFont.size() > kMaxFontName) s.barTextFont = d.barTextFont;
        if (s.combatPopupFont.size() > kMaxFontName) s.combatPopupFont = d.combatPopupFont;
        if (std::ranges::find(kPopupFontWeights, s.combatPopupFontWeight) == std::end(kPopupFontWeights))
            s.combatPopupFontWeight = d.combatPopupFontWeight;
        for (uint8_t& row : s.combatPopupFilter.shown)
            row &= kAllPopupTargets;
        s.combatPopupPlacement.shown &= kAllPopupTypes;
        if (static_cast<int>(s.combatPopupFilter.onEnemies) >= kPopupActorsCount) s.combatPopupFilter.onEnemies = d.combatPopupFilter.onEnemies;
        if (static_cast<int>(s.combatPopupMode) >= kPopupModeCount) s.combatPopupMode = d.combatPopupMode;
        std::vector<uint8_t> keys;
        for (const uint8_t vk : s.keepPointerKeys)
        {
            const uint8_t key = BindableKey(vk);
            if (key != 0 && std::ranges::find(keys, key) == keys.end() && keys.size() < kMaxKeptKeys) keys.push_back(key);
        }
        s.keepPointerKeys = std::move(keys);
        s.screenshotKey   = BindableKey(s.screenshotKey);
        s.pinnedWindows   = WindowPlacesFrom(WindowPlaceText(s.pinnedWindows));
        s.menuPlaces      = MenuPlacesFrom(WindowPlaceText(s.menuPlaces));
        for (size_t m = 0; m < kHelpModes; ++m)
        {
            s.placedUnder[m] = std::clamp(s.placedUnder[m], 0, kMaxWindowOffset);
            s.viewShifts[m]  = ViewShiftsFrom(ViewShiftsText(s.viewShifts[m]), WindowViews());
        }
        for (const ColorKey& c : kColors)
            s.*c.field = ClampColor(s.*c.field, d.*c.field);
        const bool named = IsFolderFileName(s.cursorFile);
        if (!named) s.cursorFile.clear();
        if (static_cast<int>(s.cursorStyle) >= kCursorStyleCount || (s.cursorStyle == CursorStyle::File && !named))
            s.cursorStyle = d.cursorStyle;
        const bool pointerNamed = IsFolderFileName(s.pointerFile);
        if (!pointerNamed) s.pointerFile.clear();
        if (static_cast<int>(s.pointerIcon) >= kPointerIconCount || (s.pointerIcon == PointerIcon::File && !pointerNamed))
            s.pointerIcon = d.pointerIcon;
        ClampPick(s.cursorColor, d.cursorColor, CursorSources());
        ClampPick(s.cursorEdgeColor, d.cursorEdgeColor, CursorSources());
        for (int t = 0; t < kPopupTypeCount; ++t)
            ClampPick(s.combatPopupColors[t], d.combatPopupColors[t], CombatPopupSources(static_cast<PopupType>(t)));
        if (static_cast<int>(s.barTheme) >= kBarThemeCount) s.barTheme = d.barTheme;
        if (static_cast<int>(s.customPalette.shape) >= kBarShapeCount) s.customPalette.shape = d.customPalette.shape;
        s.customPalette.border = std::clamp(s.customPalette.border, 0, kMaxStripBorder);
        s.customPalette.windowType = std::clamp(s.customPalette.windowType, kFollowGameWindow, kWindowTypes);
        s.statusIcons = std::clamp(s.statusIcons, kVanillaStatusIcons, kStatusPackCount - 1);
        if (!IsFolderFileName(s.customThemeName)) s.customThemeName = kUnnamedTheme;
        for (int slot = 0; slot < kPanelSlots; ++slot)
        {
            WidgetOptions& w = s.widgets[slot];
            const WidgetOptions fresh;
            const BarWidget kind = WidgetInSlot(slot).kind;
            w.design = Whole(kind, std::move(w.design));
            w.popup  = kind == BarWidget::Custom ? WholePopup(std::move(w.popup)) : DefaultPopupDesign(kind);
            for (int WidgetOptions::* const which : {&WidgetOptions::currency, &WidgetOptions::secondCurrency})
                if (w.*which < kYourConquestCurrency || w.*which >= kCurrencyCount) w.*which = fresh.*which;
            for (int WidgetOptions::* const which : {&WidgetOptions::bag, &WidgetOptions::secondBag})
                if (w.*which < 0 || w.*which >= kContainerCount) w.*which = fresh.*which;
            if (SkillKey(w.skill) == nullptr) w.skill = fresh.skill;
            if (w.clockZone && static_cast<int>(*w.clockZone) >= kClockZoneCount) w.clockZone = fresh.clockZone;
            if (static_cast<int>(w.weatherIcons) >= kCustomIconsCount) w.weatherIcons = fresh.weatherIcons;
            if (static_cast<int>(w.iconSide) >= kIconSideCount) w.iconSide = fresh.iconSide;
            if (static_cast<int>(w.align) >= kWidgetAlignCount) w.align = fresh.align;
            if (w.clockSecondZone && static_cast<int>(*w.clockSecondZone) >= kClockZoneCount) w.clockSecondZone = fresh.clockSecondZone;
            w.linkPadding  = std::clamp(w.linkPadding, 0, kMaxWidgetSpacing);
            w.expBarWidth  = std::clamp(w.expBarWidth, kMinExpBarWidth, kMaxExpBarWidth);
            w.expBarHeight = std::clamp(w.expBarHeight, kMinExpBarHeight, kMaxExpBarHeight);
            w.targetDetection &= kAllDetection;
            if (w.worldRoute < kNearestRoute || w.worldRoute >= static_cast<int>(TravelRoutes().size())) w.worldRoute = fresh.worldRoute;
            if (w.worldShop < 0 || w.worldShop >= static_cast<int>(GuildShops().size())) w.worldShop = fresh.worldShop;
            for (int& guild : w.worldTurnIns)
                if (guild < kAutoGuild || guild >= kCraftGuilds) guild = kAutoGuild;
            if (w.spacing) w.spacing = std::clamp(*w.spacing, 0, kMaxWidgetSpacing);
            if (w.padding) w.padding = std::clamp(*w.padding, 0, kMaxWidgetPadding);
            if (w.rounding) w.rounding = std::clamp(*w.rounding, 0, kMaxRounding);
            if (w.iconScale) w.iconScale = std::clamp(Stepped(*w.iconScale, kPercentStep), kMinIconScale, kMaxIconScale);
            if (w.fontRatio) w.fontRatio = std::clamp(*w.fontRatio, kMinFontRatio, kMaxFontRatio);
            if (w.fontSize) w.fontSize = std::clamp(*w.fontSize, kMinWidgetFontSize, kMaxWidgetFontSize);
            if (w.lineSeparation) w.lineSeparation = std::clamp(*w.lineSeparation, kMinLineSeparation, kMaxLineSeparation);
            if (w.popupTextScale) w.popupTextScale = std::clamp(*w.popupTextScale, kMinPopupScale, kMaxPopupScale);
            for (std::string* font : {&w.titleFont, &w.textFont})
                if (font->size() > kMaxFontName) font->clear();
            if (w.name.size() > kMaxWidgetName)
            {
                size_t end = kMaxWidgetName;
                while (end > 0 && ContinuesCharacter(w.name[end])) --end;
                w.name.resize(end);
            }
            if (const PanelWidget widget = WidgetInSlot(slot); widget.kind == BarWidget::Custom && w.name.empty())
                w.name = CreatedWidgetName(widget);
        }
        if (MenuFontNamed(s.menuFont) == nullptr) s.menuFont = d.menuFont;
        if (static_cast<int>(s.helpBarAnchor) >= kHelpAnchorCount) s.helpBarAnchor = d.helpBarAnchor;
        if (static_cast<int>(s.noticeAnchor) >= kHelpAnchorCount) s.noticeAnchor = d.noticeAnchor;
        if (static_cast<int>(s.noticeAlign) >= kHelpAnchorCount) s.noticeAlign = d.noticeAlign;
        if (static_cast<int>(s.noticeEdge) >= kNoticeEdgeCount) s.noticeEdge = d.noticeEdge;
        if (static_cast<int>(s.barPosition) >= kBarPositionCount) s.barPosition = d.barPosition;
        if (static_cast<int>(s.partyNoticePlace) >= kInvitePlaceCount) s.partyNoticePlace = d.partyNoticePlace;
        if (static_cast<int>(s.noticeFit) >= kNoticeFitCount) s.noticeFit = d.noticeFit;
        if (static_cast<int>(s.noticeStyle) >= kNoticeStyleCount) s.noticeStyle = d.noticeStyle;
        for (int Settings::* field : kNoticeSoundFields)
            if (s.*field < 0 || s.*field >= kNoticeSoundCount) s.*field = d.*field;
        ClampDesigner(s, d);
        for (StatusBadgeRule& status : s.statusBadges)
        {
            status.weakRank   = std::clamp(status.weakRank, kNoWeakRank, kMaxWeakRank);
            status.resistRank = std::clamp(status.resistRank, kMinResistRank, kNoResistRank);
        }
        // A linked widget sits just after its own in the layout too, as the panel draws it.
        s.barSections = Panel(s).placement;
        return s;
    }

    namespace
    {
        // A copy's key: the first copy's as files have always had it, the others' after it with their number.
        std::string CopyKey(const std::string& key, PanelWidget w)
        {
            return w.copy == 0 ? key : key + "_" + std::to_string(w.copy + 1);
        }

        void LoadWidget(SettingsStore& store, PanelWidget w, WidgetOptions& o)
        {
            const std::string widget = kBarWidgetKeys[static_cast<int>(w.kind)];
            const auto flag = [&](const std::string& key, bool fallback) { return HeldSwitch(store, CopyKey(key, w)).value_or(fallback); };
            const auto text = [&](const char* key) { return store.GetString(CopyKey(key, w).c_str(), ""); };
            const auto number = [&](const std::string& key, int fallback) { return LoadInt(store, CopyKey(key, w), fallback); };
            o.on         = flag(widget, o.on);
            if (w.kind == BarWidget::StatusTimers) o.pinDesign = StatusDesignFrom(text((widget + kPinDesignSuffix).c_str()));
            else if (HasDesigner(w.kind)) o.design = DesignFrom(w.kind, text((widget + kDesignSuffix).c_str()));
            if (w.kind == BarWidget::Custom) o.name = text((widget + kNameSuffix).c_str());
            if (w.kind == BarWidget::Custom) o.popup = PopupDesignFrom(w.kind, text((widget + kPopupDesignSuffix).c_str()));
            o.combine    = PanelWidgetNamed(text((widget + kCombineSuffix).c_str()));
            o.linkPadding = number(widget + kLinkPaddingSuffix, o.linkPadding);
            {
                std::istringstream words(text((widget + kPopupSpotSuffix).c_str()));
                std::string across, down;
                PopupSpot spot;
                if (words >> across >> spot.x >> down >> spot.y && (across == kSpotLeft || across == kSpotRight) &&
                    (down == kSpotTop || down == kSpotBottom))
                {
                    spot.fromRight  = across == kSpotRight;
                    spot.fromBottom = down == kSpotBottom;
                    o.popupSpot     = spot;
                }
            }
            if (IconPartOf(w.kind))
                o.iconSide = static_cast<IconSide>(NameIndex(kIconSideNames, kIconSideCount,
                    text((widget + kIconSideSuffix).c_str()), static_cast<int>(o.iconSide)));
            if (Aligns(w.kind))
                o.align = static_cast<WidgetAlign>(NameIndex(kWidgetAlignNames, kWidgetAlignCount,
                    text((widget + kAlignSuffix).c_str()), static_cast<int>(o.align)));
            if (HasOwnLooks(w.kind))
            {
                const auto own = [&](const char* suffix) { return HeldNumber(store, CopyKey(widget + suffix, w)); };
                const auto whole = [&](const char* suffix) {
                    const std::optional<float> held = own(suffix);
                    return held ? std::optional<int>(Whole(*held)) : std::nullopt;
                };
                o.spacing        = whole(kOwnSpacingSuffix);
                o.padding        = whole(kOwnPaddingSuffix);
                o.rounding       = whole(kOwnRoundingSuffix);
                o.iconScale      = whole(kOwnIconScaleSuffix);
                o.fontSize       = whole(kOwnFontSizeSuffix);
                o.fontRatio      = own(kOwnFontRatioSuffix);
                o.lineSeparation = own(kOwnLineSeparationSuffix);
                o.popupTextScale = own(kOwnPopupScaleSuffix);
                o.uniformFont    = flag(widget + kOwnUniformFontSuffix, o.uniformFont);
                const std::string background = widget + kOwnBackgroundSuffix;
                if (!text(background.c_str()).empty()) o.background = flag(background, false);
                o.titleFont = text((widget + kOwnTitleFontSuffix).c_str());
                o.textFont  = text((widget + kOwnTextFontSuffix).c_str());
            }
            switch (w.kind)
            {
            case BarWidget::Currency:
                for (const auto& [key, which] : {std::pair{kBarCurrencyKey, &WidgetOptions::currency},
                         std::pair{kBarSecondCurrencyKey, &WidgetOptions::secondCurrency}})
                {
                    const std::string held = text(key);
                    if (held == kYourConquestPoints) o.*which = kYourConquestCurrency;
                    else if (const std::optional<int> currency = CurrencyOfKey(held)) o.*which = *currency;
                }
                break;
            case BarWidget::Bags:
                o.bag       = number(kBarBagKey, o.bag);
                o.secondBag = number(kBarSecondBagKey, o.secondBag);
                break;
            case BarWidget::Weather:
                o.weatherIcons = static_cast<CustomIcons>(
                    NameIndex(kCustomIconsNames, kCustomIconsCount, text(kWeatherIconsKey), static_cast<int>(o.weatherIcons)));
                break;
            case BarWidget::World:
            {
                const std::string route = text(kWorldRouteKey), shop = text(kWorldShopKey);
                for (size_t r = 0; r < TravelRoutes().size(); ++r)
                    if (route == TravelRoutes()[r].name) o.worldRoute = static_cast<int>(r);
                for (size_t g = 0; g < GuildShops().size(); ++g)
                    if (shop == GuildShops()[g].shops) o.worldShop = static_cast<int>(g);
                for (size_t n = 0; n < o.worldTurnIns.size(); ++n)
                    if (const std::optional<int> guild = CraftGuildNamed(text(kWorldTurnInKeys[n]))) o.worldTurnIns[n] = *guild;
                break;
            }
            case BarWidget::Zone:
                o.zoneId = flag(kZoneIdKey, o.zoneId);
                break;
            case BarWidget::Performance:
                o.memText = flag(kMemTextKey, o.memText);
                break;
            case BarWidget::HomePoint:
                o.wrapText = flag(kHomePointWrapKey, o.wrapText);
                break;
            case BarWidget::Dps:
                o.dpsPets   = flag(kDpsPetsKey, o.dpsPets);
                o.dpsDamage = flag(kDpsDamageKey, o.dpsDamage);
                break;
            case BarWidget::Skills:
                if (const std::optional<int> skill = SkillNamed(text(kBarSkillKey))) o.skill = *skill;
                o.skillBarBottom = flag(kSkillBarBottomKey, o.skillBarBottom);
                o.skillOrder     = static_cast<SkillOrder>(
                    NameIndex(kSkillOrderNames, kSkillOrderCount, text(kSkillOrderKey), static_cast<int>(o.skillOrder)));
                o.skillsShowMagic = flag(kSkillsMagicKey, o.skillsShowMagic);
                break;
            case BarWidget::Fishing:
                o.fishingBaits = static_cast<FishBaits>(NameIndex(kFishingBaitsNames, kFishBaitsCount, text(kFishingBaitsKey),
                    static_cast<int>(o.fishingBaits)));
                for (size_t card = 0; card < o.fishingSorts.size(); ++card)
                    o.fishingSorts[card] = FishSortFrom(text(kFishingSortKeys[card]));
                o.fishingBait = OneOf(BaitIds(), number(kFishingBaitKey, 0));
                o.fishingRod  = OneOf(RodIds(), number(kFishingRodKey, 0));
                break;
            case BarWidget::StatusTimers:
                o.statusDisplay = static_cast<StatusDisplay>(NameIndex(kStatusDisplayNames, kStatusDisplayCount,
                    text(kStatusDisplayKey), static_cast<int>(o.statusDisplay)));
                o.statusBackground = flag(kStatusBackgroundKey, o.statusBackground);
                o.timerFormat = static_cast<TimerFormat>(NameIndex(kTimerFormatNames, kTimerFormatCount,
                    text(kTimerFormatKey), static_cast<int>(o.timerFormat)));
                o.statusActiveOnly = flag(kStatusActiveOnlyKey, o.statusActiveOnly);
                break;
            case BarWidget::EarthTime:
            {
                // kClockZoneCount for a name of none of them, as kLocalZone is.
                if (const int zone = NameIndex(kClockZoneNames, kClockZoneCount, text(kClockZoneKey), kClockZoneCount); zone < kClockZoneCount)
                    o.clockZone = static_cast<ClockZone>(zone);
                const std::string second = text(kClockSecondZoneKey);
                if (const int zone = NameIndex(kClockZoneNames, kClockZoneCount, second, kClockZoneCount); zone < kClockZoneCount)
                    o.clockSecondZone = static_cast<ClockZone>(zone);
                else if (second == kLocalZone)
                    o.clockSecondZone.reset();
                o.clock24      = flag(kClock24Key, o.clock24);
                o.clockSeconds = flag(kClockSecondsKey, o.clockSeconds);
                o.dateFormat   = static_cast<DateFormat>(
                    NameIndex(kDateFormatNames, kDateFormatCount, text(kDateFormatKey), static_cast<int>(o.dateFormat)));
                break;
            }
            case BarWidget::Job:
            {
                o.jobText  = static_cast<JobText>(NameIndex(kJobTextNames, kJobTextCount, text(kJobTextKey), static_cast<int>(o.jobText)));
                o.syncedLevel  = flag(kSyncedLevelKey, o.syncedLevel);
                o.expBarWidth  = number(kExpBarWidthKey, o.expBarWidth);
                o.expBarHeight = number(kExpBarHeightKey, o.expBarHeight);
                if (const std::string barText = text(kExpBarTextKey); barText == kNoExpBarText)
                    o.expBarText.reset();
                else if (const int at = NameIndex(kExpTextNames, kExpTextCount, barText, -1); at >= 0)
                    o.expBarText = static_cast<ExpText>(at);
                for (const auto& [key, align] : kJobAligns)
                    o.*align = static_cast<Align>(NameIndex(kAlignNames, kAlignCount, text(key), static_cast<int>(o.*align)));
                for (const auto& [key, color] : kExpBarColors)
                    o.*color = HeldHex(store, CopyKey(key, w));
                break;
            }
            case BarWidget::Target:
                o.targetDetection = static_cast<uint32_t>(
                    std::clamp(number(kTargetDetectionKey, static_cast<int>(o.targetDetection)), 0, static_cast<int>(kAllDetection)));
                o.targetShows    = static_cast<uint8_t>(
                    std::clamp(number(kTargetShowsKey, o.targetShows), 0, static_cast<int>(kAllTargetShows)));
                break;
            default: break;
            }
        }

        void SaveWidget(SettingsStore& store, PanelWidget w, const WidgetOptions& o)
        {
            const std::string widget = kBarWidgetKeys[static_cast<int>(w.kind)];
            const auto flag = [&](const std::string& key, bool v) { StoreBool(store, CopyKey(key, w), v); };
            const auto text = [&](const char* key, const char* v) { store.Set(CopyKey(key, w).c_str(), v); };
            flag(widget, o.on);
            if (w.kind == BarWidget::StatusTimers) text((widget + kPinDesignSuffix).c_str(), StatusDesignText(o.pinDesign).c_str());
            else if (HasDesigner(w.kind)) text((widget + kDesignSuffix).c_str(), DesignText(w.kind, o.design).c_str());
            if (w.kind == BarWidget::Custom) text((widget + kNameSuffix).c_str(), o.name.c_str());
            if (w.kind == BarWidget::Custom) text((widget + kPopupDesignSuffix).c_str(), PopupDesignText(o.popup).c_str());
            text((widget + kCombineSuffix).c_str(), o.combine ? PanelWidgetName(*o.combine).c_str() : "");
            StoreFloat(store, CopyKey(widget + kLinkPaddingSuffix, w), static_cast<float>(o.linkPadding));
            if (IconPartOf(w.kind)) text((widget + kIconSideSuffix).c_str(), kIconSideNames[static_cast<int>(o.iconSide)]);
            if (Aligns(w.kind)) text((widget + kAlignSuffix).c_str(), kWidgetAlignNames[static_cast<int>(o.align)]);
            const std::optional<PopupSpot>& spot = o.popupSpot;
            text((widget + kPopupSpotSuffix).c_str(),
                spot ? (std::string(spot->fromRight ? kSpotRight : kSpotLeft) + " " + std::to_string(spot->x) + " " +
                        (spot->fromBottom ? kSpotBottom : kSpotTop) + " " + std::to_string(spot->y)).c_str()
                     : "");
            if (HasOwnLooks(w.kind))
            {
                const auto own = [&](const char* suffix, const auto& value) {
                    if (value)
                        StoreFloat(store, CopyKey(widget + suffix, w), static_cast<float>(*value));
                    else
                        text((widget + suffix).c_str(), "");
                };
                own(kOwnSpacingSuffix, o.spacing);
                own(kOwnPaddingSuffix, o.padding);
                own(kOwnRoundingSuffix, o.rounding);
                own(kOwnIconScaleSuffix, o.iconScale);
                own(kOwnFontSizeSuffix, o.fontSize);
                own(kOwnFontRatioSuffix, o.fontRatio);
                own(kOwnLineSeparationSuffix, o.lineSeparation);
                own(kOwnPopupScaleSuffix, o.popupTextScale);
                flag(widget + kOwnUniformFontSuffix, o.uniformFont);
                if (o.background)
                    flag(widget + kOwnBackgroundSuffix, *o.background);
                else
                    text((widget + kOwnBackgroundSuffix).c_str(), "");
                text((widget + kOwnTitleFontSuffix).c_str(), o.titleFont.c_str());
                text((widget + kOwnTextFontSuffix).c_str(), o.textFont.c_str());
            }
            switch (w.kind)
            {
            case BarWidget::Currency:
                for (const auto& [key, which] : {std::pair{kBarCurrencyKey, o.currency}, std::pair{kBarSecondCurrencyKey, o.secondCurrency}})
                    text(key, which == kYourConquestCurrency ? kYourConquestPoints : kCurrencyTable[which].key);
                break;
            case BarWidget::Bags:
                StoreFloat(store, CopyKey(kBarBagKey, w), static_cast<float>(o.bag));
                StoreFloat(store, CopyKey(kBarSecondBagKey, w), static_cast<float>(o.secondBag));
                break;
            case BarWidget::Weather: text(kWeatherIconsKey, kCustomIconsNames[static_cast<int>(o.weatherIcons)]); break;
            case BarWidget::World:
                text(kWorldRouteKey, o.worldRoute == kNearestRoute ? kNearestRouteName : TravelRoutes()[static_cast<size_t>(o.worldRoute)].name);
                text(kWorldShopKey, GuildShops()[static_cast<size_t>(o.worldShop)].shops);
                for (size_t n = 0; n < o.worldTurnIns.size(); ++n)
                    text(kWorldTurnInKeys[n], o.worldTurnIns[n] == kAutoGuild ? kAutoGuildName : CraftGuildName(o.worldTurnIns[n]));
                break;
            case BarWidget::Zone:
                flag(kZoneIdKey, o.zoneId);
                break;
            case BarWidget::Performance:
                flag(kMemTextKey, o.memText);
                break;
            case BarWidget::HomePoint:
                flag(kHomePointWrapKey, o.wrapText);
                break;
            case BarWidget::Dps:
                flag(kDpsPetsKey, o.dpsPets);
                flag(kDpsDamageKey, o.dpsDamage);
                break;
            case BarWidget::Skills:
                text(kBarSkillKey, SkillKey(o.skill));
                flag(kSkillBarBottomKey, o.skillBarBottom);
                text(kSkillOrderKey, kSkillOrderNames[static_cast<int>(o.skillOrder)]);
                flag(kSkillsMagicKey, o.skillsShowMagic);
                break;
            case BarWidget::Fishing:
                text(kFishingBaitsKey, kFishingBaitsNames[static_cast<int>(o.fishingBaits)]);
                for (size_t card = 0; card < o.fishingSorts.size(); ++card)
                    text(kFishingSortKeys[card], FishSortText(o.fishingSorts[card]).c_str());
                text(kFishingBaitKey, std::to_string(o.fishingBait).c_str());
                text(kFishingRodKey, std::to_string(o.fishingRod).c_str());
                break;
            case BarWidget::StatusTimers:
                text(kStatusDisplayKey, kStatusDisplayNames[static_cast<int>(o.statusDisplay)]);
                flag(kStatusBackgroundKey, o.statusBackground);
                text(kTimerFormatKey, kTimerFormatNames[static_cast<int>(o.timerFormat)]);
                flag(kStatusActiveOnlyKey, o.statusActiveOnly);
                break;
            case BarWidget::EarthTime:
                text(kClockZoneKey, o.clockZone ? kClockZoneNames[static_cast<int>(*o.clockZone)] : kLocalZone);
                text(kClockSecondZoneKey, o.clockSecondZone ? kClockZoneNames[static_cast<int>(*o.clockSecondZone)] : kLocalZone);
                flag(kClock24Key, o.clock24);
                flag(kClockSecondsKey, o.clockSeconds);
                text(kDateFormatKey, kDateFormatNames[static_cast<int>(o.dateFormat)]);
                break;
            case BarWidget::Job:
                text(kJobTextKey, kJobTextNames[static_cast<int>(o.jobText)]);
                flag(kSyncedLevelKey, o.syncedLevel);
                StoreFloat(store, CopyKey(kExpBarWidthKey, w), static_cast<float>(o.expBarWidth));
                StoreFloat(store, CopyKey(kExpBarHeightKey, w), static_cast<float>(o.expBarHeight));
                text(kExpBarTextKey, o.expBarText ? kExpTextNames[static_cast<int>(*o.expBarText)] : kNoExpBarText);
                for (const auto& [key, align] : kJobAligns)
                    text(key, kAlignNames[static_cast<int>(o.*align)]);
                for (const auto& [key, color] : kExpBarColors)
                    if (o.*color) StoreHex(store, CopyKey(key, w), *(o.*color));
                    else text(key, kThemeColor);
                break;
            case BarWidget::Target:
                StoreFloat(store, CopyKey(kTargetDetectionKey, w), static_cast<float>(o.targetDetection));
                StoreFloat(store, CopyKey(kTargetShowsKey, w), static_cast<float>(o.targetShows));
                break;
            default: break;
            }
        }
    }

    WidgetOptions NewWidget(PanelWidget widget)
    {
        WidgetOptions o;
        o.on         = widget.copy > 0 || kBarWidgetDefaults[static_cast<int>(widget.kind)];
        o.design     = DefaultDesign(widget.kind);
        if (widget.kind == BarWidget::Custom) o.name = CreatedWidgetName(widget);
        o.popup      = DefaultPopupDesign(widget.kind);
        if (widget.kind == BarWidget::EarthTime || widget.kind == BarWidget::Skills) o.iconSide = IconSide::Hide;
        o.uniformFont = widget.kind == BarWidget::HomePoint || widget.kind == BarWidget::StatusTimers || widget.kind == BarWidget::PhTimers;
        return o;
    }

    std::array<WidgetOptions, kPanelSlots> DefaultWidgets()
    {
        std::array<WidgetOptions, kPanelSlots> widgets;
        for (int slot = 0; slot < kPanelSlots; ++slot)
            widgets[slot] = NewWidget(WidgetInSlot(slot));
        return widgets;
    }

    bool Shows(const Settings& s, PanelWidget widget)
    {
        return s.Widget(widget).on && (IsFirstCopy(widget) || Placed(s.barSections, widget));
    }

    bool AnyCopyShown(const Settings& s, BarWidget widget)
    {
        for (int copy = 0; copy < CopiesOf(widget); ++copy)
            if (Shows(s, PanelWidget{widget, copy})) return true;
        return false;
    }

    bool PhTimersRun(const Settings& s)
    {
        return s.enabled && (s.phTimers || (BarOn(s) && AnyCopyShown(s, BarWidget::PhTimers)));
    }

    std::optional<PanelWidget> CloneWidget(Settings& s, PanelWidget widget)
    {
        const std::optional<PanelWidget> added = AddCopy(s.barSections, widget.kind);
        if (!added) return added;
        WidgetOptions& clone = s.Widget(*added) = s.Widget(widget);
        clone.on             = true;
        clone.combine.reset();
        if (added->kind == BarWidget::Custom) clone.name = CreatedWidgetName(*added);
        return added;
    }

    std::string CreatedWidgetName(PanelWidget widget)
    {
        return widget.copy == 0 ? kCreatedWidgetName : kCreatedWidgetName + (" " + std::to_string(widget.copy + 1));
    }

    std::optional<PanelWidget> CreateWidget(Settings& s)
    {
        const std::optional<PanelWidget> made = AddCreated(s.barSections);
        if (made)
        {
            s.Widget(*made)    = NewWidget(*made);
            s.Widget(*made).on = true;
        }
        return made;
    }

    void RemoveWidgetCopy(Settings& s, PanelWidget widget)
    {
        if (!RemoveCopy(s.barSections, widget)) return;
        s.Widget(widget) = NewWidget(widget);
        for (WidgetOptions& o : s.widgets)
            if (o.combine == widget) o.combine.reset();
    }

    std::vector<PanelWidget> CombineChoices(const Settings& s, PanelWidget widget)
    {
        std::vector<PanelWidget> choices;
        if (!Combines(widget.kind)) return choices;
        const auto taken = [&](PanelWidget other) {
            for (int slot = 0; slot < kPanelSlots; ++slot)
                if (WidgetInSlot(slot) != widget && s.widgets[slot].combine == other) return true;
            return false;
        };
        const auto leadsBack = [&](PanelWidget other) {
            int steps = 0;
            for (std::optional<PanelWidget> on = other; on && steps <= kPanelSlots; on = s.Widget(*on).combine, ++steps)
                if (*on == widget) return true;
            return false;
        };
        for (const std::vector<PanelWidget>& section : s.barSections)
            for (const PanelWidget other : section)
                if (other != widget && Combines(other.kind) && !taken(other) && !leadsBack(other)) choices.push_back(other);
        return choices;
    }

    PanelGroups Panel(const Settings& s)
    {
        CombineLinks links{};
        for (int slot = 0; slot < kPanelSlots; ++slot)
            links[slot] = s.widgets[slot].combine;
        return Combine(s.barSections, links);
    }

    std::vector<PanelWidget> PillSettings(const Settings& s, PanelWidget head)
    {
        std::vector<PanelWidget> on;
        for (const PanelWidget w : Members(Panel(s), head))
            if (s.Widget(w).on) on.push_back(w);
        return on.empty() ? std::vector<PanelWidget>{head} : on;
    }

    namespace
    {
        constexpr const char* kDefaultsSection = "settings";

        // A settings file over HeadsUp's defaults (kDefaultSettingsText): a key the file lacks reads as they hold it.
        class DefaultedStore final : public SettingsStore
        {
        public:
            explicit DefaultedStore(SettingsStore& file)
                : m_File(file)
            {}
            std::string GetString(const char* key, const char* fallback) override
            {
                const auto d = Defaults().find(key);
                return m_File.GetString(key, d != Defaults().end() ? d->second.c_str() : fallback);
            }
            void Set(const char* key, const char* value) override { m_File.Set(key, value); }

        private:
            // kDefaultSettingsText's values by key, read once.
            static const std::unordered_map<std::string, std::string>& Defaults()
            {
                static const std::unordered_map<std::string, std::string> values = [] {
                    std::unordered_map<std::string, std::string> read;
                    std::istringstream lines(kDefaultSettingsText);
                    for (std::string line; std::getline(lines, line);)
                        if (const size_t equals = line.find('='); equals != std::string::npos)
                        {
                            const std::string key = line.substr(0, equals);
                            read.try_emplace(key, *IniValue(kDefaultSettingsText, kDefaultsSection, key));
                        }
                    return read;
                }();
                return values;
            }
            SettingsStore& m_File;
        };

        class EmptyStore final : public SettingsStore
        {
        public:
            std::string GetString(const char*, const char* fallback) override { return fallback; }
            void Set(const char*, const char*) override {}
        };
    }

    Settings DefaultSettings()
    {
        EmptyStore none;
        return LoadSettings(none);
    }

    namespace
    {
        // Every build's file holds these two, and a store with neither is a new install, which has today's defaults and
        // no look from before to keep.
        bool HoldsFile(SettingsStore& store)
        {
            return store.GetString(kVersionKey, kNoText) != kNoText || store.GetString(kEnabledKey, kNoText) != kNoText;
        }

        Settings LoadFrom(SettingsStore& store, bool file)
        {
            Settings s;
            for (const BoolKey& b : kBools)
                s.*b.field = HeldSwitch(store, b.key).value_or(s.*b.field);
            for (const IntKey& i : kInts)
                s.*i.field = LoadInt(store, i.key, s.*i.field);
            // Padding's Set by Theme, which round 20 took away: such a file gets the default.
            if (s.barWidgetPadding == kOldThemePadding) s.barWidgetPadding = kDefaultWidgetPadding;
            // The shape a file from before had, which also gave its one size a width.
            const bool wasArrow = !HeldSwitch(store, kOldCursorFeatherKey).value_or(true);
            const std::string style = store.GetString(kCursorStyleKey, kNoText);
            if (style != kNoText)
                s.cursorStyle = static_cast<CursorStyle>(NameIndex(kCursorStyleNames, kCursorStyleCount, style, static_cast<int>(s.cursorStyle)));
            else if (!HeldSwitch(store, kOldReplaceCursorKey).value_or(true))
                s.cursorStyle = CursorStyle::Vanilla;
            else if (wasArrow)
                s.cursorStyle = CursorStyle::Triangle;
            else if (file)
                s.cursorStyle = CursorStyle::Feather;
            s.cursorFile   = store.GetString(kCursorFileKey, "");
            const std::string icon = store.GetString(kPointerIconKey, kNoText);
            if (icon != kNoText)
                s.pointerIcon = static_cast<PointerIcon>(NameIndex(kPointerIconNames, kPointerIconCount, icon, static_cast<int>(s.pointerIcon)));
            else if (HeldSwitch(store, kOldChocoboPointerKey).value_or(false))
                s.pointerIcon = PointerIcon::Chocobo;
            s.pointerFile = store.GetString(kPointerFileKey, "");
            const std::string display = store.GetString(kRankDisplayKey, kNoText);
            if (display != kNoText)
                s.rankDisplay = static_cast<RankDisplay>(
                    NameIndex(kRankDisplayNames, kRankDisplayCount, display, static_cast<int>(s.rankDisplay)));
            else if (HeldSwitch(store, kOldShowRanksKey).value_or(false))
                s.rankDisplay = RankDisplay::Rank;
            s.cursorHeight = Rebased(store, kCursorHeightKey, kOldCursorSizeKey, s.cursorHeight, [](float size) { return size; });
            s.cursorWidth  = Rebased(store, kCursorWidthKey, kOldCursorSizeKey, s.cursorWidth, [&](float size) {
                return static_cast<float>(NaturalCursorWidth(wasArrow ? CursorStyle::Triangle : CursorStyle::Feather, Whole(size)));
            });
            s.cursorOutlineThickness = Rebased(store, kCursorEdgeKey, kOldCursorOutlineKey, s.cursorOutlineThickness,
                [](float before) { return before * kCursorEdgeRebase; });
            for (const FloatKey& f : kFloats)
                s.*f.field = HeldNumber(store, f.key).value_or(s.*f.field);
            for (const ColorKey& c : kColors)
                LoadColor(store, c.key, s.*c.field);
            LoadPick(store, kCursorPickKey, s.cursorColor);
            LoadPick(store, kCursorEdgePickKey, s.cursorEdgeColor);
            for (int t = 0; t < kPopupTypeCount; ++t)
                LoadPick(store, kCombatPopupColorKeys[t], s.combatPopupColors[t]);
            // A file from before badges had a font of their own to name keeps the one they were set in.
            s.badgeFontName = store.GetString(kBadgeFontKey, file ? kBadgeFont : s.badgeFontName.c_str());
            s.barTitleFont  = store.GetString(kBarTitleFontKey, "");
            s.barTextFont   = store.GetString(kBarTextFontKey, "");
            s.scaleCursor   = HeldSwitch(store, kScaleCursorKey).value_or(file ? s.scaleWithDistance : s.scaleCursor);
            {
                // An unknown or repeated key is left out.
                std::istringstream words(store.GetString(kCurrencyFavoritesKey, SpaceApart(s.currencyFavorites).c_str()));
                s.currencyFavorites.clear();
                for (std::string key; words >> key;)
                    if ((CurrencyOfKey(key) || key == kYourConquestPoints) && std::ranges::find(s.currencyFavorites, key) ==
                                                                                 s.currencyFavorites.end())
                        s.currencyFavorites.push_back(key);
            }
            {
                std::istringstream words(store.GetString(kCollapsedKey, ""));
                s.collapsedSections.clear();
                for (std::string key; words >> key;)
                    if (std::ranges::find(s.collapsedSections, key) == s.collapsedSections.end()) s.collapsedSections.push_back(key);
            }
            s.statusFavorites = StatusIds(store.GetString(kStatusFavoritesKey, SpaceApart(s.statusFavorites).c_str()));
            s.statusPins      = StatusIds(store.GetString(kStatusPinsKey, SpaceApart(s.statusPins).c_str()));
            s.respawnTracked  = MobIds(store.GetString(kRespawnTrackedKey, ""));
            std::istringstream keys(store.GetString(kKeepPointerKey, ""));
            for (std::string key; keys >> key;)
            {
                char* end        = nullptr;
                const long value = std::strtol(key.c_str(), &end, kHex);
                if (*end == '\0' && value > 0 && value <= UINT8_MAX) s.keepPointerKeys.push_back(static_cast<uint8_t>(value));
            }
            for (int i = 0; i < kStatusRankCount; ++i)
            {
                const std::string base = kStatusKeys[i];
                StatusBadgeRule& rule  = s.statusBadges[i];
                rule.show              = HeldSwitch(store, base + kStatusShowSuffix).value_or(rule.show);
                rule.weakRank          = LoadInt(store, base + kWeakRankSuffix, rule.weakRank);
                rule.resistRank        = LoadInt(store, base + kResistRankSuffix, rule.resistRank);
            }
            s.barTheme = static_cast<BarTheme>(
                NameIndex(kBarThemeNames, kBarThemeCount, store.GetString(kBarThemeKey, ""), static_cast<int>(s.barTheme)));
            const std::string custom = kCustomThemeKey;
            for (const PaletteColor& color : kPaletteColors)
                s.customPalette.*color.field = LoadHex(store, custom + color.name, s.customPalette.*color.field);
            s.customPalette.shape = static_cast<BarShape>(NameIndex(kBarShapeNames, kBarShapeCount,
                store.GetString((custom + kShapeSuffix).c_str(), ""), static_cast<int>(s.customPalette.shape)));
            s.customPalette.border = LoadInt(store, custom + kBorderSuffix, s.customPalette.border);
            s.customPalette.background = static_cast<BarBackground>(NameIndex(kBarBackgroundNames, kBarBackgroundCount,
                store.GetString((custom + kBackgroundSuffix).c_str(), ""), static_cast<int>(s.customPalette.background)));
            s.customPalette.windowType   = LoadInt(store, custom + kWindowTypeSuffix, s.customPalette.windowType);
            s.customPalette.separator    = static_cast<DashMark>(NameIndex(kDashMarkNames, kDashMarkCount,
                store.GetString((custom + kSeparatorSuffix).c_str(), ""), static_cast<int>(s.customPalette.separator)));
            s.customThemeName = store.GetString(kCustomThemeNameKey, "");
            // A custom theme held these before they were the settings' own: carried over while the new keys are missing.
            const bool carry = s.barTheme == BarTheme::Custom;
            std::string icons    = store.GetString(kStatusIconsKey, kNoText);
            const bool firstLoad = icons == kNoText;
            if (firstLoad && carry) icons = store.GetString((custom + kOldStatusIconsSuffix).c_str(), "");
            s.statusIcons = StatusIconsNamed(icons, s.statusIcons);
            s.windowRounding = carry ? Rebased(store, kWindowRoundingKey, custom + kOldWindowRoundingSuffix, s.windowRounding,
                                           [](float old) { return old < 0 ? static_cast<float>(kDefaultWindowRounding) : old; })
                                     : LoadInt(store, kWindowRoundingKey, s.windowRounding);
            s.themeSectionRounding = Rebased(store, kThemeSectionRoundingKey, kOldSectionRoundingKey, s.themeSectionRounding,
                [](float old) {
                    const int pixels = std::clamp(Whole(old), 0, kMaxRounding);
                    return static_cast<float>(pixels == kOldDefaultSectionRounding ? kUseWindowRounding : pixels);
                });
            // A Status Timers copy has no key of its own from before, so only the first load gives it the theme's.
            const bool oldStatusBackground = firstLoad && carry && HeldSwitch(store, custom + kOldStatusBackSuffix).value_or(false);
            s.menuFont         = store.GetString(kMenuFontKey, s.menuFont.c_str());
            // By the font named: one whose Windows file was missing was drawn in Barlow Condensed, which nothing here knows.
            s.menuFontSize     = Rebased(store, kMenuFontSizeKey, kOldMenuScaleKey, s.menuFontSize, [&](float percent) {
                const MenuFont* font = MenuFontNamed(s.menuFont);
                return kAshitaFontPixels * std::clamp(percent, kOldMinMenuScale, kOldMaxMenuScale) / kPercent *
                       (font != nullptr ? font->oldScale : 1.0f);
            });
            s.fishBarFont  = store.GetString(kFishBarFontKey, s.fishBarFont.c_str());
            s.fishBarLine  = store.GetString(kFishBarLineKey, s.fishBarLine.c_str());
            s.combatPopupFont = store.GetString(kCombatPopupFontKey, s.combatPopupFont.c_str());
            s.blueMagicLearned = static_cast<BlueLearned>(NameIndex(kBlueLearnedNames, kBlueLearnedCount,
                store.GetString(kBlueMagicLearnedKey, ""), static_cast<int>(s.blueMagicLearned)));
            s.dropRatesTh = static_cast<DropRatesTh>(NameIndex(kDropRatesThNames, kDropRatesThCount,
                store.GetString(kDropRatesThKey, ""), static_cast<int>(s.dropRatesTh)));
            s.thLevelsListed = static_cast<ThLevelsListed>(NameIndex(kThLevelsListedNames, kThLevelsListedCount,
                store.GetString(kThLevelsListedKey, ""), static_cast<int>(s.thLevelsListed)));
            s.helpBarAnchor = static_cast<HelpAnchor>(NameIndex(kHelpAnchorNames, kHelpAnchorCount,
                store.GetString(kHelpAnchorKey, ""), static_cast<int>(s.helpBarAnchor)));
            s.noticeAnchor = static_cast<HelpAnchor>(NameIndex(kHelpAnchorNames, kHelpAnchorCount,
                store.GetString(kNoticeAnchorKey, ""), static_cast<int>(s.noticeAnchor)));
            s.noticeAlign = static_cast<HelpAnchor>(NameIndex(kHelpAnchorNames, kHelpAnchorCount,
                store.GetString(kNoticeAlignKey, ""), static_cast<int>(s.noticeAlign)));
            s.noticeEdge = static_cast<NoticeEdge>(NameIndex(kNoticeEdgeNames, kNoticeEdgeCount,
                store.GetString(kNoticeEdgeKey, ""), static_cast<int>(s.noticeEdge)));
            s.barPosition = static_cast<BarPosition>(NameIndex(kBarPositionNames, kBarPositionCount,
                store.GetString(kBarPositionKey, ""), static_cast<int>(s.barPosition)));
            s.partyNoticePlace = static_cast<InvitePlace>(NameIndex(kInvitePlaceNames, kInvitePlaceCount,
                store.GetString(kInvitePlaceKey, ""), static_cast<int>(s.partyNoticePlace)));
            s.noticeFit = static_cast<NoticeFit>(NameIndex(kNoticeFitNames, kNoticeFitCount,
                store.GetString(kNoticeFitKey, ""), static_cast<int>(s.noticeFit)));
            s.noticeStyle = static_cast<NoticeStyle>(NameIndex(kNoticeStyleNames, kNoticeStyleCount,
                store.GetString(kNoticeStyleKey, ""), static_cast<int>(s.noticeStyle)));
            for (size_t i = 0; i < std::size(kNoticeSoundFields); ++i)
            {
                const std::string key = store.GetString(kNoticeSoundKeys[i], "");
                if (const int choice = NoticeSoundChoice(key); NoticeSoundKey(choice) == key) s.*kNoticeSoundFields[i] = choice;
            }
            s.fishStamina = static_cast<FishBarShown>(NameIndex(kFishStaminaNames, kFishStaminaCount,
                store.GetString(kFishStaminaKey, ""), static_cast<int>(s.fishStamina)));
            PopupPlacement& placement = s.combatPopupPlacement;
            placement.sides = PopupColumnsFrom(store.GetString(kCombatPopupColumnsKey, ""), placement.sides);
            placement.shown = static_cast<uint16_t>(LoadHex(store, kCombatPopupShownKey, placement.shown));
            for (const auto& [key, field] : kCombatPopupVisibilityKeys)
                s.combatPopupFilter.*field = HeldSwitch(store, key).value_or(s.combatPopupFilter.*field);
            for (int row = 0; row < kPopupRowCount; ++row)
            {
                uint8_t& shown = s.combatPopupFilter.shown[static_cast<size_t>(row)];
                shown          = static_cast<uint8_t>(LoadHex(store, kCombatPopupShowKeys[row], shown));
            }
            s.combatPopupFilter.onEnemies = static_cast<PopupActors>(NameIndex(kPopupActorsNames, kPopupActorsCount,
                store.GetString(kCombatPopupOnEnemiesKey, ""), static_cast<int>(s.combatPopupFilter.onEnemies)));
            s.combatPopupMode = static_cast<PopupMode>(NameIndex(kPopupModeNames, kPopupModeCount,
                store.GetString(kCombatPopupModeKey, ""), static_cast<int>(s.combatPopupMode)));
            std::array<std::string, kBarSectionCount> sections;
            for (int i = 0; i < kBarSectionCount; ++i)
                sections[i] = store.GetString(kBarSectionKeys[i], "");
            s.barSections = PlacementFrom(sections);
            for (int slot = 0; slot < kPanelSlots; ++slot)
                if (const PanelWidget w = WidgetInSlot(slot); Placed(s.barSections, w) || w.kind == BarWidget::GameHelp)
                {
                    if (w.kind == BarWidget::StatusTimers) s.widgets[slot].statusBackground = oldStatusBackground;
                    LoadWidget(store, w, s.widgets[slot]);
                }
            s.pinnedWindows = WindowPlacesFrom(store.GetString(kPinnedWindowsKey, ""));
            s.hiddenWindows = HiddenWindowsFrom(store.GetString(kHiddenWindowsKey, ""));
            s.menuPlaces    = MenuPlacesFrom(store.GetString(kMenuPlacesKey, ""));
            s.guildTab      = store.GetString(kGuildTabKey, s.guildTab.c_str());
            s.shiftVanillaUi = HeldSwitch(store, kShiftVanillaUiKey).value_or(s.shiftVanillaUi);
            for (size_t m = 0; m < kHelpModes; ++m)
            {
                s.placedUnder[m] = LoadInt(store, kPlacedUnderKeys[m], s.placedUnder[m]);
                s.viewShifts[m]  = ViewShiftsFrom(store.GetString(kViewShiftsKeys[m], ""), WindowViews());
            }
            const float saved = HeldNumber(store, kVersionKey).value_or(0.0f);
            if (saved >= kDesignerVersion || HeldSwitch(store, kDesignsSavedKey).value_or(false)) LoadDesigner(store, s);
            else if (file) MigrateDesigner(LoadOld(store, saved), s);
            for (int k = 0; k < kPlateKindCount; ++k)
            {
                const auto kind = static_cast<PlateKind>(k);
                LoadGlowOff(store, kind, s.kinds[k]);
                if (HasStatusIcons(kind))
                    s.kinds[k].maxIcons = LoadInt(store, std::string(KindKey(kind)) + kMaxIconsSuffix, s.kinds[k].maxIcons);
                if (HasPlateStatuses(kind)) LoadPlateStatuses(store, kind, s.kinds[k]);
                if (HasPlateBars(kind))
                    s.kinds[k].grayByHp = HeldSwitch(store, std::string(KindKey(kind)) + kGrayNameByHpSuffix).value_or(s.kinds[k].grayByHp);
            }
            LoadOpacity(store, s.opacity);
            return Clamp(s);
        }
    }

    Settings LoadSettings(SettingsStore& fileStore)
    {
        if (HoldsFile(fileStore)) return LoadFrom(fileStore, true);
        DefaultedStore store(fileStore);
        return LoadFrom(store, false);
    }

    void SaveSettings(const Settings& s, SettingsStore& store)
    {
        for (const BoolKey& b : kBools)
            StoreBool(store, b.key, s.*b.field);
        for (const IntKey& i : kInts)
            StoreFloat(store, i.key, static_cast<float>(s.*i.field));
        for (const IntKey& i : kRebasedInts)
            StoreFloat(store, i.key, static_cast<float>(s.*i.field));
        for (const FloatKey& f : kFloats)
            StoreFloat(store, f.key, s.*f.field);
        for (const ColorKey& c : kColors)
            StoreColor(store, c.key, s.*c.field);
        store.Set(kCursorStyleKey, CursorStyleName(s.cursorStyle));
        store.Set(kCursorFileKey, s.cursorFile.c_str());
        store.Set(kPointerIconKey, kPointerIconNames[static_cast<int>(s.pointerIcon)]);
        store.Set(kPointerFileKey, s.pointerFile.c_str());
        store.Set(kRankDisplayKey, kRankDisplayNames[static_cast<int>(s.rankDisplay)]);
        SavePick(store, kCursorPickKey, s.cursorColor);
        SavePick(store, kCursorEdgePickKey, s.cursorEdgeColor);
        for (int t = 0; t < kPopupTypeCount; ++t)
            SavePick(store, kCombatPopupColorKeys[t], s.combatPopupColors[t]);
        store.Set(kBadgeFontKey, s.badgeFontName.c_str());
        store.Set(kBarTitleFontKey, s.barTitleFont.c_str());
        store.Set(kBarTextFontKey, s.barTextFont.c_str());
        StoreBool(store, kScaleCursorKey, s.scaleCursor);
        std::string keys;
        for (const uint8_t vk : s.keepPointerKeys)
        {
            char hex[4];
            std::snprintf(hex, sizeof(hex), "%02X", vk);
            keys += (keys.empty() ? "" : " ") + std::string(hex);
        }
        store.Set(kKeepPointerKey, keys.c_str());
        store.Set(kCurrencyFavoritesKey, s.currencyFavorites.empty() ? kNoCurrencies : SpaceApart(s.currencyFavorites).c_str());
        store.Set(kCollapsedKey, SpaceApart(s.collapsedSections).c_str());
        store.Set(kStatusFavoritesKey, s.statusFavorites.empty() ? kNoStatuses : SpaceApart(s.statusFavorites).c_str());
        store.Set(kStatusPinsKey, s.statusPins.empty() ? kNoStatuses : SpaceApart(s.statusPins).c_str());
        store.Set(kRespawnTrackedKey, SpaceApart(s.respawnTracked).c_str());
        for (int i = 0; i < kStatusRankCount; ++i)
        {
            const std::string base = kStatusKeys[i];
            StoreBool(store, base + kStatusShowSuffix, s.statusBadges[i].show);
            StoreFloat(store, base + kWeakRankSuffix, static_cast<float>(s.statusBadges[i].weakRank));
            StoreFloat(store, base + kResistRankSuffix, static_cast<float>(s.statusBadges[i].resistRank));
        }
        store.Set(kBarThemeKey, kBarThemeNames[static_cast<int>(s.barTheme)]);
        for (const PaletteColor& color : kPaletteColors)
            StoreHex(store, kCustomThemeKey + std::string(color.name), s.customPalette.*color.field);
        store.Set((kCustomThemeKey + std::string(kShapeSuffix)).c_str(), kBarShapeNames[static_cast<int>(s.customPalette.shape)]);
        StoreFloat(store, kCustomThemeKey + std::string(kBorderSuffix), static_cast<float>(s.customPalette.border));
        store.Set((kCustomThemeKey + std::string(kBackgroundSuffix)).c_str(),
            kBarBackgroundNames[static_cast<int>(s.customPalette.background)]);
        StoreFloat(store, kCustomThemeKey + std::string(kWindowTypeSuffix), static_cast<float>(s.customPalette.windowType));
        store.Set((kCustomThemeKey + std::string(kSeparatorSuffix)).c_str(), kDashMarkNames[static_cast<int>(s.customPalette.separator)]);
        store.Set(kCustomThemeNameKey, s.customThemeName.c_str());
        store.Set(kStatusIconsKey, StatusIconsName(s.statusIcons).c_str());
        store.Set(kHelpAnchorKey, kHelpAnchorNames[static_cast<int>(s.helpBarAnchor)]);
        store.Set(kNoticeAnchorKey, kHelpAnchorNames[static_cast<int>(s.noticeAnchor)]);
        store.Set(kNoticeAlignKey, kHelpAnchorNames[static_cast<int>(s.noticeAlign)]);
        store.Set(kNoticeEdgeKey, kNoticeEdgeNames[static_cast<int>(s.noticeEdge)]);
        store.Set(kBarPositionKey, kBarPositionNames[static_cast<int>(s.barPosition)]);
        store.Set(kInvitePlaceKey, kInvitePlaceNames[static_cast<int>(s.partyNoticePlace)]);
        store.Set(kNoticeFitKey, kNoticeFitNames[static_cast<int>(s.noticeFit)]);
        store.Set(kNoticeStyleKey, kNoticeStyleNames[static_cast<int>(s.noticeStyle)]);
        for (size_t i = 0; i < std::size(kNoticeSoundFields); ++i)
            store.Set(kNoticeSoundKeys[i], NoticeSoundKey(s.*kNoticeSoundFields[i]).c_str());
        store.Set(kFishStaminaKey, kFishStaminaNames[static_cast<int>(s.fishStamina)]);
        store.Set(kCombatPopupColumnsKey, PopupColumnsText(s.combatPopupPlacement.sides).c_str());
        StoreHex(store, kCombatPopupShownKey, s.combatPopupPlacement.shown);
        for (const auto& [key, field] : kCombatPopupVisibilityKeys)
            StoreBool(store, key, s.combatPopupFilter.*field);
        for (int row = 0; row < kPopupRowCount; ++row)
            StoreHex(store, kCombatPopupShowKeys[row], s.combatPopupFilter.shown[static_cast<size_t>(row)]);
        store.Set(kCombatPopupOnEnemiesKey, kPopupActorsNames[static_cast<int>(s.combatPopupFilter.onEnemies)]);
        store.Set(kCombatPopupModeKey, kPopupModeNames[static_cast<int>(s.combatPopupMode)]);
        store.Set(kMenuFontKey, s.menuFont.c_str());
        store.Set(kFishBarFontKey, s.fishBarFont.c_str());
        store.Set(kFishBarLineKey, s.fishBarLine.c_str());
        store.Set(kCombatPopupFontKey, s.combatPopupFont.c_str());
        store.Set(kBlueMagicLearnedKey, kBlueLearnedNames[static_cast<int>(s.blueMagicLearned)]);
        store.Set(kDropRatesThKey, kDropRatesThNames[static_cast<int>(s.dropRatesTh)]);
        store.Set(kThLevelsListedKey, kThLevelsListedNames[static_cast<int>(s.thLevelsListed)]);
        // A copy's keys are written while it is on the panel; the first copy's always.
        for (int slot = 0; slot < kPanelSlots; ++slot)
            if (const PanelWidget w = WidgetInSlot(slot); IsFirstCopy(w) || Placed(s.barSections, w))
                SaveWidget(store, w, s.widgets[slot]);
        for (int i = 0; i < kBarSectionCount; ++i)
            store.Set(kBarSectionKeys[i], PlacementNames(s.barSections[i]).c_str());
        store.Set(kPinnedWindowsKey, WindowPlaceText(s.pinnedWindows).c_str());
        store.Set(kHiddenWindowsKey, HiddenWindowsText(s.hiddenWindows).c_str());
        store.Set(kMenuPlacesKey, WindowPlaceText(s.menuPlaces).c_str());
        store.Set(kGuildTabKey, s.guildTab.c_str());
        StoreBool(store, kShiftVanillaUiKey, s.shiftVanillaUi);
        for (size_t m = 0; m < kHelpModes; ++m)
        {
            StoreFloat(store, kPlacedUnderKeys[m], static_cast<float>(s.placedUnder[m]));
            store.Set(kViewShiftsKeys[m], ViewShiftsText(s.viewShifts[m]).c_str());
        }
        SaveDesigner(store, s);
        StoreFloat(store, kVersionKey, static_cast<float>(kSettingsVersion));
    }

    void ChangedKeys::Set(const char* key, const char* value)
    {
        const auto [held, added] = m_Held.try_emplace(key, value);
        if (!added)
        {
            if (held->second == value) return;
            held->second = value;
        }
        if (!m_Passing) return;
        m_Store.Set(key, value);
        if (const auto waiting = std::ranges::find(m_Unwritten, key, &KeyText::key); waiting != m_Unwritten.end())
            waiting->text = value;
        else
            m_Unwritten.push_back(KeyText{key, value});
    }

    Settings ChangedKeys::Load()
    {
        m_Held.clear();
        m_Unwritten.clear();
        m_Passing = false;
        SaveSettings(Settings{}, *this);
        m_Passing = true;
        const std::string marker = m_Held.at(kDesignsSavedKey);
        bool any = false;
        for (auto& [key, text] : m_Held)
        {
            text = m_Store.GetString(key.c_str(), kNoText);
            any  = any || text != kNoText;
        }
        m_Outdated = any && (m_Held.at(kDesignsSavedKey) != marker ||
                                NumberIn(m_Held.at(kVersionKey)).value_or(0.0f) < kSettingsVersion);
        return LoadSettings(m_Store);
    }

    const std::vector<KeyText>& ChangedKeys::Save(const Settings& s)
    {
        SaveSettings(s, *this);
        return m_Unwritten;
    }

    SaveNotice ChangedKeys::ReadBack(bool fileHoldsThem)
    {
        if (fileHoldsThem) m_Unwritten.clear();
        const bool wasFailing = std::exchange(m_Failing, !fileHoldsThem);
        if (wasFailing == m_Failing) return SaveNotice::None;
        return m_Failing ? SaveNotice::Failed : SaveNotice::Saved;
    }

    uint32_t ToArgb(const Color& c)
    {
        auto byte = [](float f) { return static_cast<uint8_t>(std::lround(f * 255.0f)); };
        return Opaque(byte(c.v[0]), byte(c.v[1]), byte(c.v[2]));
    }

    bool PointerSwapped(const Settings& s)
    {
        return s.enabled && (s.pointerIcon != PointerIcon::Vanilla || s.pointerSize != kMinPointerSize);
    }
}
