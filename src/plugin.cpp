#include "Ashita.h"

#include "auto_check.h"
#include "profiles.h"
#include "bar_connection.h"
#include "bar_document.h"
#include "c_numbers.h"
#include "case_click.h"
#include "case_render.h"
#include "combat_popup_render.h"
#include "bar_fps.h"
#include "bar_job.h"
#include "bar_memory.h"
#include "bar_update.h"
#include "check.h"
#include "commands.h"
#include "copy_state.h"
#include "cursor_picture.h"
#include "d3d_util.h"
#include "debug_report.h"
#include "exp_bonuses.h"
#include "fish_case.h"
#include "fonts.h"
#include "game_font.h"
#include "game_cursor.h"
#include "game_names.h"
#include "game_state.h"
#include "import_slot.h"
#include "installed_fonts.h"
#include "menu_nav.h"
#include "menu_state.h"
#include "menu_window.h"
#include "mobdata.h"
#include "nameplate_render.h"
#include "native_hook.h"
#include "notice_box.h"
#include "notice_sound.h"
#include "note_log.h"
#include "outline.h"
#include "ph_timers.h"
#include "player_status.h"
#include "pointer_keys.h"
#include "pointer_swap.h"
#include "player_lookup.h"
#include "rml_bar.h"
#include "rml_host.h"
#include "rml_menu.h"
#include "search_client.h"
#include "guild_points.h"
#include "item_picture.h"
#include "web_get.h"
#include "wave_out.h"
#include "xiris_outline.h"
#include "settings.h"
#include "shot_watch.h"
#include "status_track.h"
#include "tracker.h"
#include "treasure_hunter.h"
#include "window_skin.h"
#include "world_info.h"
#include "linuxxi_report.h"
#include "memory_query.h"
#include "model_file.h"
#include "setup_preview.h"
#include "setup.h"
#ifdef HEADSUP_DEV
#include "codedump.h"
#include "dev_extras.h"
#include "drawdump.h"
#include "mousewatch.h"
#include "namedump.h"
#include "pointerwatch.h"
#include "popuplog.h"
#include "testpopup.h"
#include "stackdump.h"
#include "stripdump.h"
#include "testmenu.h"
#include "window_file.h"
#endif

#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <chrono>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <cstdio>
#include <ctime>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
    bool KeyDown(uint8_t vk) { return (GetAsyncKeyState(vk) & headsup::kKeyDownBit) != 0; }

    constexpr const char* kName              = "HeadsUp"; // as Ashita lists it and the chat names it
    constexpr const char* kCaseRefused = "The case opening can't be drawn: Direct3D refused one of its pictures. Reload HeadsUp to try again.";
    constexpr double kSeedsPerSecond   = 1000.0; // a Case's seed is the time in milliseconds
    constexpr const char* kJoinCommand = "/join", *kDeclineCommand = "/decline"; // the game's answers to an invite
    constexpr uint32_t kPartyLeaderFlag = 0x0004; // in a member's flag mask, as the server sends it (PARTY_LEADER)
#ifdef HEADSUP_DEV
    constexpr int32_t kChatLineBytes = 4096; // Ashita's own buffer for one chat line
#endif
    // The release tag's version, which the release workflow checks. Ashita takes one number: the major.minor at its front.
    constexpr const char* kVersion           = "0.6.6";
    // Before the addon host (LinuxXI's -1000 is seen to be), so an addon that skips blocked packets misses Auto-Check's.
    constexpr int32_t kPriority              = -1000;
    constexpr const char* kConfigAlias       = "headsup";
    constexpr const char* kConfigFolder      = "config";
    constexpr const char* kWindowFile        = "settings_window.json"; // a developer's build reads one in its config folder
    constexpr const char* kLogsFolder        = "logs";
    constexpr const char* kFolder            = "headsup"; // inside Ashita's config and logs folders
    constexpr int kQueriesPerFrame           = 128;      // VirtualQuery calls a frame while the Memory widget shows
    constexpr double kLinuxXIStaleSeconds    = 3 * headsup::kLinuxXIReportSeconds; // three reports missed and it is gone
    constexpr const char* kCursorsFolder     = "cursors"; // inside HeadsUp's config folder: the player's cursor files
    constexpr const char* kNoteLog           = "headsup";  // the log's name in HeadsUp's logs folder, before its time
    constexpr const char* kThemesFolder      = "themes";  // and their saved widget panel themes
    constexpr const char* kOutpostsFile      = "outposts.txt"; // every character's supply runs, as overseers told them
    constexpr const char* kDedicationFile    = "dedication.txt"; // every character's Dedication cap left (exp_bonuses.h)
    constexpr const char* kCraftSkillsFile   = "craft_skills.txt"; // every character's skills' tenths (skill_tenths.h)
    constexpr uint8_t kCorsairJob            = 17;               // Phoenix's JOB_COR
    constexpr const char* kIncludedFile      = "friends_excluded.txt"; // Friends Included, for every character alike
    constexpr const char* kTurnInsFile       = "guild_turnins.txt"; // today's guild point turn-ins, as Phoenix's site gave them
    constexpr const char* kTopPanelPage      = "toppanel"; // the settings window's page and card the Settings widget opens
    constexpr const char* kWidgetLayoutCard  = "layout";
    constexpr double kTurnInsRetry           = 600.0; // seconds after a fetch that got no answer
    constexpr double kTurnInsSameRetry       = 60.0;  // seconds after one just past midnight that still gave yesterday's
    constexpr const char* kSettingsFile      = "settings.ini";
    constexpr const char* kNewFileSuffix     = ".new";          // after the process id: the file while it is written
    constexpr long kMaxSettingsBytes         = 4 * 1024 * 1024; // past this the file is not HeadsUp's to rewrite
    constexpr double kFriendReadSeconds      = 1.0;             // between two reads of the game's friend list
    constexpr double kNearestShipSeconds     = 1.0;             // between two looks for the nearest ship
    constexpr const char* kSection           = "settings";
    constexpr uint32_t kLockedOn             = 0x01; // ITarget::GetLockedOnFlags
    constexpr int kCaptureFrames             = 120;
    constexpr double kFrameTimeWeight        = 0.05;
    constexpr double kGainFollowsDefeat      = 2.0;  // seconds from a mob's defeat message to the EXP it gives
    constexpr double kDeadLevelKept          = 10.0; // seconds a dead mob's checked level waits for its EXP
    constexpr int32_t kChatMode              = 1; // the chat mode Ashita's own plugins print in
    constexpr float kWindowClearance         = 4.0f; // back buffer pixels between the help bar and a window it moved
    // The game's menu resolution, which its target window's arrow anchors are in, from its registry settings.
    constexpr const char* kBootConfig        = "boot";
    constexpr const char* kRegistry          = "ffxi.registry";
    constexpr const char* kMenuWidth         = "0037";
    constexpr const char* kMenuHeight        = "0038";
    constexpr const char* kPadButtons        = "padsin000"; // the pad button the player set for each of the game's actions
    // XIPivot, which puts its overlays' DAT files in place of the game's, and where it keeps its config and overlays.
    constexpr const char* kPivotModule       = "pivot.dll";
    constexpr const char* kPivotConfig       = "config\\pivot\\pivot.ini";
    constexpr const char* kPivotDats         = "\\DATs";
    constexpr uint64_t kMaxDatBytes          = 64u << 20; // 51.DAT is 4 MB, the largest of the game files read
    constexpr uint32_t kPartyIconMembers     = 5;  // the other members of your party, whose buffs the game keeps
    constexpr uint32_t kEngagedStatus        = 1;  // an entity's status while it fights
    // Every container the client keeps items of, the Recycle Bin after Wardrobe 8 included.
    constexpr auto kContainers               = static_cast<uint32_t>(Ashita::FFXI::Enums::Container::Max);
    static_assert(headsup::kContainerSlots == sizeof(Ashita::FFXI::items_t::Items) / sizeof(Ashita::FFXI::item_t));

    class AshitaStore final : public headsup::SettingsStore
    {
    public:
        IConfigurationManager* config = nullptr; // from Initialize on

        std::string GetString(const char* key, const char* fallback) override
        {
            const char* value = config->GetString(kConfigAlias, kSection, key);
            return value != nullptr ? value : fallback;
        }
        void Set(const char* key, const char* value) override { config->SetValue(kConfigAlias, kSection, key, value); }
    };

    // Set at Initialize and Present, and read by OnMouse, which Ashita calls on the game's thread before the game sees
    // each message.
    bool g_SyncClicks               = false;
    HWND g_GameWindow               = nullptr;
    IGuiManager* g_Gui              = nullptr;
    headsup::BarClicks* g_BarClicks = nullptr;
    bool g_BarOn                    = false;
    bool g_BarHidden                = false;
    float g_BarScaleX               = 1.0f; // back-buffer pixels per client pixel
    float g_BarScaleY               = 1.0f;
    float g_MenuScaleX              = 1.0f; // the game's menu pixels per client pixel
    float g_MenuScaleY              = 1.0f;
    IResourceManager* g_Resources   = nullptr; // for the target popup's drops, from Initialize to Release
    headsup::RmlHost* g_Rml         = nullptr; // for OnMouse and OnKeyboard, from Initialize to Release
#ifdef HEADSUP_DEV
    headsup::MouseWatch* g_MouseWatch = nullptr; // and the panel's input, for its log
    const headsup::BarInput* g_BarSeen = nullptr;
#endif

    // The device Ashita gives plugins is Direct3D's own, under Ashita's wrapper: its Present runs after Ashita has
    // drawn ImGui, every addon's windows included, so what HeadsUp draws there is over all of them.
    using PresentFn = HRESULT(__attribute__((stdcall))*)(IDirect3DDevice8*, const RECT*, const RECT*, HWND,
        const RGNDATA*);
    constexpr size_t kPresentSlot = 15; // IDirect3DDevice8's vtable: Present follows Reset
    void** g_PresentSlot          = nullptr;
    void* g_RealPresent           = nullptr;
    void (*g_AfterGui)()          = nullptr; // the plugin's draw over ImGui, while it is loaded

    HRESULT __attribute__((stdcall)) HookedPresent(IDirect3DDevice8* device, const RECT* source, const RECT* dest,
        HWND window, const RGNDATA* dirty)
    {
        if (g_AfterGui != nullptr)
        {
            const headsup::CNumbers numbers;
            g_AfterGui();
        }
        return reinterpret_cast<PresentFn>(g_RealPresent)(device, source, dest, window, dirty);
    }

    // The game's Reset fails while anything holds a default-pool resource, as the settings window's layer is.
    using ResetFn               = HRESULT(__attribute__((stdcall))*)(IDirect3DDevice8*, D3DPRESENT_PARAMETERS*);
    constexpr size_t kResetSlot = 14;
    void** g_ResetSlot          = nullptr;
    void* g_RealReset           = nullptr;
    void (*g_BeforeReset)()     = nullptr; // lets go of the plugin's default-pool resources, while it is loaded

    HRESULT __attribute__((stdcall)) HookedReset(IDirect3DDevice8* device, D3DPRESENT_PARAMETERS* parameters)
    {
        if (g_BeforeReset != nullptr) g_BeforeReset();
        return reinterpret_cast<ResetFn>(g_RealReset)(device, parameters);
    }

    // Points the device's vtable slot at hook, keeping what it held in real. False when the slot could not be written.
    bool PatchSlot(void**& patched, IDirect3DDevice8* device, size_t index, void* hook, void*& real)
    {
        if (patched != nullptr || device == nullptr) return true;
        void** slot = *reinterpret_cast<void***>(device) + index;
        if (*slot == hook) return true;
        real = *slot;
        if (!headsup::WriteSlot(slot, hook)) return false;
        patched = slot;
        return true;
    }

    // Puts the slot back, unless something hooked it over HeadsUp, whose calls would then still come through here.
    void UnpatchSlot(void**& patched, void* hook, void* real)
    {
        if (patched == nullptr) return;
        if (*patched == hook) headsup::WriteSlot(patched, real);
        patched = nullptr;
    }

    const char* ItemName(uint16_t item)
    {
        const IItem* found = g_Resources != nullptr ? g_Resources->GetItemById(item) : nullptr;
        return found != nullptr ? found->Name[0] : nullptr;
    }

    // An item's picture, from the game's own resources.
    std::optional<headsup::Image> ItemPicture(uint16_t item)
    {
        const IItem* found = g_Resources != nullptr ? g_Resources->GetItemById(item) : nullptr;
        if (found == nullptr) return std::nullopt;
        return headsup::ResourcePicture(found->Bitmap, std::min<size_t>(found->ImageSize, sizeof(found->Bitmap)));
    }

    // A status's icon, from the game's own resources.
    std::optional<headsup::Image> GameStatusIcon(uint16_t id)
    {
        const IStatusIcon* icon = g_Resources != nullptr ? g_Resources->GetStatusIconById(id) : nullptr;
        if (icon == nullptr) return std::nullopt;
        return headsup::ResourcePicture(icon->Bitmap, std::min<size_t>(icon->ImageSize, sizeof(icon->Bitmap)));
    }

    const char* SpellName(uint16_t spell)
    {
        const ISpell* found = g_Resources != nullptr ? g_Resources->GetSpellById(spell) : nullptr;
        return found != nullptr ? found->Name[0] : nullptr;
    }

    IPlayer* g_Player = nullptr; // for the blue magic you have learned, from Initialize to Release

    bool KnowsSpell(uint16_t spell) { return g_Player != nullptr && g_Player->HasSpell(spell); }
    bool HasKeyItem(uint16_t key) { return g_Player != nullptr && g_Player->HasKeyItem(key); }

    std::atomic<bool> g_PointerChose = false; // the mouse moved since the last press of a key or the pad (MenuPress)

    // The game windows' input as Ashita's callbacks hand it over, kept until Present acts on it.
    struct MenuInbox
    {
        std::mutex lock;
        std::vector<headsup::MenuEvent> events; // what came while a window was open
        headsup::InputTaken taken;
        bool open = false; // a game window is open, as the last Present left them
        std::atomic<bool> typing = false; // and one of their text boxes has the keyboard
        std::atomic<bool> chatOpen = false; // the game's chat line is open

        // True when the game must not get it; a pad's change kept is then a release for whatever reads it after.
        bool Take(headsup::MenuEvent& event)
        {
            if (headsup::MenuPress(event)) g_PointerChose = false;
            const std::lock_guard hold(lock);
            if (open) events.push_back(event);
            return taken.Take(event, open);
        }

        bool HoldsKeys()
        {
            const std::lock_guard hold(lock);
            return taken.HoldsKeys([](uint32_t key) { return KeyDown(static_cast<uint8_t>(key)); });
        }
    };
    MenuInbox g_MenuInbox;

    headsup::GamePresses g_GamePresses; // what the game got of each button, for OnMouse
    POINT g_LastMove{-1, -1};           // the client position of the last mouse move a message gave

    // HeadsUp's own answer for a mouse message: true when the game must not get it.
    bool KeepMouse(uint32_t message, WPARAM wParam, LPARAM lParam, bool blocked)
    {
        const auto clientX = static_cast<int16_t>(LOWORD(lParam));
        const auto clientY = static_cast<int16_t>(HIWORD(lParam));
        if (message == WM_MOUSEMOVE && (clientX != g_LastMove.x || clientY != g_LastMove.y)) g_PointerChose = true;
        if (message == WM_MOUSEMOVE) g_LastMove = {clientX, clientY};
        const float x      = static_cast<float>(clientX) * g_BarScaleX;
        const float y      = static_cast<float>(clientY) * g_BarScaleY;
        // RmlUi's overlay lies over every window: what it takes, nothing under it sees. Its popups are the bar's.
        const bool overRml = !blocked && g_Rml != nullptr && g_Rml->Running() &&
                             g_Rml->Mouse(message, x, y, static_cast<int16_t>(HIWORD(wParam))) &&
                             !g_Rml->HoverIn(headsup::kPopupDocumentName);
        // An Ashita window takes the mouse. Asked only when read: the bar ignores it while off or for blocked messages.
        const bool overGui = overRml || (((g_BarOn && !g_BarHidden && !blocked) || g_SyncClicks) && g_Gui != nullptr &&
                                            g_Gui->GetIO().WantCaptureMouse);
        // What RmlUi's windows take, over the popups too, is not the bar's.
        const bool barTook = g_BarClicks != nullptr &&
            g_BarClicks->Take(message, static_cast<uint32_t>(wParam), x, y, g_BarOn && !g_BarHidden, overGui, blocked || overRml);
        // A window the player hides takes no click, which the game would act on unseen; an Ashita window over it does.
        const bool hiddenWindow = !barTook && !overRml && !blocked &&
            headsup::SwallowsClick(message, static_cast<int>(static_cast<float>(clientX) * g_MenuScaleX),
                static_cast<int>(static_cast<float>(clientY) * g_MenuScaleY), headsup::WindowHook::HiddenRects()) &&
            !(g_Gui != nullptr && g_Gui->GetIO().WantCaptureMouse);
        const bool kept = barTook || overRml || hiddenWindow;
#ifdef HEADSUP_DEV
        if (g_MouseWatch != nullptr && g_MouseWatch->Running() && g_BarSeen != nullptr)
        {
            const auto name = [](const std::optional<headsup::PanelWidget>& w) { return w ? headsup::BarWidgetName(w->kind) : "-"; };
            g_MouseWatch->Record({message, static_cast<uint32_t>(wParam), clientX, clientY, x, y, blocked, overRml, g_Gui != nullptr && g_Gui->GetIO().WantCaptureMouse,
                g_BarOn && !g_BarHidden, g_BarSeen->Over(x, y), name(g_BarSeen->Hovered()), name(g_BarSeen->Open()), barTook,
                hiddenWindow, kept});
        }
#endif
        if (headsup::HidesMoveFromGame(message, kept, overGui)) headsup::PointerFix::RevealUnderWindow();
        if (kept) return true;
        if (!g_SyncClicks) return false;
        // The game takes a click where its pointer last was, which is somewhere else after the mouse moved over another
        // window: a mouse move to the click's place goes first.
        if (!blocked && !overGui && g_GameWindow != nullptr && headsup::ClickMessage(message))
            SendMessageA(g_GameWindow, WM_MOUSEMOVE, LOWORD(wParam), lParam);
        return false;
    }

    BOOL __stdcall OnMouse(uint32_t message, WPARAM wParam, LPARAM lParam, bool blocked)
    {
        const headsup::CNumbers numbers;
        const POINT at{static_cast<int16_t>(LOWORD(lParam)), static_cast<int16_t>(HIWORD(lParam))};
        RECT client{};
        const bool inClient = g_GameWindow != nullptr && GetClientRect(g_GameWindow, &client) && PtInRect(&client, at);
        // The game's own menus take no click or turn of the wheel on the world or its windows: neither do HeadsUp's.
        const bool kept = blocked || KeepMouse(message, wParam, lParam, blocked) ||
                          (g_MenuInbox.open && message != WM_MOUSEMOVE && !(g_Gui != nullptr && g_Gui->GetIO().WantCaptureMouse));
        return g_GamePresses.Keep(message, kept, inClient) ? TRUE : FALSE;
    }


    // Ashita's keyboard hook: wParam the virtual key, lParam the message's flags, whose top bit says the key went up.
    constexpr uint32_t kKeyUpFlag = 0x80000000;
    BOOL __stdcall OnKeyboard(WPARAM wParam, LPARAM lParam, bool blocked)
    {
        if (blocked || g_Rml == nullptr || !g_Rml->Running()) return FALSE;
        const headsup::CNumbers numbers;
        const auto key  = static_cast<uint32_t>(wParam);
        const bool down = (static_cast<uint32_t>(lParam) & kKeyUpFlag) == 0;
        // The game windows' keys, but for one typed into a text box.
        if (headsup::MenuEvent event{headsup::InputSource::Keyboard, key, down ? 1 : 0};
            headsup::WindowsHearKey(key, g_Rml->WantsText(), g_MenuInbox.typing, g_MenuInbox.chatOpen) && g_MenuInbox.Take(event))
            return TRUE;
        return g_Rml->Key(key, down) ? TRUE : FALSE;
    }

    // A DirectInput pad's change, one DIDEVICEOBJECTDATA at a time, and XInput's, one button or axis at a time.
    BOOL __stdcall OnDirectInput(uint32_t* offset, int32_t* data, bool blocked, bool injected)
    {
        UNREFERENCED_PARAMETER(injected);
        if (blocked || offset == nullptr || data == nullptr) return FALSE;
        headsup::MenuEvent event{headsup::InputSource::DirectInput, *offset, *data};
        const bool kept = g_MenuInbox.Take(event);
        *data = event.value;
        return kept ? TRUE : FALSE;
    }

    BOOL __stdcall OnXInput(uint8_t* button, int16_t* state, bool blocked, bool injected)
    {
        UNREFERENCED_PARAMETER(injected);
        if (blocked || button == nullptr || state == nullptr) return FALSE;
        headsup::MenuEvent event{headsup::InputSource::XInput, *button, *state};
        const bool kept = g_MenuInbox.Take(event);
        *state = static_cast<int16_t>(event.value);
        return kept ? TRUE : FALSE;
    }

    // Ashita's XInput object keeps its callbacks in a std::vector of these, in the order they were added, at
    // kXInputCallbacks into it (Ashita 4.3's XInput::AddCallback), and calls them in that order.
    struct MsvcString
    {
        union
        {
            char inside[16];
            const char* outside;
        };
        uint32_t size, capacity;
    };
    struct XInputCallback
    {
        MsvcString alias;
        xinputgetstatecallback_f state;
        xinputcallback_f button;
    };
    static_assert(sizeof(XInputCallback) == 0x20);
    constexpr size_t kXInputCallbacks = 0x64;
    constexpr uint32_t kMostInside   = 15; // characters MSVC's std::string keeps inside itself
    constexpr size_t kMostCallbacks  = 256;

    std::optional<std::string> AliasOf(const MsvcString& alias)
    {
        const char* text = alias.capacity > kMostInside ? alias.outside : alias.inside;
        if (alias.size > alias.capacity || !headsup::Readable(reinterpret_cast<const uint8_t*>(text), alias.size)) return std::nullopt;
        return std::string(text, alias.size);
    }

    // The addon host is loaded before HeadsUp, so its xinput_button (bettertarget's bumpers among them) hears every
    // button first, kept or not. Added again, each callback ahead of HeadsUp's goes after it and hears a kept button as
    // a blocked release. False, changing nothing, when HeadsUp's own is not where Ashita 4.3 keeps it.
    bool PutXInputFirst(IXInput* xinput)
    {
        const auto* list = reinterpret_cast<const uint8_t*>(xinput) + kXInputCallbacks;
        if (!headsup::Readable(list, 2 * sizeof(void*))) return false;
        const auto* begin = *reinterpret_cast<const XInputCallback* const*>(list);
        const auto* end   = *reinterpret_cast<const XInputCallback* const*>(list + sizeof(void*));
        if (begin == nullptr || end < begin || end - begin > static_cast<ptrdiff_t>(kMostCallbacks) ||
            !headsup::Readable(reinterpret_cast<const uint8_t*>(begin), static_cast<size_t>(end - begin) * sizeof(XInputCallback)))
            return false;
        std::vector<std::tuple<std::string, xinputgetstatecallback_f, xinputcallback_f>> ahead;
        const XInputCallback* at = begin;
        for (; at != end && at->button != OnXInput; ++at)
        {
            std::optional<std::string> alias = AliasOf(at->alias);
            if (!alias) return false;
            ahead.emplace_back(std::move(*alias), at->state, at->button);
        }
        if (at == end) return false;
        for (const auto& [alias, state, button] : ahead)
        {
            xinput->RemoveCallback(alias.c_str());
            xinput->AddCallback(alias.c_str(), state, button);
        }
        return true;
    }
}

class HeadsUp;
namespace
{
    HeadsUp* g_Plugin = nullptr; // the loaded plugin, for the Present hook to draw with
}

class HeadsUp final : public IPlugin
{
    IAshitaCore* m_AshitaCore = nullptr;
    headsup::Settings m_Settings;
    AshitaStore m_Store;
    headsup::ChangedKeys m_SavedKeys{m_Store};
    std::optional<double> m_SettingsChangedAt;
    double m_LastSaveMs   = 0.0;
    size_t m_LastSaveKeys = 0; // how many keys the last save had for the file
    headsup::Tracker m_Tracker;
    // UpdateTracker's, kept as members for their room.
    std::vector<headsup::ActorInput> m_Inputs;
    headsup::PopupTestRun m_PopupTest; // the Combat Text page's samples, while it is open
    headsup::HeldPopups m_HeldPopups;   // the game's popups as HeadsUp shows them, past the game's end of them
    headsup::PopupRun m_PopupRun;       // the frame's, by Combat Popups
    std::vector<uint32_t> m_AliveMobs; // which lose their placeholder timers
    std::vector<headsup::PetLink> m_Pets;
    std::vector<headsup::CheckCandidate> m_Checkable;
    headsup::PhTimers m_PhTimers;
    headsup::DamageMeter m_DamageMeter;
    headsup::StatusTrack m_StatusTrack;
    std::vector<uint32_t> m_Living; // the living players' and mobs' server ids, who keep their tracked statuses
    headsup::Activity m_Activity; // whether you have moved or turned lately, which a placeholder's timer asks
    std::optional<headsup::OutpostFile> m_Outposts; // read from its file when first needed
    std::vector<headsup::TimerLine> m_TimerLines;
    uint16_t m_SelfIndex = 0;
    uint16_t m_Zone      = 0; // this frame
    headsup::Nation m_Nation = headsup::Nation::None; // NationNow's
    headsup::CharacterReadings m_Held; // the panel's readings of you, kept while you zone
    headsup::OutlineRenderer m_Outline;
    using XIrisOutlinesFn = void(__cdecl*)(const char* source, const XIrisActorOutline* entries, uint32_t count);
    XIrisOutlinesFn m_XIrisOutlines = nullptr; // null without XIris
    headsup::NoOutlineWatch m_NoOutlineWatch;
    headsup::GameNames m_Names;
    headsup::NameplateRenderer m_Nameplates;
    headsup::BarInput m_BarInput;
    headsup::RmlHost m_Rml;
    headsup::RmlBar m_RmlBar;
    headsup::RmlMenu m_RmlMenu;
    headsup::GameWindows m_GameWindows;
    headsup::MenuInput m_MenuInput;
    bool m_RmlTried = false;
    headsup::BarClicks m_BarClicks{m_BarInput};
    headsup::PointerSwap m_Pointer;
    std::vector<HANDLE> m_LoadedFonts;
    headsup::NameHook m_NameHook;
    headsup::ArrowHook m_ArrowHook;
    headsup::ModelHook m_ModelHook;
    headsup::CombatTextHook m_CombatTextHook;
    headsup::WindowHook m_WindowHook;
    bool m_WindowHookTried = false; // it patches the game's code, so it starts only once someone wants it
    headsup::PointerFix m_PointerFix;
    bool m_CursorClipped = false; // Windows' pointer held in the game's window by Lock Cursor to Window
    POINT m_LastPointer{-1, -1}; // Windows' pointer in the client area at the last frame
    headsup::StripTextReader m_StripText;
    std::optional<std::string> m_StripTextFound; // Find's result once looked for, said by the dev dump
    headsup::StripObject m_HelpBytes{}, m_TitleBytes{}; // this frame's
    headsup::StripObject m_LastHelp{}, m_LastTitle{};   // the bytes m_Strip was converted from
    bool m_StripConverted = false;
    headsup::StripText m_Strip;
    headsup::WeatherReader m_WeatherReader;
    headsup::PlayerLookups m_Lookups;             // whom Look Up Players asks the search server about, and when
    headsup::SearchClient m_Search;
    headsup::SearchAddressReader m_SearchAddress;
    bool m_SearchAddressTried = false;            // it scans the client's code, so once
    uint32_t m_SearchNonce    = 0;
    bool m_WeatherTried = false; // it scans the client's code, so once
    headsup::MapSquareReader m_MapSquare;
    bool m_MapSquareTried = false; // it scans the client's code, so once
    headsup::NetStatsReader m_NetStats;
    bool m_NetStatsTried = false; // it scans the client's code, so once
    std::optional<headsup::NetCounters> m_Counters; // the last read, kept between samples
    std::optional<double> m_CountersReadAt;
    headsup::PlayOnlineReader m_PlayOnline;
    headsup::FishReader m_Fish;
    bool m_FishTried = false; // it scans the client's code, so once
    // The list under the fishing bar, made once a bite: the pool takes a search of the zone. Keyed by the fish's full
    // stamina only to tell one bite from the next.
    std::optional<std::pair<int32_t, headsup::FishSize>> m_CatchesFor;
    std::vector<headsup::FishBarRow> m_Catches;
    headsup::FishBar m_FishBar;
    // A Case playing: its strip, when it started, how long it runs and the size its texts were drawn at.
    struct CasePlay
    {
        headsup::CaseRun run;
        double started;
        float length, unit;
    };
    std::optional<CasePlay> m_Case;
    // A catch a packet told of, played the next frame, with where and with what you fished as it arrived: the game
    // takes the bait off after it, so the last bait of a stack is gone a frame later.
    struct CaseCaught
    {
        uint16_t item;
        headsup::Angler angler;
    };
    std::optional<CaseCaught> m_CaseCaught;
    headsup::CaseRender m_CaseRender;
    headsup::CombatPopupRender m_CombatPopups;
    headsup::CaseBoxes m_CaseBoxes;
    headsup::WaveOut m_CaseSound;
    bool m_CaseMoving = false, m_CaseRefused = false;
    bool m_PlayOnlineTried = false; // it scans the client's code, so once
    std::optional<headsup::PlayOnlineCounts> m_PlayOnlineCounts; // read with the counters
    headsup::Party m_PartySeen; // the party as last read, for the members' max HP and MP
    headsup::PartyArm m_PartyArm; // the Party pop-out's control waiting for its second press
    headsup::ConnectionMeter m_Connection;
    headsup::WebGet m_TurnInFetch;                 // Phoenix's site, for today's guild point turn-ins
    headsup::WebGet m_FeedbackPost;                // the Feedback page's, to the team's feedback service
    headsup::WebGet m_UpdateFetch;                 // GitHub's newest HeadsUp release, for the Update widget
    std::string m_Update;                          // its version while newer than this build's
    double m_UpdateCheckAt = 0.0;
    std::optional<headsup::GuildPatterns> m_TurnIns;
    std::optional<int64_t> m_TurnInsDay;           // the day in Japan they are for
    std::optional<size_t> m_NearestRoute;          // the nearest ship last found, kept while none is, as aboard it
    uint16_t m_NearestShipZone = 0;                // where it was last looked for
    double m_NearestShipAt     = 0.0;              // and when
    bool m_TurnInsRead = false, m_TurnInsFailed = false;
    double m_TurnInsRetry = 0.0;                   // the next fetch after one that got no answer
    std::optional<int64_t> m_TurnInsAsked;         // when the fetch under way was asked for
    headsup::FreeSpaceWalk m_SpaceWalk;
    headsup::CpuMeter m_Cpu;
    std::optional<uint64_t> m_Mapped; // the process's VirtualSize, read with the processor time
    bool m_UnderWine = false;
    std::mutex m_LinuxXILock;
    headsup::LinuxXIState m_LinuxXI;
    std::optional<double> m_LinuxXIAt; // when it came
    bool m_HooksTried = false;
    std::string m_PointerFailure; // why the swap did not start; said once, tried again when the setting changes or the folder is read again
    std::tuple<headsup::PointerIcon, std::string, int> m_PointerFor; // the icon, file and size the pointer was started for
    headsup::InstalledFonts m_Fonts;
    std::vector<std::string> m_MenuFonts; // the kMenuFonts this system has, from Initialize on
    headsup::PlayerState m_Player;
    headsup::CheckResults m_Checks;
    headsup::AutoCheck m_AutoCheck;
    headsup::GameState m_GameState;
    std::unordered_set<uint16_t> m_BuffSynced; // you and your party, from the buffs the game keeps, this frame
    std::vector<uint32_t> m_PartyIds;           // server IDs of you, your party and alliance, this frame
    std::optional<double> m_FriendsReadAt;
    headsup::FriendListReader m_FriendList;
    std::vector<uint32_t> m_Friends; // the characters your friends play, by server id in ascending order
    std::vector<std::string> m_FriendNames; // the names they were added by, for a friend the list has no character of yet
    std::vector<headsup::FriendEntry> m_FriendEntries; // the friend list as last read, for the notices and Friends Included
    headsup::FriendWatch m_FriendWatch;
    std::optional<headsup::FriendsIncluded> m_FriendsIncluded; // read from its file when first needed
    headsup::NoticeStack m_Notices;
    headsup::NoticeBox m_NoticeBox;
    headsup::SoundWaits m_NoticeWaits;
    headsup::WaveOut m_NoticeSound; // its own, so a notice cuts off no Case's click
    double m_NoticesAt   = 0.0; // the last frame the notices were drawn, for their slide
    bool m_NoticeHeld = false; // the pointer was over a notification at the last frame, which holds their clocks
    std::map<int, std::optional<headsup::Sound>> m_NoticeSounds; // by sound choice, read the first time one plays
    std::unordered_map<uint32_t, headsup::PlayerJobs> m_PartyJobs; // theirs as the party list has them, by server ID
    std::unordered_map<uint32_t, headsup::Pool> m_PartyPools;       // and their HP and MP
    headsup::PlayerJobs m_OwnJobs;                                // yours as the game has them, this frame
    bool m_DebugPending = false;
    bool m_Screenshot = false;
    bool m_GameKeysHeld = false; // Ashita keeps the keyboard from the game while a text box of HeadsUp's has it
    std::mutex m_CommandLock;
    std::vector<std::string> m_Commands; // /hu lines as they came, until the frame that runs them
    headsup::ShotWatch m_Shot;
    headsup::KeyPress m_ShotKey;
    bool m_SceneCopied      = false; // this frame: the first draw to cover the back buffer came
    bool m_LoneCursorsDrawn = false; // this frame
    bool m_UiHidden = false;
    bool m_EventHides = false; // an event alone hides HeadsUp's windows: no screenshot, no map
    float m_GuiAlpha = 1.0f;
    int m_GuiFlags = 0;
    bool m_FontsWereVisible = true, m_PrimitivesWereVisible = true;
    bool m_PlatesPlaced = false; // this frame, in the scene or at the back-buffer EndScene

#ifdef HEADSUP_DEV
    headsup::DrawDump m_DrawDump;
    headsup::PointerWatch m_PointerWatch;
    headsup::MouseWatch m_MouseWatch;
    // config/headsup/settings_window.json, the window's layout in place of the built-in one while one is read.
    std::unique_ptr<headsup::OwnedLayout> m_WindowFile;
    headsup::WindowLayout m_WindowFileView;
    // The layout with the extras' settings page, while they have one.
    std::vector<headsup::LayoutPage> m_ExtraPages;
    headsup::WindowLayout m_ExtraLayout;
    // Input played into HeadsUp's own mouse and keyboard handlers as Ashita would hand it over, a step a frame:
    // what /hu play queued, for trying the windows where no real pointer is.
    struct PlayedInput
    {
        bool key;
        uint32_t message;
        WPARAM wParam;
        LPARAM lParam;
    };
    std::deque<PlayedInput> m_Played;
    bool m_TestMenuAsked = false; // /hu testmenu, for the next frame's windows
#endif
    bool m_Drawing      = false; // drawing nameplates: our own draws come back through the hooks
    bool m_DrewInScene  = false; // this frame
    bool m_PopupsDrawn  = false; // this frame's combat popups, into the scene image
    // What HeadsUp works around: written to a log while Debug Mode's Logging is on, and never to chat.
    headsup::NoteLog m_Notes;
    std::FILE* m_NoteFile = nullptr;
    std::string m_NoteFileName; // the last one opened, for the Debug Mode card
    bool m_NoteFileRefused = false; // could not be made; tried again when Logging is turned on again
    std::optional<DWORD> m_QuadStates; // the bar's (RecordQuadStates), freed at unload
    bool m_QuadStatesTried = false;
    bool m_ReadTexture     = true; // GetTexture can be called on this device without keeping the texture
    IDirect3DDevice8* m_Device = nullptr;
    headsup::SetupPreview m_SetupPreview;
    // The game's tables of where its files are and of players' models, read when Setup's preview first wants a model.
    std::optional<headsup::FileTables> m_FileTables;
    std::optional<headsup::PlayerTables> m_PlayerTables;
    headsup::CursorTargets m_CursorTargets;
    float m_MenuWidth   = 0.0f;
    // The windows the hook moves, as last given it (none until the first frame), and those it has seen.
    std::vector<headsup::ViewShift> m_PlacedShifts;      // what the window hook was last given
    std::vector<std::string> m_HiddenWindows;  // the windows the hook was last told to hide
    std::vector<std::string> m_ExtraHidden;    // and those the extras asked to hide
    std::vector<headsup::WindowPlace> m_PlacedPins;
    std::vector<headsup::WindowStand> m_WindowPlaces; // for the settings window, while it is open
    std::optional<std::string> m_WindowLog;   // /hu windowlog's file, while it runs
    std::vector<std::string> m_OpenWindows;   // the game's windows drawn in the last frame, by short name
    std::vector<std::string> m_LastOpen;      // the open windows it wrote last
    std::vector<std::string> m_SeenWindows;   // what the window hook has: the settings' windows and groups
    std::vector<std::string> m_CursorFiles;      // the cursors folder's, as the Target Cursor and Cursor Icon lists offer them
    std::vector<std::string> m_ThemeFiles;       // the themes folder's, as the Theme dropdown offers them
    // The custom theme as its file was last read or written: its name and palette.
    std::optional<std::pair<std::string, headsup::BarPalette>> m_ThemeWritten;
    std::vector<std::string> m_ProfileNames;     // the profiles folder's, as the Profiles card offers them
    std::string m_Profile;   // the profile in use; empty for the settings.ini of before profiles
    std::string m_Character; // the character logged in, empty before one is
    bool m_AutoSaveWas = true; // Save Automatically as last saved or loaded
    headsup::CharacterProfiles m_CharacterProfiles;
    std::optional<std::string> m_CursorFileRead; // the File cursor read last, whether or not it was one
    std::string m_GameFontFailure;                // why the game's font could not be read; empty when it was
    std::string m_GamePearlFailure;               // why the game's pearl could not be read; empty when it was
    std::string m_PlayOnlineIconsFailure;         // why its PlayOnline icons could not be; empty when they were
    std::string m_NationCrestsFailure;            // why the nations' crests could not be; empty when they were
#ifdef HEADSUP_DEV
    std::string m_ExtraPicturesFailure; // why the extras' pictures could not be; empty when they were
#endif
    headsup::WindowSkins m_WindowSkins;           // the game's window art, by Window Type
    std::array<std::string, headsup::kWindowTypes> m_SkinFailures; // why a type's art could not be read
    std::array<bool, headsup::kWindowTypes> m_SkinWarned{};        // whether that was said
    headsup::WindowTypeReader m_WindowTypeReader;
    std::optional<headsup::GameSkinLook> m_SkinLook; // the art drawn now, while the panel or the window uses it
    std::optional<headsup::ColorPicture> m_GamePearl;
    std::optional<headsup::PlayOnlineIcons> m_PlayOnlineIcons;
    std::optional<headsup::NationCrests> m_NationCrests;
    std::optional<int> m_PearlOutlineDrawn;       // the outline the pearl was last drawn with
    bool m_GameFontWarned = false;
    float m_MenuHeight  = 0.0f;
    int m_CaptureLeft   = 0;
    std::string m_CapturePath;
    std::string m_LastReport; // the file the last report or watch went to, which the settings window names
    std::string m_Capture;
    double m_CaptureLast = 0.0;
    LARGE_INTEGER m_QpcFrequency{};
    double m_LastPresent = 0.0;
    double m_FrameMs     = 0.0;
    headsup::FrameStats m_FrameStats;
    headsup::ExpTracker m_Exp;
    headsup::ChainTracker m_Chain;
    headsup::ExpBonuses m_Bonuses;
    uint32_t m_BonusesOf    = 0;     // the character m_Bonuses is of
    bool m_DedicationLoaded = false; // their saved Dedication was looked at
    std::optional<headsup::DedicationSave> m_DedicationSaved;
    headsup::SkillTracker m_SkillTenths;
    std::optional<std::pair<uint32_t, double>> m_LastDefeat; // the mob of the last defeat message, and when
    std::unordered_map<uint32_t, std::pair<int, double>> m_DeadLevels; // a dead mob's checked level, and when it died
    headsup::MobTreasureHunters m_TreasureHunters;

public:
    const char* GetName(void) const override { return kName; }
    const char* GetAuthor(void) const override { return "tanyrus"; }
    const char* GetDescription(void) const override
    {
        return "Outlines monsters by whether they will attack you and replaces the game's nameplates with its own.";
    }
    const char* GetLink(void) const override { return ""; }
    double GetVersion(void) const override
    {
        double version = 0.0;
        std::from_chars(kVersion, kVersion + std::strlen(kVersion), version);
        return version;
    }
    int32_t GetPriority(void) const override { return kPriority; }
    uint32_t GetFlags(void) const override
    {
        return static_cast<uint32_t>(Ashita::PluginFlags::UseCommands | Ashita::PluginFlags::UseText |
                                     Ashita::PluginFlags::UsePackets | Ashita::PluginFlags::UseDirect3D |
                                     Ashita::PluginFlags::UsePluginEvents);
    }

    // LinuxXI's report, raised in its own Present: kept for the Memory widget, and nothing of the bar touched here.
    void HandleEvent(const char* eventName, const void* eventData, const uint32_t eventSize) override
    {
        try
        {
            if (eventName == nullptr || std::strcmp(eventName, headsup::kLinuxXIReportEvent) != 0) return;
            const headsup::LinuxXIState state{headsup::ReadLinuxXIReport(eventData, eventSize), headsup::OtherLinuxXIVersion(eventData, eventSize)};
            const std::lock_guard lock(m_LinuxXILock);
            m_LinuxXI   = state;
            m_LinuxXIAt = Now();
        }
        catch (...)
        {
        }
    }

    bool Initialize(IAshitaCore* core, ILogManager* logger, const uint32_t id) override
    {
        UNREFERENCED_PARAMETER(logger);
        UNREFERENCED_PARAMETER(id);
        const headsup::CNumbers numbers;
        m_AshitaCore = core;
        g_Plugin     = this;
        g_Resources  = core->GetResourceManager();
        g_Player     = core->GetMemoryManager()->GetPlayer();
        QueryPerformanceFrequency(&m_QpcFrequency);
        m_UnderWine = headsup::UnderWine();
        IConfigurationManager* config = core->GetConfigurationManager();
        m_Store.config                = config;
        m_MenuWidth                   = config->GetFloat(kBootConfig, kRegistry, kMenuWidth, 0.0f);
        m_MenuHeight                  = config->GetFloat(kBootConfig, kRegistry, kMenuHeight, 0.0f);
        const char* padsin            = config->GetString(kBootConfig, kRegistry, kPadButtons);
        const headsup::PadBindings pad = headsup::PadBindingsFrom(padsin != nullptr ? padsin : "");
        m_MenuInput                   = headsup::MenuInput(pad);
        size_t fonts = 0;
        for (const headsup::BundledFont* font = headsup::BundledFonts(fonts); fonts-- > 0; ++font)
        {
            DWORD installed = 0;
            // Loaded for this process only: nothing is written to the system's fonts.
            if (HANDLE handle = AddFontMemResourceEx(const_cast<unsigned char*>(font->data), static_cast<DWORD>(font->bytes), nullptr,
                    &installed);
                handle != nullptr)
                m_LoadedFonts.push_back(handle);
        }
        for (const headsup::MenuFont& choice : headsup::kMenuFonts)
            if (headsup::MenuFontInstalled(choice)) m_MenuFonts.emplace_back(choice.name);
        if (ProfilesOn())
        {
            m_CharacterProfiles = headsup::ReadCharacterProfiles(ReadText(ConfigPath(headsup::kCharactersFile)));
            // Before anyone logs in, the profile played last.
            if (!m_CharacterProfiles.last.empty() && Exists(ProfileFile(m_CharacterProfiles.last)))
                m_Profile = m_CharacterProfiles.last;
        }
        LoadSettings();
        ScanCursors();
        ScanThemes();
        ScanProfiles();
#ifdef HEADSUP_DEV
        ReadWindowFile(false);
#endif
        g_Gui       = core->GetGuiManager();
        g_BarClicks = &m_BarClicks;
#ifdef HEADSUP_DEV
        g_MouseWatch = &m_MouseWatch;
        g_BarSeen    = &m_BarInput;
#endif
        core->GetInputManager()->GetMouse()->AddCallback(kName, OnMouse);
        core->GetInputManager()->GetKeyboard()->AddCallback(kName, nullptr, nullptr, OnKeyboard);
        core->GetInputManager()->GetController()->AddCallback(kName, nullptr, nullptr, OnDirectInput);
        core->GetInputManager()->GetXInput()->AddCallback(kName, nullptr, OnXInput);
        if (!PutXInputFirst(core->GetInputManager()->GetXInput())) Note("could not take the controller ahead of the addons, so they may still act on buttons a HeadsUp window uses.");
        g_Rml = &m_Rml;
        return true;
    }

    void Release(void) override
    {
        if (m_XIrisOutlines != nullptr) m_XIrisOutlines(kName, nullptr, 0);
        const headsup::CNumbers numbers;
        SavePending();
        SaveDedication();
        SetScreenshot(false);
        HoldGameKeys(false);
        LockCursor(false);
        m_AshitaCore->GetInputManager()->GetMouse()->RemoveCallback(kName);
        m_AshitaCore->GetInputManager()->GetKeyboard()->RemoveCallback(kName);
        m_AshitaCore->GetInputManager()->GetController()->RemoveCallback(kName);
        m_AshitaCore->GetInputManager()->GetXInput()->RemoveCallback(kName);
        g_Rml = nullptr;
        {
            const std::lock_guard hold(g_MenuInbox.lock);
            g_MenuInbox.open = false;
            g_MenuInbox.events.clear();
        }
        g_SyncClicks = false;
        g_Gui        = nullptr;
        g_Resources  = nullptr;
        g_Player     = nullptr;
        if (const std::string failure = m_NameHook.Stop(); !failure.empty()) Print(failure + ".");
        if (const std::string failure = m_ArrowHook.Stop(); !failure.empty()) Print(failure + ".");
        if (const std::string failure = m_ModelHook.Stop(); !failure.empty()) Print(failure + ".");
        if (const std::string failure = m_CombatTextHook.Stop(); !failure.empty()) Print(failure + ".");
        if (const std::string failure = m_WindowHook.Stop(); !failure.empty()) Print(failure + ".");
        if (const std::string failure = m_PointerFix.Stop(); !failure.empty()) Print(failure + ".");
        m_Pointer.Stop();
        m_Fonts.Wait();
        m_Search.Stop();
        m_TurnInFetch.Stop();
        m_FeedbackPost.Stop();
        m_UpdateFetch.Stop();
        m_Nameplates.Release();
        m_SetupPreview.Release();
        g_AfterGui = nullptr;
        UnpatchSlot(g_PresentSlot, reinterpret_cast<void*>(&HookedPresent), g_RealPresent);
        g_BeforeReset = nullptr;
        UnpatchSlot(g_ResetSlot, reinterpret_cast<void*>(&HookedReset), g_RealReset);
        g_Plugin = nullptr;
        m_RmlBar.Release();
        m_RmlMenu.Close();
        m_GameWindows.Close();
        m_FishBar.Close();
        m_NoticeBox.Close();
#ifdef HEADSUP_DEV
        headsup::dev::Close();
#endif
        m_CaseBoxes.Close();
        m_CaseRender.Release();
        m_CombatPopups.Release();
        m_CaseSound.Stop();
        m_NoticeSound.Stop();
        m_Case.reset();
        m_Rml.Stop();
        // After the renderers, which hold fonts made from these until they release.
        for (HANDLE handle : m_LoadedFonts)
            RemoveFontMemResourceEx(handle);
        m_LoadedFonts.clear();
        if (m_QuadStates) m_Device->DeleteStateBlock(*m_QuadStates);
        g_BarClicks = nullptr;
#ifdef HEADSUP_DEV
        g_MouseWatch = nullptr;
        g_BarSeen    = nullptr;
#endif
        g_BarOn     = false;
        CloseNotes();
        // Ashita would keep the settings' values loaded after this, for the next load to find even with the file gone.
        m_AshitaCore->GetConfigurationManager()->Delete(kConfigAlias);
    }

    bool Direct3DInitialize(IDirect3DDevice8* device) override
    {
        m_Device      = device;
        m_ReadTexture = !headsup::GetTextureLeaks();
        m_XIrisOutlines = reinterpret_cast<XIrisOutlinesFn>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleA(headsup::kDirect3DModule), headsup::kXIrisOutlinesExport)));
        HookPresent(device);
        HookReset(device);
        m_Outline.SetDevice(device);
        m_Names.SetDevice(device);
        m_Nameplates.SetDevice(device);
        m_Nameplates.SetGameStatusIcon(GameStatusIcon);
        m_SetupPreview.SetDevice(device);
        m_NameHook.SetDevice(device);
        m_CombatTextHook.SetDevice(device);
        return true;
    }

    bool HandleCommand(int32_t mode, const char* command, bool injected) override
    {
        UNREFERENCED_PARAMETER(mode);
        UNREFERENCED_PARAMETER(injected);
        if (command == nullptr) return false;
        const std::vector<std::string> args = headsup::SplitLower(command);
        if (args.empty() || (args[0] != "/headsup" && args[0] != "/hu")) return false;
        // A queued command (a script's, another plugin's) comes on a thread of Ashita's, not the game's: what it
        // does waits for the next frame, on the thread everything else here runs on.
        const std::lock_guard lock(m_CommandLock);
        m_Commands.emplace_back(command);
        return true;
    }

    void RunCommands()
    {
        std::vector<std::string> commands;
        {
            const std::lock_guard lock(m_CommandLock);
            commands.swap(m_Commands);
        }
        for (const std::string& command : commands)
            RunCommand(headsup::SplitLower(command.c_str()), command.c_str());
    }

    void RunCommand(const std::vector<std::string>& args, [[maybe_unused]] const char* command)
    {
        if (args.size() == 1)
        {
            if (m_Rml.Running())
                m_RmlMenu.open = !m_RmlMenu.open;
            else
                Print("the settings window cannot open: RmlUi is not running.");
        }
        else if (args[1] == "on" || args[1] == "off")
        {
            m_Settings.enabled  = args[1] == "on";
            m_SettingsChangedAt = Now();
            SavePending();
            Print(std::string("HeadsUp ") + (m_Settings.enabled ? "on" : "off"));
        }
        else if (args[1] == "screenshot")
            SetScreenshot(!m_Screenshot);
        else if (args[1] == "debug")
            m_DebugPending = true;
        else if (args[1] == "dps" && args.size() > 2 && args[2] == "reset")
        {
            m_DamageMeter.Reset();
            Print("the DPS widget's damage is reset.");
        }
#ifdef HEADSUP_DEV
        else if (args[1] == "setup")
            m_RmlMenu.StartSetup(m_Settings, true);
#endif
        else if (args[1] == "rml")
        {
            if (!m_Rml.Running())
                Print("RmlUi is not running.");
            else if (args.size() > 2 && args[2] == "debug")
                m_Rml.SetDebugger(!m_Rml.DebuggerVisible());
            else
                Print("/hu rml debug opens RmlUi's debugger.");
        }
        else if (args[1] == "popup" && args.size() > 2)
        {
            // Pins a widget's popup by the name the settings file gives it, in lower case, or none.
            std::optional<headsup::PanelWidget> pinned;
            for (int slot = 0; slot < headsup::kPanelSlots; ++slot)
            {
                std::string name = headsup::PanelWidgetName(headsup::WidgetInSlot(slot));
                for (char& c : name)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (name == args[2]) pinned = headsup::WidgetInSlot(slot);
            }
            if (!pinned && args[2] != "off")
                Print("/hu popup: no widget is named " + args[2] + ".");
            else if (pinned) // a widget in a combined pill pins the pill's popup, named by its first widget
                m_BarInput.Pin(headsup::Panel(m_Settings).group[headsup::SlotOf(*pinned)]);
            else
                m_BarInput.Pin(std::nullopt);
        }
        else if (args[1] == "windowlog")
        {
            // Every change in which game windows are open, so windows that open together can be told apart.
            if (args.size() > 2 && args[2] == "stop")
            {
                m_WindowLog.reset();
                Print("windowlog stopped.");
            }
            else
            {
                m_WindowLog = OwnFolder(kLogsFolder) + "\\windows.log";
                m_LastOpen.clear();
                // The line the windows are placed under, with and without the help bar, in the game's menu pixels.
                if (const std::optional<headsup::HelpBand> band = HelpBandNow())
                    if (FILE* log = std::fopen(m_WindowLog->c_str(), "a"))
                    {
                        std::fprintf(log, "band %d topBar %d fromBottom %d screen %dx%d\n", band->bottom, band->topBar,
                            band->fromBottom, band->screenRight, band->screenBottom);
                        std::fclose(log);
                    }
                Print("windowlog: writing which game windows are open to " + *m_WindowLog + "; /hu windowlog stop ends it.");
            }
        }
        else if (args[1] == "menu" && args.size() > 2)
        {
            if (!m_RmlMenu.OpenPage(args[2])) Print("/hu menu: no page is named " + args[2] + ".");
#ifdef HEADSUP_DEV
            // A number last scrolls the page that many pixels down.
            const std::optional<float> pixels = headsup::NumberIn(args.back());
            if (args.size() > 3 && pixels) m_RmlMenu.ScrollTo(*pixels);
#endif
        }
#ifdef HEADSUP_DEV
        else if (args[1] == "play")
            Play(args, command);
        else if (args[1] == "drawdump")
            Print(m_DrawDump.Start(args.size() > 2 ? args[2] : "", Now(), m_AshitaCore, OwnFolder(kLogsFolder)));
        else if (args[1] == "codedump")
            Print(headsup::WriteCodeDump(OwnFolder(kLogsFolder)));
        else if (args[1] == "windowowners")
        {
            const std::string path = OwnFolder(kLogsFolder) + "\\windowowners.txt";
            WriteText(path, headsup::WindowHook::OwnersReport());
            Print("windowowners: wrote each open game window's owner to " + path);
        }
        else if (args[1] == "namedump")
            Print(headsup::ArmNameDump(m_NameHook.Running()));
        else if (args[1] == "stackdump")
            Print(headsup::ArmStackDump());
        else if (args[1] == "popuplog")
            Print(headsup::StartPopupLog(args.size() > 2 ? args[2] : "", Now(), OwnFolder(kLogsFolder),
                m_CombatTextHook.Running() && m_CombatTextHook.TieProblem().empty()));
        else if (args[1] == "testpopup")
            Print(headsup::TestPopup(args, m_AshitaCore->GetMemoryManager()->GetEntity(), m_SelfIndex, m_CombatTextHook));
        else if (args[1] == "mousewatch")
            Print(args.size() > 2 && args[2] == "stop" ? m_MouseWatch.Stop() : m_MouseWatch.Start(OwnFolder(kLogsFolder)));
        else if (args[1] == "pointerwatch")
            Print(args.size() > 2 && args[2] == "stop" ? m_PointerWatch.Stop() : m_PointerWatch.Start(OwnFolder(kLogsFolder), Now()));
        else if (args[1] == "stripdump")
        {
            FindStripText();
            Print(headsup::WriteStripDump(m_StripText, *m_StripTextFound, OwnFolder(kLogsFolder)));
        }
        else if (args[1] == "testmenu")
        {
            if (m_Rml.Running())
                m_TestMenuAsked = true;
            else
                Print("RmlUi is not running.");
        }
        else if (headsup::dev::Command(args, [&](const std::string& line) { Print(line); }))
            return;
#endif
        else
        {
            Print("/headsup or /hu: open or close the settings window");
            Print("/hu on | /hu off: turn all of HeadsUp (outlines, nameplates, the widget panel and the rest) on or off");
            Print("/hu screenshot: hide every name, HeadsUp's bar and menu and every addon window until it is run again; bind it with /bind");
            Print("/hu debug: write what every outline and nameplate show to logs/headsup");
            Print("/hu dps reset: clear the DPS widget's damage and fight time");
            Print("/hu menu <page>: open the settings at a page, such as entities, mobs or toppanel");
            Print("/hu popup <widget> | off: pin a widget's pop-out open, such as zone or vanatime");
            Print("/hu windowlog [stop]: write which game windows are open, as it changes, to logs/headsup/windows.log");
#ifdef HEADSUP_DEV
            Print("/hu setup: walk through the main settings again, with a preview of each");
            Print("/hu drawdump [seconds | watch | stop]: write every draw call of one frame to logs/headsup after the delay, or watch every frame for name glitches until stopped");
            Print("/hu codedump: write the client's loaded image to logs/headsup");
            Print("/hu windowowners: write each open game window's owner, its class and its layout's first bytes to logs/headsup");
            Print("/hu namedump: write every call into the game's name routine during one frame to logs/headsup");
            Print("/hu stackdump: write the stack at the character draws of one frame to logs/headsup");
            Print("/hu popuplog [seconds]: log every combat popup the game decides on, starts, builds and draws for that long (30 by default) to logs/headsup");
            Print("/hu testpopup <message> <value>: pop the game's own combat popup for that message and value over your character, as if you did it to yourself");
            Print("/hu pointerwatch [stop]: log every change in the mouse pointer and the game's own to logs/headsup until stopped");
            Print("/hu mousewatch [stop]: log every mouse message and what HeadsUp made of it to logs/headsup until stopped");
            Print("/hu stripdump: write the game's top-strip text, every level, to logs/headsup");
            Print("/hu testmenu: open or close a game window that shows what every game window can do");
            headsup::dev::Help([&](const std::string& line) { Print(line); });
#endif
        }
    }

    // The only chat lines HeadsUp keeps out: the checker and simplelog addons' reports of a check HeadsUp made by itself.
    // Phoenix's answer to !th gives your target's Treasure Hunter.
    bool HandleIncomingText(int32_t mode, bool indent, const char* message, int32_t* modifiedMode, bool* modifiedIndent,
        char* modifiedMessage, bool injected, bool blocked) override
    {
        UNREFERENCED_PARAMETER(mode);
        UNREFERENCED_PARAMETER(indent);
        UNREFERENCED_PARAMETER(modifiedMode);
        UNREFERENCED_PARAMETER(modifiedIndent);
        UNREFERENCED_PARAMETER(modifiedMessage);
        UNREFERENCED_PARAMETER(blocked);
        if (message != nullptr && !injected)
            if (const std::optional<int> level = headsup::TreasureHunterAnswerOf(message))
                if (const headsup::ActorInfo* target = m_Tracker.FindIndex(m_CursorTargets.target);
                    target != nullptr && target->kind == headsup::EntityKind::Mob)
                    m_TreasureHunters.Learned(target->serverId, *level);
#ifdef HEADSUP_DEV
        if (message != nullptr && !injected && m_Settings.enabled)
        {
            // The game's line holds each auto-translate phrase as its code: Ashita spells it out.
            char spelled[kChatLineBytes] = {};
            m_AshitaCore->GetChatManager()->ParseAutoTranslate(message, spelled, sizeof(spelled), true);
            WithDevHost([&](const headsup::dev::Host& host) { headsup::dev::ChatLine(spelled[0] != '\0' ? spelled : message, host); });
        }
#endif
        return message != nullptr && m_AutoCheck.OwnReport(message, Now());
    }

#ifdef HEADSUP_DEV
    // What the developer's extras are lent for one call.
    template <typename Use>
    void WithDevHost(Use use)
    {
        const auto command = [&](const std::string& line) {
            m_AshitaCore->GetChatManager()->QueueCommand(static_cast<int32_t>(Ashita::CommandMode::Typed), line.c_str());
        };
        const auto sound = [&](headsup::NoticeKind kind) { PlayNotice(kind); };
        const auto read  = [&](std::string_view name) { return ReadText(ConfigPath(name)); };
        const auto write = [&](std::string_view name, std::string_view text) { return WriteText(ConfigPath(name), text); };
        std::vector<std::string> party;
        IMemoryManager* memory = m_AshitaCore->GetMemoryManager();
        IParty* members        = memory->GetParty();
        for (uint32_t m = 1; m < static_cast<uint32_t>(headsup::kPartySize); ++m) // 0 is you
            if (const char* name = members->GetMemberName(m); members->GetMemberIsActive(m) != 0 && name != nullptr && *name != '\0')
                party.emplace_back(name);
        IInventory* inventory = memory->GetInventory();
        const auto item = [&](uint32_t container, uint32_t slot) -> std::optional<headsup::dev::BagItem> {
            const Ashita::FFXI::item_t* in = inventory->GetContainerItem(container, slot);
            if (in == nullptr || in->Id == 0) return std::nullopt;
            headsup::dev::BagItem held{in->Id, in->Count, in->Flags};
            std::ranges::copy(in->Extra, held.extra.begin());
            return held;
        };
        const auto bagSize = [&](uint32_t container) { return inventory->GetContainerCountMax(container); };
        const auto facts   = [](uint16_t id) -> std::optional<headsup::dev::ItemFacts> {
            const IItem* found = g_Resources != nullptr ? g_Resources->GetItemById(id) : nullptr;
            if (found == nullptr) return std::nullopt;
            const std::string description = found->Description[0] != nullptr ? found->Description[0] : "";
            return headsup::dev::ItemFacts{found->Name[0] != nullptr ? found->Name[0] : "", found->Flags, found->StackSize,
                found->Level, found->Races, found->Jobs, found->Damage, found->Delay,
                headsup::Cp932ToUtf8(headsup::KeptElementMarks(description), [](const std::string& bytes) { return Cp932AsUtf8(bytes); }),
                found->MaxCharges, found->CastDelay, found->RecastDelay};
        };
        // Every item is asked: the extras keep the answer.
        const auto itemByLogName = [](std::string_view name) -> uint16_t {
            const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
            for (uint32_t id = 1; g_Resources != nullptr && id <= UINT16_MAX; ++id)
                if (const IItem* item = g_Resources->GetItemById(id); item != nullptr && item->LogNameSingular[0] != nullptr &&
                    std::ranges::equal(std::string_view(item->LogNameSingular[0]), name, same))
                    return static_cast<uint16_t>(id);
            return 0;
        };
        const auto spellLevels = [](uint16_t id) {
            const ISpell* spell = g_Resources != nullptr ? g_Resources->GetSpellById(id) : nullptr;
            return spell != nullptr ? std::vector<int16_t>(std::begin(spell->LevelRequired), std::end(spell->LevelRequired)) : std::vector<int16_t>{};
        };
        IEntity* entities     = memory->GetEntity();
        const auto distanceTo = [&](uint32_t id) -> std::optional<float> {
            const uint32_t index = id & headsup::kTargetIndexBits;
            if (entities->GetRawEntity(index) == nullptr || entities->GetServerId(index) != id) return std::nullopt;
            // In 3D, as the server measures a talk: GetDistance leaves the height out.
            const float x = entities->GetLocalPositionX(index) - entities->GetLocalPositionX(m_SelfIndex);
            const float y = entities->GetLocalPositionY(index) - entities->GetLocalPositionY(m_SelfIndex);
            const float z = entities->GetLocalPositionZ(index) - entities->GetLocalPositionZ(m_SelfIndex);
            return std::sqrt(x * x + y * y + z * z);
        };
        IPlayer* player = memory->GetPlayer();
        std::vector<uint8_t> jobLevels(headsup::kJobSlots);
        for (uint32_t job = 1; job < jobLevels.size(); ++job)
            jobLevels[job] = player->GetJobLevel(job);
        // The game's menu pixels in the overlay's.
        const float acrossScale = m_MenuWidth > 0.0f ? m_Names.BackBufferWidth() / m_MenuWidth : 0.0f;
        const float downScale   = m_MenuHeight > 0.0f ? m_Names.BackBufferHeight() / m_MenuHeight : 0.0f;
        const auto gameWindows  = [&] {
            std::vector<headsup::dev::GameWindow> shown;
            for (const headsup::OpenWindow& w : headsup::WindowHook::Listed())
                if (!w.hidden)
                    shown.push_back({headsup::ShortName(w.key), static_cast<float>(w.left) * acrossScale, static_cast<float>(w.top) * downScale,
                        static_cast<float>(w.right) * acrossScale, static_cast<float>(w.bottom) * downScale, w.keyboard, w.mcd});
            if (const std::optional<headsup::BarRect> bar = g_BarOn ? m_RmlBar.HelpBarReach() : std::nullopt)
                shown.push_back({headsup::dev::kHelpBarWindow, bar->x, bar->y, bar->x + bar->width, bar->y + bar->height});
            return shown;
        };
        const auto menuLook = [&] { return headsup::MenuLookFor(MenuHostNow(), m_Settings); };
        const char* you     = entities->GetName(m_SelfIndex);
        use(headsup::dev::Host{Now(), m_Zone, KnowsSpell, command, sound, read, write, std::move(party), item, bagSize,
            facts, spellLevels, distanceTo, entities->GetRace(m_SelfIndex), player->GetMainJob(), player->GetMainJobLevel(),
            std::move(jobLevels), gameWindows, menuLook, itemByLogName, g_PointerChose, m_Rml.PointerAt(), m_RmlMenu.open, m_RmlMenu.ExtraPageOpen(),
            UnixMsOf(std::chrono::system_clock::now()), m_Settings.enabled && m_EventHides, you != nullptr ? you : ""});
    }
#endif

    // HeadsUp reads packets and lets every one reach the game, but for the answer to a check it made by itself
    // (Auto-Check), whose chat line nobody asked to read.
    bool HandleIncomingPacket(uint16_t id, uint32_t size, const uint8_t* data, uint8_t* modified, uint32_t sizeChunk,
        const uint8_t* dataChunk, bool injected, bool blocked) override
    {
        UNREFERENCED_PARAMETER(modified);
        UNREFERENCED_PARAMETER(sizeChunk);
        UNREFERENCED_PARAMETER(dataChunk);
        UNREFERENCED_PARAMETER(blocked);
        bool kept = false; // by a developer build's extras
#ifdef HEADSUP_DEV
        m_DrawDump.SawPacket(id, data, size, Now());
        if (m_Settings.enabled)
            WithDevHost([&](const headsup::dev::Host& host) { kept = headsup::dev::PacketIn(id, std::span(data, size), host); });
#endif
        if (!injected) m_Connection.Received(Now()); // an addon's injected packet never came from the server
        // data is the packet as the server sent it, before any addon blanked a message in what the game gets.
        if (id == headsup::kActionPacket)
            if (const std::optional<headsup::SentAction> sent = headsup::ParseSentAction(data, size))
            {
                m_CombatTextHook.Sent(*sent);
                if (!injected)
                {
                    m_DamageMeter.Add(Now(), sent->actor, sent->damage);
                    m_DamageMeter.Add(Now(), sent->returnedBy, sent->returned);
                }
            }
        if (!injected) TrackStatuses(id, data, size);
        if (!injected && id == headsup::kActionPacket) BonusAction(data, size);
        if (!injected && id == headsup::kActionPacket)
            if (const std::optional<headsup::ParsedAction> action = headsup::ParseAction(data, size))
                if (const std::optional<headsup::MobTreasureHunter> proc = headsup::TreasureHunterProcOf(*action))
                    m_TreasureHunters.Learned(proc->mob, proc->level);
        const headsup::PacketFollowUp next = m_GameState.Received(id, data, size);
        if (next.zonedIn)
        {
            m_Names.ForgetCamera();
            m_AutoCheck.Clear();
            m_Lookups.Zoned();
            m_PhTimers.Zoned();
            m_Chain.Reset();
            SaveDedication();
            m_DeadLevels.clear();
            m_LastDefeat.reset();
            m_TreasureHunters.Clear();
            m_Case.reset();
            m_CaseCaught.reset();
            m_CaseSound.Stop();
        }
        if (next.invited && m_Settings.enabled && m_Settings.partyNotice)
            Notify(next.invited->alliance ? headsup::NoticeKind::AllianceInvite : headsup::NoticeKind::PartyInvite,
                next.invited->name, false, Now());
        // The server keeps an invite until you answer it or leave the zone, and says nothing of either.
        if (next.inviteOver || next.zonedIn) m_Notices.EndInvite();
        if (next.caught) m_CaseCaught = CaseCaught{*next.caught, AnglerNow()};
        if (next.check) OnCheckReply(*next.check);
        if (next.guardEvent) HeardOverseer(*next.guardEvent);
        if (next.mobDied) m_LastDefeat = std::pair{*next.mobDied, Now()};
        if (next.mobDied) m_TreasureHunters.Forget(*next.mobDied);
        if (next.gained) GainedExp(*next.gained);
        if (next.skillChange && SkillTenthsAreYours())
        {
            m_SkillTenths.Heard(*next.skillChange);
            SaveSkillTenths();
        }
        if (next.mobDied && headsup::PhTimersRun(m_Settings))
            if (const auto mob = headsup::SightingOf(headsup::MobById(*next.mobDied), m_Settings.respawnTracked)) m_PhTimers.Died(Now(), *mob);
        return (next.answer && m_AutoCheck.TakeAnswer(*next.answer, Now())) || kept;
    }

    // A mob's level for its EXP: checked (a check's level has the level mod), else its data's range.
    headsup::MobExpLevel ExpLevelOf(uint32_t serverId, double now)
    {
        if (const auto dead = m_DeadLevels.find(serverId); dead != m_DeadLevels.end())
            return {dead->second.first, dead->second.first};
        if (const headsup::CheckResult* checked = m_Checks.Result(serverId, now)) return {checked->level, checked->level};
        const headsup::MobRecord* record = headsup::MobById(serverId);
        if (record == nullptr || record->maxLevel == 0) return {};
        return {record->minLevel + record->expLevelMod, record->maxLevel + record->expLevelMod};
    }

    // Your party and alliance in your zone as the server counts them for a kill of mob, from what is in view.
    headsup::ExpParty ExpPartyNow(const headsup::ActorInfo* mob)
    {
        IParty* party = m_AshitaCore->GetMemoryManager()->GetParty();
        std::array<headsup::ExpMember, headsup::kPartyMembers> members{};
        size_t count = 0;
        for (uint32_t m = 0; m < headsup::kPartyMembers; ++m)
        {
            if (party->GetMemberIsActive(m) == 0 || party->GetMemberZone(m) != m_Zone) continue;
            const headsup::ActorInfo* member = m_Tracker.FindIndex(static_cast<uint16_t>(party->GetMemberTargetIndex(m)));
            int level = party->GetMemberMainJobLevel(m);
            if (level == 0 && member != nullptr && member->jobs) level = member->jobs->mainLevel; // anonymous
            std::optional<float> fromMob;
            if (member != nullptr && mob != nullptr) fromMob = headsup::Distance(member->feet, mob->feet);
            members[count++] = headsup::ExpMember{level, fromMob};
        }
        return headsup::PartyInRange(std::span(members.data(), count));
    }

    std::array<uint16_t, headsup::kEquipSlotCount> EquippedItems() const
    {
        std::array<uint16_t, headsup::kEquipSlotCount> equipped{};
        for (uint32_t slot = 0; slot < headsup::kEquipSlotCount; ++slot) equipped[slot] = EquippedItem(slot);
        return equipped;
    }

    // The percent HeadsUp reads straight off you: your gear's and your Rhapsodies'.
    int KnownExpPercent() const
    {
        IPlayer* player       = m_AshitaCore->GetMemoryManager()->GetPlayer();
        const auto rhapsodies = std::ranges::count_if(headsup::kRhapsodyKeyItems, [&](uint16_t key) { return player->HasKeyItem(key); });
        return headsup::GearExpPercent(EquippedItems()) + headsup::kRhapsodyPercent * static_cast<int>(rhapsodies);
    }

    // The level you play at: while synced your party slot has the level first, as JobSample takes it.
    int PlayedLevel() const
    {
        IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
        IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
        const bool synced = headsup::LevelSyncInBuffs(player->GetBuffs()) && party->GetMemberMainJobLevel(0) != 0;
        return synced ? party->GetMemberMainJobLevel(0) : player->GetMainJobLevel();
    }

    int OwnLevel() const
    {
        IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
        return player->GetJobLevel(player->GetMainJob());
    }

    // What a kill of a mob gives you depends on, but its level, your chain and your bonuses.
    headsup::ExpInputs ExpInputsFor(const headsup::ActorInfo* mob, uint32_t serverId, headsup::ExpParty& party)
    {
        IPlayer* player                    = m_AshitaCore->GetMemoryManager()->GetPlayer();
        const headsup::StatusList statuses = headsup::BuffIcons(player->GetBuffs());
        headsup::ExpInputs in;
        in.level        = PlayedLevel();
        in.ownLevel     = OwnLevel();
        party           = ExpPartyNow(mob);
        in.highestLevel = std::max(party.highestLevel, in.level);
        in.members      = std::max(party.members, 1);
        const headsup::MobRecord* record = headsup::MobById(serverId);
        in.mobBonus                      = record != nullptr ? record->expBonus : 0;
        const headsup::ZoneRecord* zone  = headsup::KnownZone(m_Zone);
        in.signet = statuses.Has(headsup::kSignetEffect) && zone != nullptr && zone->region <= headsup::kJeunoRegion;
        in.cappedZone = headsup::LevelCappedZone(m_Zone) && statuses.Has(headsup::kLevelRestrictionEffect) && in.level < in.ownLevel;
        return in;
    }

    // A kill of mob's EXP for you now, at each end of its level; none while its level is unknown.
    std::optional<headsup::ExpEstimate> TargetExpNow(const headsup::ActorInfo& mob, double now)
    {
        const headsup::MobExpLevel level = ExpLevelOf(mob.serverId, now);
        if (level.low == 0) return std::nullopt;
        headsup::ExpParty party;
        headsup::ExpInputs in = ExpInputsFor(&mob, mob.serverId, party);
        if (const std::optional<headsup::ChainNow> chain = m_Chain.Now(now)) in.chain = chain->number;
        in.bonus               = m_Bonuses.Now(KnownExpPercent());
        in.mobLevel            = level.low;
        headsup::ExpInputs top = in;
        top.mobLevel           = level.high;
        return headsup::ExpEstimate{in, headsup::ExpFor(in), headsup::ExpFor(top)};
    }

    // The mob a gain is for: the one whose defeat came just before it, else your target.
    void GainedExp(const headsup::ExpGain& gain)
    {
        const double now     = Now();
        uint32_t mob         = 0;
        const bool defeated = m_LastDefeat && now - m_LastDefeat->second <= kGainFollowsDefeat;
        if (defeated)
            mob = m_LastDefeat->first;
        else if (const headsup::ActorInfo* target = m_Tracker.FindIndex(m_CursorTargets.target);
                 target != nullptr && target->kind == headsup::EntityKind::Mob)
            mob = target->serverId;
        const headsup::ActorInfo* info = nullptr;
        for (const headsup::ActorPtr actor : m_Tracker.Actors())
            if (const headsup::ActorInfo* seen = m_Tracker.Find(actor); mob != 0 && seen != nullptr && seen->serverId == mob)
                info = seen;
        const headsup::MobExpLevel level = mob != 0 ? ExpLevelOf(mob, now) : headsup::MobExpLevel{};
        headsup::ExpParty party;
        headsup::ExpInputs in = ExpInputsFor(info, mob, party);
        // The EXP before bonuses at each level the mob could be, with the multiplier the message's chain had.
        if (gain.chained) in.chain = gain.chain - 1;
        std::vector<double> before;
        for (int at = level.low; at > 0 && at <= level.high; ++at)
        {
            in.mobLevel = at;
            before.push_back(headsup::ExpFor(in).chained);
        }
        m_Bonuses.Gained(before, KnownExpPercent(), gain.points, defeated && party.allSeen);
        m_Chain.Gained(now, gain, level, party.highestLevel);
        m_DeadLevels.erase(mob);
    }

    // An action that changes your EXP bonuses: a ring used, a Corsair's Roll on you, a bust.
    void BonusAction(const uint8_t* data, uint32_t size)
    {
        IParty* party      = m_AshitaCore->GetMemoryManager()->GetParty();
        const uint32_t you = party->GetMemberServerId(0);
        const std::optional<headsup::BonusAction> action = headsup::ParseBonusAction(data, size, you);
        if (!action) return;
        const int yourLevel = PlayedLevel();
        // The Corsair's level counts as their main job's when it is COR, else as their subjob's.
        int corLevel = yourLevel;
        for (uint32_t m = 0; m < headsup::kPartyMembers; ++m)
            if (party->GetMemberIsActive(m) != 0 && party->GetMemberServerId(m) == action->actor)
                corLevel = party->GetMemberMainJob(m) == kCorsairJob ? party->GetMemberMainJobLevel(m) : party->GetMemberSubJobLevel(m);
        const int phantom = headsup::PhantomRollOf(EquippedItems());
        switch (action->kind)
        {
        case headsup::BonusAction::Kind::ItemUsed: m_Bonuses.ItemUsed(action->item); break;
        case headsup::BonusAction::Kind::Rolled: m_Bonuses.Rolled(action->total, action->actor == you, phantom, corLevel, yourLevel); break;
        case headsup::BonusAction::Kind::Bust: m_Bonuses.Bust(phantom, corLevel, yourLevel); break;
        case headsup::BonusAction::Kind::RollLost: m_Bonuses.RollLost(); break;
        }
    }

    // Each frame in game: what is on you. Once a character is loaded, a Dedication on them takes their saved cap if the
    // save still holds; the save follows every change but its clock.
    void UpdateBonuses()
    {
        IPlayer* player          = m_AshitaCore->GetMemoryManager()->GetPlayer();
        const uint32_t character = m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberServerId(0);
        if (character != m_BonusesOf)
        {
            m_Bonuses.Reset();
            m_BonusesOf        = character;
            m_DedicationLoaded = false;
            m_DedicationSaved.reset();
        }
        if (character == 0 || m_GameState.Loading() || player->GetIsZoning() != 0) return; // your buffs may be partway sent
        const std::vector<headsup::ActiveStatus> statuses = headsup::ActiveStatuses(player->GetBuffs(),
            player->GetStatusIcons(), player->GetStatusTimers(), UnixMsOf(std::chrono::system_clock::now()));
        m_Bonuses.Seen(statuses, OwnLevel() - PlayedLevel());
        if (!std::exchange(m_DedicationLoaded, true))
        {
            headsup::DedicationFile file = headsup::DedicationFileFrom(ReadText(DedicationPath()));
            const auto on   = std::ranges::find(statuses, headsup::kDedicationEffect, &headsup::ActiveStatus::id);
            const auto line = file.find(character);
            if (on != statuses.end() && on->secondsLeft && line != file.end() && !m_Bonuses.Dedication() &&
                headsup::SaveHolds(line->second, *on->secondsLeft))
                m_Bonuses.Restore(line->second);
            m_DedicationSaved = m_Bonuses.Dedication();
            if (on == statuses.end() && line != file.end()) SaveDedication();
            return;
        }
        const std::optional<headsup::DedicationSave> now = m_Bonuses.Dedication();
        const auto key = [](const std::optional<headsup::DedicationSave>& s) {
            return s ? std::optional(std::pair{s->item, s->left}) : std::nullopt;
        };
        if (key(now) != key(m_DedicationSaved)) SaveDedication();
    }

    // Writes this character's line of dedication.txt as the Dedication now is, with its seconds last seen.
    void SaveDedication()
    {
        if (m_BonusesOf == 0 || !m_DedicationLoaded) return;
        headsup::DedicationFile file = headsup::DedicationFileFrom(ReadText(DedicationPath()));
        m_DedicationSaved            = m_Bonuses.Dedication();
        if (m_DedicationSaved)
            file[m_BonusesOf] = *m_DedicationSaved;
        else
            file.erase(m_BonusesOf);
        if (!WriteText(DedicationPath(), headsup::DedicationFileText(file))) Note("could not save Dedication to " + DedicationPath() + ".");
    }

    // Each frame in game while the skills in memory are yours: a character's saved tenths the first time, then the
    // levels and caps the memory holds, which a zone-in or a login may have changed with no message.
    void UpdateSkillTenths()
    {
        IPlayer* player          = m_AshitaCore->GetMemoryManager()->GetPlayer();
        const uint32_t character = m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberServerId(0);
        if (!headsup::PartyReadsYou(character, m_GameState.Player()) || m_GameState.Loading() || !m_GameState.SkillsSent() ||
            player->GetIsZoning() != 0)
            return;
        const std::optional<headsup::SkillReading> skills = SkillsInMemory();
        if (!skills) return;
        m_SkillTenths.For(character, [&] { return headsup::SkillTenthsFileFrom(ReadText(CraftSkillsPath())); });
        headsup::Crafts crafts{};
        for (size_t c = 0; c < crafts.size(); ++c)
            crafts[c] = headsup::CraftSkillOf(skills->crafts[c]);
        m_SkillTenths.Seen(crafts);
    }

    // The tracker is the character's in game, read once their skills in memory were theirs. It is kept through a logout
    // and through a zone change, where the login status reads 1 for seconds with your id unchanged.
    bool SkillTenthsAreYours()
    {
        const uint32_t character = m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberServerId(0);
        return headsup::PartyReadsYou(character, m_GameState.Player()) && m_SkillTenths.Of() == character;
    }

    // Writes this character's line of craft_skills.txt as the tenths now are.
    void SaveSkillTenths()
    {
        headsup::SkillTenthsFile file = headsup::SkillTenthsFileFrom(ReadText(CraftSkillsPath()));
        file[m_SkillTenths.Of()]      = m_SkillTenths.Tenths();
        if (!WriteText(CraftSkillsPath(), headsup::SkillTenthsFileText(file)))
            Note("could not save craft skills to " + CraftSkillsPath() + ".");
    }

    // Your combat and craft skill words as the game keeps them.
    std::optional<headsup::SkillReading> SkillsInMemory()
    {
        const Ashita::FFXI::player_t* raw = m_AshitaCore->GetMemoryManager()->GetPlayer()->GetRawStructure();
        if (raw == nullptr) return std::nullopt;
        headsup::SkillReading skills;
        static_assert(sizeof(raw->CombatSkills) == sizeof(skills.combat));
        static_assert(sizeof(raw->CraftSkills) == sizeof(skills.crafts));
        std::memcpy(skills.combat.data(), &raw->CombatSkills, sizeof(skills.combat));
        std::memcpy(skills.crafts.data(), &raw->CraftSkills, sizeof(skills.crafts));
        return skills;
    }

    void TrackStatuses(uint16_t id, const uint8_t* data, uint32_t size)
    {
        const double now = Now();
        if (id == headsup::kActionPacket)
            if (const std::optional<headsup::ActionStatuses> action = headsup::ParseActionStatuses(data, size))
            {
                if (action->finished) m_StatusTrack.Acted(action->actor);
                for (const headsup::StatusChange& change : action->changes)
                    m_StatusTrack.Apply(change, now);
            }
        if (id == headsup::kCheckReplyPacket)
            if (const std::optional<headsup::StatusChange> change = headsup::ParseStatusMessage(data, size))
                m_StatusTrack.Apply(*change, now);
    }

    // The statuses a player's or mob's plate can show: yours and your party's as the game keeps them, anyone else's
    // as the packets told.
    headsup::StatusList StatusesOf(IParty* party, IPlayer* player, uint32_t serverId, bool self, double now) const
    {
        if (self) return headsup::BuffIcons(player->GetBuffs());
        for (uint32_t member = 0; member < kPartyIconMembers; ++member)
            if (party->GetStatusIconsServerId(member) == serverId)
                return headsup::PartyIcons(party->GetStatusIcons(member), party->GetStatusIconsBitMask(member));
        return m_StatusTrack.Statuses(serverId, now);
    }

    // HeadsUp never changes or blocks the game's packets: every one still goes to the server.
    bool HandleOutgoingPacket(uint16_t id, uint32_t size, const uint8_t* data, uint8_t* modified, uint32_t sizeChunk,
        const uint8_t* dataChunk, bool injected, bool blocked) override
    {
        UNREFERENCED_PARAMETER(modified);
        UNREFERENCED_PARAMETER(sizeChunk);
        UNREFERENCED_PARAMETER(dataChunk);
        if (const std::optional<uint32_t> target = headsup::PlayersCheck(id, data, size, injected, blocked))
            m_AutoCheck.PlayerAsked(*target, Now());
        if (id == headsup::kInviteAnswerPacket) m_Notices.EndInvite(); // answered, from the notification or the game
        return false;
    }

    void Direct3DPresent(const RECT* source, const RECT* dest, HWND window, const RGNDATA* dirty) override
    {
        UNREFERENCED_PARAMETER(source);
        UNREFERENCED_PARAMETER(dest);
        UNREFERENCED_PARAMETER(window);
        UNREFERENCED_PARAMETER(dirty);
        const headsup::CNumbers numbers;
        MeasureFrame();
        RunCommands();
#ifdef HEADSUP_DEV
        if (m_DrawDump.NextFrame(Now(), m_Names, m_NameHook, m_Tracker, m_Nameplates)) WriteDrawDump();
        if (headsup::NameDumpReady()) WriteNameDump();
        if (headsup::StackDumpReady()) WriteStackDump();
        if (const std::string done = headsup::PopupLogFrame(Now(), m_CombatTextHook.Popups()); !done.empty()) Print(done);
        m_PointerWatch.Frame(m_AshitaCore, Now());
        if (!m_Played.empty())
        {
            const PlayedInput step = m_Played.front();
            m_Played.pop_front();
            if (step.key)
                OnKeyboard(step.wParam, step.lParam, false);
            else
                OnMouse(step.message, step.wParam, step.lParam, false);
        }
#endif
        StartHooks();
        m_ModelHook.NewFrame();
        m_PopupRun = headsup::PopupRunOf(m_Settings, m_CombatPopups.Failed(), m_WindowTypeReader.DamagePopupsShown());
        m_CombatTextHook.NewFrame(Now(), !m_HeldPopups.Shown().empty() || PopupPreviewOn());
        m_CombatTextHook.SetLife(m_Settings.combatPopupDuration + m_Settings.combatPopupFade);
        m_CombatTextHook.SetRightAway(m_Settings.combatPopupRightAway);
        m_CombatTextHook.SetPlacements(m_PopupRun.filter ? headsup::PopupPlacementsOf(m_Settings) : headsup::PopupPlacements{});
        m_PopupsDrawn = false;
        m_CombatTextHook.Take(m_PopupRun.take);
        {
            IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
            IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
            std::array<uint32_t, 2 * headsup::kPartyMembers> members{};
            size_t count = 0;
            for (uint32_t m = 0; m < headsup::kPartyMembers; ++m)
            {
                const uint32_t index = party->GetMemberIsActive(m) != 0 ? party->GetMemberTargetIndex(m) : 0;
                if (index == 0) continue;
                members[count++] = index;
                if (const uint32_t pet = entity->GetPetTargetIndex(index); pet != 0) members[count++] = pet;
            }
            m_CombatTextHook.SetYou(m_SelfIndex, entity->GetPetTargetIndex(m_SelfIndex), std::span(members.data(), count));
        }
        m_CombatTextHook.SetFilter(m_PopupRun.filter ? m_Settings.combatPopupFilter : headsup::PopupFilter{});
        m_CombatTextHook.SetStatuses(m_PopupRun.statuses, m_PartyIds);
        PopTestSamples(Now());
        if (const std::string failure = m_CombatPopups.TakeFailure(); !failure.empty())
            Print("combat popups are off until HeadsUp reloads, and the game's are back: " + failure + ".");
        m_Outline.NewFrame();
        m_Names.NewFrame();
        if (m_Outline.TakeStencilWarning())
            Print("a mob could not be outlined: the game's depth buffer has no stencil bits.");
        // A frame whose nameplates were not drawn keeps none of the last layout.
        if (!m_PlatesPlaced) m_Nameplates.Clear();
        m_PlatesPlaced = false;
        if (!headsup::NameplatesOn(m_Settings)) m_Nameplates.ReleasePlates();
        if (const std::string failure = m_Nameplates.TakeNameFailure(); !failure.empty())
            Print("nameplates are off until HeadsUp reloads, and the game's names are back: " + failure + ".");
        if (const std::string failure = m_Nameplates.TakeIconFailure(); !failure.empty())
            Print("icons are off until HeadsUp reloads, and the game's are back: " + failure + ".");
        if (m_DebugPending)
        {
            m_DebugPending = false;
            WriteDebugReport();
        }
        CaptureFrame();
        const bool drewInScene = m_DrewInScene;
        m_DrewInScene          = false;
        const double now       = Now();
        UpdateCursorTargets();
        UpdateTracker(now);
        g_GameWindow = m_AshitaCore->GetProperties()->GetFinalFantasyHwnd();
        if (m_ShotKey.Pressed(static_cast<uint8_t>(m_Settings.screenshotKey), ShotKeyDown())) SetScreenshot(!m_Screenshot);
        const uint8_t loginStatus = m_AshitaCore->GetMemoryManager()->GetPlayer()->GetLoginStatus();
        // A popup left open at logout would come back with the next character.
        if (loginStatus != headsup::kLoginInGame) m_BarInput.Reset();
        if (loginStatus != headsup::kLoginInGame)
        {
            m_FriendWatch.Forget();
            m_Notices.EndInvite();
            m_GameState.LoggedIn(); // the currencies are asked for again once in the game
            m_Chain.LoggedOut();
            m_Exp.Update(now, {}, 0); // the panel is off while a zone loads, and the rate must outlive that
            SaveDedication();
            m_BonusesOf     = 0;
        }
        else
        {
            UpdateBonuses();
            UpdateSkillTenths();
        }
        const bool mapShown = headsup::MapShown(m_OpenWindows);
        m_UiHidden          = m_Screenshot || m_Player.inEvent || mapShown;
        m_EventHides        = m_Player.inEvent && !m_Screenshot && !mapShown;
        StartRml();
        g_BarOn     = headsup::BarRuns(m_Settings, loginStatus) && m_Rml.Running();
        g_BarHidden = m_UiHidden || (m_Settings.hidePanelChatExpanded && headsup::ChatExpanded(m_OpenWindows));
        // Opening Region Info asks the server for the conquest standings; HeadsUp asks the same once per zone-in, and
        // again while the Zone or World Info popup shows them.
        const auto opened = [&](headsup::BarWidget w) { return headsup::PopupShows(m_Settings, m_BarInput.Shown(), w); };
        if (m_GameState.ConquestRequestDue(now,
                g_BarOn &&
                    headsup::StandingsShown(m_Settings, m_BarInput.Shown()) &&
                    m_AshitaCore->GetMemoryManager()->GetPlayer()->GetIsZoning() == 0,
                opened(headsup::BarWidget::Zone) || opened(headsup::BarWidget::World)))
        {
            auto request = headsup::kConquestRequest; // Ashita takes the bytes as non-const
            m_AshitaCore->GetPacketManager()->AddOutgoingPacket(headsup::kConquestRequestPacket,
                static_cast<uint32_t>(request.size()), request.data());
            m_GameState.ConquestRequested(now);
        }
        // Opening the Currencies menu asks for them; HeadsUp asks the same once after a login, and the conquest packet
        // keeps your conquest points and Imperial Standing current.
        if (m_GameState.CurrencyRequestDue(now,
                g_BarOn && (headsup::WidgetShown(m_Settings, headsup::BarWidget::Currency) || opened(headsup::BarWidget::Currency)) &&
                    m_AshitaCore->GetMemoryManager()->GetPlayer()->GetIsZoning() == 0))
        {
            auto first = headsup::kCurrencies1RequestBytes, second = headsup::kCurrencies2RequestBytes;
            m_AshitaCore->GetPacketManager()->AddOutgoingPacket(headsup::kCurrencies1Request,
                static_cast<uint32_t>(first.size()), first.data());
            m_AshitaCore->GetPacketManager()->AddOutgoingPacket(headsup::kCurrencies2Request,
                static_cast<uint32_t>(second.size()), second.data());
            m_GameState.CurrencyRequested(now);
        }
        if (RECT client{}; g_GameWindow != nullptr && GetClientRect(g_GameWindow, &client) && client.right > 0 &&
                           client.bottom > 0)
        {
            if (m_MenuWidth > 0.0f && m_MenuHeight > 0.0f)
            {
                g_MenuScaleX = m_MenuWidth / static_cast<float>(client.right);
                g_MenuScaleY = m_MenuHeight / static_cast<float>(client.bottom);
            }
            if (g_Gui != nullptr)
                m_PointerFix.ImGuiSize(g_Gui->GetIO().DisplaySize.x, g_Gui->GetIO().DisplaySize.y, client.right, client.bottom);
            // RmlUi's windows read the mouse through this scale too, with the panel off and before you are in game.
            if (m_Names.BackBufferWidth() > 0.0f && m_Names.BackBufferHeight() > 0.0f)
            {
                g_BarScaleX = m_Names.BackBufferWidth() / static_cast<float>(client.right);
                g_BarScaleY = m_Names.BackBufferHeight() / static_cast<float>(client.bottom);
            }
            if (g_BarOn)
            {
                // No message says the pointer left the client area, and in windowed modes the game never moves Windows'.
                // A Windows tester's borderless window got no mouse moves in its top 18 px while no game menu was open,
                // so a move of Windows' pointer that no message gave counts as one. Linkpearl's moves are messages alone.
                // A drag goes by Windows' pointer and its button as they are: the moves may not come, or may say the
                // button is up while it is held, once the bar kept its press from the game.
                POINT screen{}, pointer{};
                if (GetCursorPos(&screen) && (pointer = screen, ScreenToClient(g_GameWindow, &pointer)))
                {
                    if (m_BarInput.Dragging())
                    {
#ifdef HEADSUP_DEV
                        // /hu play's drag is messages alone, with no button held. GetAsyncKeyState reads the physical
                        // buttons, so with them swapped the left one is VK_RBUTTON.
                        if (m_Played.empty())
#endif
                            m_BarClicks.Held(static_cast<float>(pointer.x) * g_BarScaleX, static_cast<float>(pointer.y) * g_BarScaleY,
                                KeyDown(GetSystemMetrics(SM_SWAPBUTTON) != 0 ? VK_RBUTTON : VK_LBUTTON));
                    }
                    else if (!PtInRect(&client, pointer))
                        m_BarInput.Leave();
                    else if ((pointer.x != m_LastPointer.x || pointer.y != m_LastPointer.y) &&
                             (pointer.x != g_LastMove.x || pointer.y != g_LastMove.y) && WindowFromPoint(screen) == g_GameWindow)
                    {
                        const WPARAM buttons = (GetKeyState(VK_LBUTTON) < 0 ? MK_LBUTTON : 0) | (GetKeyState(VK_RBUTTON) < 0 ? MK_RBUTTON : 0);
                        KeepMouse(WM_MOUSEMOVE, buttons, MAKELPARAM(pointer.x, pointer.y), false);
                    }
                    m_LastPointer = pointer;
                }
            }
        }
        // A pinned pop-out dragged somewhere stays there, kept by its edges nearest the screen's sides. Kept before the
        // bar updates, or the frame the drag ends draws it at its old spot.
        if (const auto moved = m_BarInput.TakeMoved())
        {
            m_Settings.Widget(moved->first).popupSpot = headsup::SpotOf(moved->second,
                static_cast<float>(m_Names.BackBufferWidth()), static_cast<float>(m_Names.BackBufferHeight()));
            m_SettingsChangedAt = now;
        }
        if (const auto picked = m_BarInput.TakePicked();
            picked && picked->first == headsup::kGuildsCard && picked->second != m_Settings.guildTab)
        {
            m_Settings.guildTab = picked->second;
            m_SettingsChangedAt = now;
        }
        UpdateSkin();
        m_RmlBar.settingsRoom = m_RmlMenu.RoomFor(SettingsShownNow(), m_Settings);
        // Off, the bar is given nothing to show, and releases what it made.
        headsup::KeepArm(m_PartyArm, headsup::CardShows(m_Settings, m_BarInput.Shown(), headsup::CardKind::PartyControls));
        if (m_Rml.Running())
            m_RmlBar.Update(m_Rml, g_BarOn ? BarStateNow(now) : headsup::BarState{}, m_Settings, SkinNow(),
                m_Names.BackBufferWidth(), m_Names.BackBufferHeight(), m_BarInput, g_BarHidden);
        for (const std::string& press : m_BarInput.TakePresses())
            if (press == headsup::kOpenSettingsPress)
                m_RmlMenu.OpenPage(kTopPanelPage, kWidgetLayoutCard);
            else if (const std::optional<headsup::PanelWidget> next = headsup::ApplyWidgetPress(m_Settings, press))
            {
                m_SettingsChangedAt = now;
                m_BarInput.ShowSettings(headsup::Placed(m_Settings.barSections, *next)
                                            ? std::optional(headsup::Panel(m_Settings).group[headsup::SlotOf(*next)])
                                            : std::nullopt);
            }
            else if (press == headsup::kOpenUpdatePress)
                ShellExecuteW(nullptr, L"open", headsup::kReleasePage, nullptr, nullptr, SW_SHOWNORMAL);
            else if (headsup::PartyCommand(press) != nullptr)
            {
                if (const char* line = headsup::TakePartyPress(m_PartyArm, press, now))
                    m_AshitaCore->GetChatManager()->QueueCommand(static_cast<int32_t>(Ashita::CommandMode::Typed), line);
            }
            else if (headsup::ApplyPopupPress(m_Settings, press, NationNow()))
                m_SettingsChangedAt = now;
        const std::optional<headsup::SkinFrame> skinFrame =
            headsup::UsesGameArt(m_Settings) && SkinNow() != nullptr
                ? std::optional(headsup::FrameAsSet(m_Settings, SkinNow()->frame))
                : std::nullopt;
        if (const bool fishing = m_Settings.enabled && m_Settings.fishStamina == headsup::FishBarShown::HeadsUp; m_Rml.Running() &&
            m_FishBar.Update(m_Rml.Overlay(), headsup::PaletteFor(m_Settings, SkinNow()), skinFrame, m_Settings,
                fishing ? FishBarNow() : std::nullopt))
            m_SettingsChangedAt = now;
        const auto noticeFrame = static_cast<float>(std::max(0.0, now - m_NoticesAt));
        // The Notifications page shows a test notification of each kind, which drag without Shift.
        const bool noticesPage = m_RmlMenu.NoticesPageOpen();
        const std::vector<headsup::ShownNotice> shown = headsup::NoticesToShow(m_Notices.Shown(noticeFrame, m_NoticeHeld,
            static_cast<float>(m_Settings.noticeSeconds), m_Settings.noticeFade, m_Settings.noticeMost,
            m_Settings.partyNoticeButtons), m_Settings, noticesPage);
        if (m_Rml.Running())
        {
            const headsup::NoticeFrame frame{KeyDown(VK_SHIFT) || noticesPage, g_BarOn ? m_RmlBar.PanelNow() : headsup::BarRect{},
                noticeFrame, PointerOverGame() ? m_Rml.PointerAt() : std::nullopt,
                skinFrame,
                headsup::PanelFontsOf(m_Settings, headsup::PaletteFor(m_Settings, SkinNow()).shape,
                    [&](const std::string& font) { return m_Rml.EnsureFont(font); })};
            const headsup::NoticeTook took =
                m_NoticeBox.Update(m_Rml.Overlay(), headsup::PaletteFor(m_Settings, SkinNow()), m_Settings, shown, frame);
            if (took.moved) m_SettingsChangedAt = now;
            m_NoticeHeld = took.hovered;
            if (took.press && m_Notices.Close(took.press->id))
                m_AshitaCore->GetChatManager()->QueueCommand(static_cast<int32_t>(Ashita::CommandMode::Typed),
                    took.press->accept ? kJoinCommand : kDeclineCommand);
#ifdef HEADSUP_DEV
            WithDevHost([&](const headsup::dev::Host& host) {
                headsup::dev::Frame(m_Rml.Overlay(), headsup::PaletteFor(m_Settings, SkinNow()), m_Settings, frame,
                    m_Settings.enabled && !m_UiHidden && loginStatus == headsup::kLoginInGame, host);
            });
#endif
        }
        m_NoticesAt = now;
        if (const std::optional<CaseCaught> caught = std::exchange(m_CaseCaught, std::nullopt)) StartCase(caught->item, caught->angler);
        if (m_Case && (now - m_Case->started >= m_Case->length || !m_Settings.enabled || !m_Settings.fishCase)) m_Case.reset();
        if (!m_Case) m_CaseSound.Stop();
        if (!m_RmlMenu.open) m_CaseMoving = false;
        if (m_Rml.Running() &&
            m_CaseBoxes.Update(m_Rml.Overlay(), headsup::PaletteFor(m_Settings, SkinNow()), m_Settings, m_CaseMoving && !m_Case))
            m_SettingsChangedAt = now;
        if (!Logging()) CloseNotes();
        m_ArrowHook.Hide(m_Settings.enabled && m_Settings.cursorStyle != headsup::CursorStyle::Vanilla);
        LoadCursorFile();
        LightGamePearl();
        m_SceneCopied      = false;
        m_LoneCursorsDrawn = false;
        const std::optional<headsup::HelpBand> band = UpdateWindows(now, mapShown);
        m_PointerFix.Enable(m_Settings.enabled && m_Settings.fixPointer);
        static const std::vector<uint8_t> kNoKeys;
        m_PointerFix.KeepPointerFor(m_Settings.enabled ? m_Settings.keepPointerKeys : kNoKeys);
        g_SyncClicks = m_Settings.enabled && m_Settings.fixPointer;
        UpdateGameWindows(now);
        UpdateMenu(now, drewInScene, band);
        if (m_Settings.autoSave && headsup::SaveDue(m_SettingsChangedAt, now, m_RmlMenu.open)) SaveSettings();
        UpdatePointer();
        LockCursor(m_Settings.enabled && m_Settings.lockCursor);
        // The inbox first: it forgets the keys let go unseen each frame, with a window open or not.
        HoldGameKeys(g_MenuInbox.HoldsKeys() || m_Rml.HoldsKeys() ||
                     headsup::WindowsHoldKeyboard(m_GameWindows.AnyOpen(), g_MenuInbox.chatOpen));
        // Mobs behind the camera are no sign: only those whose names the game drew this frame, which NewFrame forgets.
        const bool outlinesWanted = !Unseen() && std::ranges::any_of(m_Tracker.Actors(), [&](headsup::ActorPtr actor) {
            const headsup::ActorInfo* info = m_Tracker.Find(actor);
            return info->outline && m_NameHook.Drawn(info->index) != nullptr;
        });
        // XIris draws the outlines itself.
        if (m_XIrisOutlines == nullptr && m_NoOutlineWatch.Seen(now, outlinesWanted, m_Outline.MeshesLastFrame()))
            Print("outlines can't be drawn here: mobs should have one, but none has been drawn for " +
                  std::to_string(headsup::kNoOutlineSeconds) +
                  " seconds. Please type /hu debug (or use Generate Report under Debug Mode) and send us the file it writes.");
        m_NameHook.NewFrame(NameOwners());
        DrawPanel();
        // Last: the screenshot plugin reads the picture after this Present, so the panel must still see the
        // captured frame as one, and the panel's own scene must not be taken for the next frame's.
        m_Shot.EndFrame();
        SendXIrisOutlines();
    }

    // The panel draws in Present, so it stands where the host puts the plugins against ImGui: under it, as Ashita
    // has them, or over it for a plugin Signet's /overimgui puts there.
    void DrawPanel()
    {
        if (!g_BarOn || g_BarHidden || m_Shot.Hiding() || m_Device == nullptr || FAILED(m_Device->BeginScene())) return;
        if (!WithQuadStates([&] { DrawBar(); })) BarNotDrawn();
        m_Device->EndScene();
    }

    // The window hook: what to hide, place and shift of the game's windows, and which are open. The help bar's band.
    std::optional<headsup::HelpBand> UpdateWindows(double now, bool mapShown)
    {
        // The game's help bar is the only help left while an event or the map hides HeadsUp's bar; a screenshot wants
        // neither.
        const bool helpGone = m_Settings.hideHelpBar && (m_Screenshot || !(m_Player.inEvent || mapShown));
        const bool panel = headsup::BarOn(m_Settings);
        const headsup::HiddenWindows hidden{.helpBar = panel && helpGone, .netstat = panel && m_Settings.hideNetstat};
        const std::optional<headsup::HelpBand> band = HelpBandNow();
        std::vector<std::string> extraHidden;
#ifdef HEADSUP_DEV
        if (m_Settings.enabled) extraHidden = headsup::dev::HiddenWindows();
#endif
        const auto mode         = static_cast<size_t>(headsup::WindowHelpMode(m_Settings));
        const bool movesWindows = (band && (band->bottom != 0 || band->fromBottom != 0) && headsup::ShiftsWindows(m_Settings)) ||
                                  !m_Settings.pinnedWindows.empty() || m_Settings.moveGameHelp ||
                                  !m_Settings.hiddenWindows.empty() || !extraHidden.empty();
        const bool fishBarHidden =
            m_Settings.enabled && m_Settings.fishStamina != headsup::FishBarShown::Vanilla && FishNow().has_value();
        // The panel also needs the hook to know when the game's map covers it.
        if ((hidden.Any() || movesWindows || g_BarOn || fishBarHidden) && !std::exchange(m_WindowHookTried, true))
        {
            if (const std::string failure = m_WindowHook.Start(); !failure.empty())
                Print("could not hide or move the game's windows: " + failure + ".");
            if (const std::string failure = m_WindowHook.TakeMoveProblem(); !failure.empty())
                Note("the game's windows stay under the help bar: " + failure + ".");
            if (const std::string failure = m_WindowHook.TakeCompassProblem(); !failure.empty())
                Note("the Compass row cannot hide the compass: " + failure + ".");
        }
        m_WindowHook.Hide(hidden);
        m_WindowHook.HideFishBar(fishBarHidden);
        m_WindowHook.NewFrame();
        m_WindowHook.Place(band ? std::optional<headsup::WindowPlacing>(headsup::WindowPlacing{
                                      .band         = *band,
                                      .placedUnder  = m_Settings.placedUnder[mode],
                                      .shift        = headsup::ShiftsWindows(m_Settings),
                                      .moveGameHelp = m_Settings.moveGameHelp && !m_Settings.hideHelpBar &&
                                                      m_Settings.barPosition == headsup::BarPosition::Top})
                                : std::nullopt);
        if (m_Settings.hiddenWindows != m_HiddenWindows || extraHidden != m_ExtraHidden)
        {
            m_HiddenWindows = m_Settings.hiddenWindows;
            m_ExtraHidden   = std::move(extraHidden);
            m_WindowHook.HideWindows(m_HiddenWindows, m_ExtraHidden);
        }
        if (m_Settings.viewShifts[mode] != m_PlacedShifts)
        {
            m_PlacedShifts = m_Settings.viewShifts[mode];
            m_WindowHook.Shift(m_PlacedShifts);
        }
        if (m_Settings.pinnedWindows != m_PlacedPins)
        {
            m_PlacedPins = m_Settings.pinnedWindows;
            m_WindowHook.Pin(m_PlacedPins);
        }
        if (m_WindowHook.SeenCount() != m_SeenWindows.size()) m_SeenWindows = m_WindowHook.SeenWindows();
        m_OpenWindows = m_WindowHook.TakeOpen();
        if (const std::vector<std::string>& open = m_OpenWindows; m_WindowLog && open != m_LastOpen)
        {
            if (FILE* log = std::fopen(m_WindowLog->c_str(), "a"))
            {
                std::fprintf(log, "%.1f", now);
                for (const std::string& name : open)
                    std::fprintf(log, " %s", name.c_str());
                std::fputc('\n', log);
                std::fclose(log);
            }
            m_LastOpen = open;
        }
        return band;
    }

    // HeadsUp's game windows: the input Ashita handed over since the last frame, then what their buttons asked for. A
    // cog opens the settings window over them, or closes it when it is open, and a window dragged is saved where it was
    // let go.
    void UpdateGameWindows(double now)
    {
        std::vector<headsup::MenuEvent> events;
        {
            const std::lock_guard hold(g_MenuInbox.lock);
            events.swap(g_MenuInbox.events);
        }
        if (!m_Rml.Running()) return;
        bool asked = false, wanted = false; // the test menu, and the extras' windows
#ifdef HEADSUP_DEV
        asked  = std::exchange(m_TestMenuAsked, false);
        wanted = headsup::dev::WantsWindows();
#endif
        if (m_GameWindows.AnyOpen() || asked || wanted)
            m_GameWindows.Update(m_Rml.Overlay(), headsup::MenuLookFor(MenuHostNow(), m_Settings), m_Settings.menuPlaces);
#ifdef HEADSUP_DEV
        if (asked) headsup::ToggleTestMenu(m_GameWindows);
#endif
        for (const headsup::MenuEvent& event : events)
        {
            const headsup::MenuAction action = m_MenuInput.Feed(event, now, m_GameWindows.Repeat());
            m_GameWindows.Act(action);
#ifdef HEADSUP_DEV
            headsup::TestMenuInput(m_GameWindows, event, action);
#endif
        }
        for (headsup::MenuAction action = m_MenuInput.Due(now, m_GameWindows.Repeat()); action != headsup::MenuAction::None;
             action = m_MenuInput.Due(now, m_GameWindows.Repeat()))
            m_GameWindows.Act(action, true);
        [[maybe_unused]] const std::vector<std::string> presses = m_GameWindows.TakePressed();
#ifdef HEADSUP_DEV
        for (const std::string& press : presses)
            headsup::TestMenuPressed(m_GameWindows, press);
        WithDevHost([&](const headsup::dev::Host& host) { headsup::dev::Windows(m_GameWindows, presses, host); });
#endif
        if (const auto page = m_GameWindows.TakeSettingsAsked(); page && m_RmlMenu.open)
            m_RmlMenu.open = false;
        else if (page && !m_RmlMenu.OpenPage(page->first, page->second))
            Print("a game window's cog has no settings page: " + page->first + ".");
        for (headsup::WindowPlace& moved : m_GameWindows.TakeMoved())
        {
            std::erase_if(m_Settings.menuPlaces, [&](const headsup::WindowPlace& place) { return place.name == moved.name; });
            m_Settings.menuPlaces.push_back(std::move(moved));
            m_SettingsChangedAt = now;
        }
        const bool open = m_GameWindows.AnyOpen();
        if (!open) m_MenuInput.Reset();
        g_MenuInbox.typing   = m_GameWindows.Typing();
        g_MenuInbox.chatOpen = m_AshitaCore->GetChatManager()->IsInputOpen() != 0;
        const std::lock_guard hold(g_MenuInbox.lock);
        g_MenuInbox.open = open;
    }

    // The settings window, and what it hands back: saves, reverts, profile and theme picks.
    void UpdateMenu(double now, bool drewInScene, const std::optional<headsup::HelpBand>& band)
    {
        if (!m_Rml.Running()) return;
        const headsup::NameStats names = m_NameHook.Stats();
        if (m_RmlMenu.open) m_WindowPlaces = m_WindowHook.Places();
        headsup::MenuReadings readings{
            .outlinedMobs     = m_Tracker.OutlinedCount(),
            .meshes           = m_Outline.MeshesLastFrame(),
            .nameplates       = static_cast<uint32_t>(m_Nameplates.LastShown().size()),
            .frameMs          = m_FrameMs,
            .lastSaveMs       = m_LastSaveMs,
            .lastSaveKeys     = m_LastSaveKeys,
            .stencilAvailable = m_Outline.StencilAvailable(),
            .drewInScene      = drewInScene,
            .hooked           = m_NameHook.Running(),
            .names            = names.names,
            .replaced         = names.replaced,
            .hidden           = names.hidden,
            .level            = m_Player.level,
            .sitting          = m_Player.sitting,
            .windowsBand      = m_WindowHook.WindowsBand(),
            .barBand          = band.value_or(headsup::HelpBand{}).topBar,
            .menuRight        = static_cast<int>(m_MenuWidth),
            .menuBottom       = static_cast<int>(m_MenuHeight),
            .nation           = NationNow(),
            .screenWidth      = m_Rml.Overlay() != nullptr ? m_Rml.Overlay()->GetDimensions().x : 0,
            .screenHeight     = m_Rml.Overlay() != nullptr ? m_Rml.Overlay()->GetDimensions().y : 0,
            .seenWindows      = &m_SeenWindows,
            .windowPlaces     = &m_WindowPlaces,
            .cursorFiles      = &m_CursorFiles,
            .themeFiles       = &m_ThemeFiles,
            .skin             = SkinNow(),
            .profiles         = &m_ProfileNames,
            .profile          = &m_Profile,
            .unsaved          = m_SettingsChangedAt.has_value(),
#ifdef HEADSUP_DEV
            .watching         = m_DrawDump.Watching(),
#else
            .watching         = std::nullopt,
#endif
            .lastReport       = &m_LastReport,
            .logFile          = &m_NoteFileName,
#ifdef HEADSUP_DEV
            .exportable       = true,
#endif
            .friends          = &m_FriendEntries,
            .included         = &Included(),
            .noticeBounds     = m_NoticeBox.Bounds(),
            .settingsOf       = SettingsShownNow(),
            .partMarks        = {},
            .localZone        = LocalZoneNow(),
            .today            = TodayNow(),
            .itemName         = ItemName,
#ifdef HEADSUP_DEV
            .extraPage        = [this](const std::string& key, headsup::Form& form) {
                WithDevHost([&](const headsup::dev::Host& host) { headsup::dev::DrawSettings(key, form, host); });
            },
            .extraSwitch      = [this](const std::string& key, headsup::Form& form) {
                WithDevHost([&](const headsup::dev::Host& host) { headsup::dev::PageSwitch(key, form, host); });
            },
#endif
        };
        if (!readings.settingsOf.empty())
            readings.partMarks = headsup::PartMarksNow(readings.settingsOf, BarStateNow(now), m_Settings);
        m_RmlMenu.settingsAt = m_RmlBar.SettingsBody();
        if (m_RmlMenu.Update(MenuHostNow(), m_Settings, readings, m_Fonts.Choices(m_Settings.defaultFont), kVersion))
        {
            m_SettingsChangedAt = now;
            SayGameFontFailure();
        }
        // A chip clicked opens its pill's popup on its settings, or closes it when it shows them already; a created
        // widget just removed has none to show.
        if (const std::optional<headsup::PanelWidget> asked = m_RmlMenu.TakeSettingsAsked())
        {
            const headsup::PanelWidget pill = headsup::Panel(m_Settings).group[headsup::SlotOf(*asked)];
            const bool shut = m_BarInput.SettingsShown() == pill || !headsup::Placed(m_Settings.barSections, *asked);
            m_BarInput.ShowSettings(shut ? std::nullopt : std::optional(pill));
        }
        if (m_RmlMenu.TakeDebugRequest()) m_DebugPending = true;
        if (m_RmlMenu.TakeCaseMove()) m_CaseMoving = true;
        if (PopupPreviewOn() && m_CombatTextHook.CanStartPopups() && m_PopupTest.Over(now))
            m_PopupTest.Start(now);
        if (m_RmlMenu.TakeDpsReset()) m_DamageMeter.Reset();
        if (m_RmlMenu.TakeNoticeTest())
            if (const std::optional<headsup::NoticeKind> kind =
                    headsup::TestKind(static_cast<uint32_t>(Now() * kSeedsPerSecond), m_Settings))
                Notify(*kind, headsup::IsInvite(*kind) ? headsup::kInviteSampleName : headsup::kFriendSampleName, true, Now());
        if (const std::optional<headsup::NoticeKind> picked = m_RmlMenu.TakeSoundPicked()) PlayNotice(*picked);
        if (std::optional<headsup::FriendsIncluded> included = m_RmlMenu.TakeIncludedAsked())
        {
            Included() = std::move(*included);
            if (!WriteText(ConfigPath(kIncludedFile), headsup::IncludedText(Included())))
                Note("could not save Friends Included to " + ConfigPath(kIncludedFile) + ".");
        }
        if (m_RmlMenu.TakeCaseTest())
        {
            const headsup::Angler angler = AnglerNow();
            StartCase(headsup::TestCatch(angler, PoolNow(angler), static_cast<uint32_t>(Now() * kSeedsPerSecond)), angler);
        }
        if (m_RmlMenu.TakeSetupBackup()) BackUpSettings();
#ifdef HEADSUP_DEV
        if (m_RmlMenu.TakeWatchRequest())
        {
            const bool stopping = m_DrawDump.Watching();
            Print(m_DrawDump.Start(stopping ? headsup::kDrawDumpStop : headsup::kDrawDumpWatch, Now(), m_AshitaCore,
                OwnFolder(kLogsFolder)));
            if (stopping) m_LastReport = m_DrawDump.LogPath();
        }
        if (m_RmlMenu.TakeReloadRequest())
        {
            ReadWindowFile(true);
            m_RmlMenu.Close(); // built anew from the layout on the next frame
        }
        if (m_RmlMenu.TakeExportRequest()) ExportWindowFile();
#endif
        if (m_RmlMenu.TakeCursorsRequest()) ScanCursors();
        if (m_RmlMenu.TakeThemesRequest()) ScanThemes();
        if (const std::optional<std::string> name = m_RmlMenu.TakeThemeLoad(); name && LoadTheme(*name))
            m_SettingsChangedAt = now;
        if (const std::optional<std::string> name = m_RmlMenu.TakeThemeRename(); name && RenameTheme(*name))
            m_SettingsChangedAt = now;
        if (const std::optional<std::string> name = m_RmlMenu.TakeThemeDelete())
        {
            if (!DeleteFileA(ThemePath(*name).c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
                Print("could not delete the theme " + ThemePath(*name) + ".");
            m_ThemeWritten.reset();
            ScanThemes();
        }
        if (m_RmlMenu.TakeProfilesRequest()) ScanProfiles();
        if (const std::optional<headsup::FeedbackDraft> feedback = m_RmlMenu.TakeFeedback())
            m_FeedbackPost.Post(headsup::kFeedbackHost, headsup::kFeedbackPath, headsup::FeedbackBody(*feedback, kVersion));
        if (const std::optional<headsup::WebGet::Answer> answer = m_FeedbackPost.Take()) m_RmlMenu.FeedbackAnswered(answer->ok);
        // The switch itself is always saved, so a profile keeps whether it saves by hand.
        if (m_Settings.autoSave != std::exchange(m_AutoSaveWas, m_Settings.autoSave) || m_RmlMenu.TakeSaveRequest())
            SaveSettings();
        if (m_RmlMenu.TakeRevertRequest())
        {
            LoadSettings();
            m_SettingsChangedAt = std::nullopt;
        }
        if (const std::optional<std::string> name = m_RmlMenu.TakeProfileUse(); name && ProfilesOn()) UseProfile(*name);
        if (const std::optional<std::string> name = m_RmlMenu.TakeProfileNew(); name && ProfilesOn()) NewProfile(*name);
        if (const std::optional<std::string> name = m_RmlMenu.TakeProfileRename(); name && ProfilesOn())
            RenameCurrentProfile(*name);
        if (const std::optional<std::string> name = m_RmlMenu.TakeProfileDelete(); name && ProfilesOn()) DeleteProfile(*name);
    }

    // The game reads its keys through DirectInput, past the keyboard callback's answer: the arrows turned the camera
    // while a line was typed. Ashita holds them from the game meanwhile, and still hands HeadsUp every key.
    void HoldGameKeys(bool typing)
    {
        if (typing == m_GameKeysHeld) return;
        m_GameKeysHeld = typing;
        m_AshitaCore->GetInputManager()->GetKeyboard()->SetBlockInput(typing);
    }

    // The game draws nameplates into its scene image, copies it to the back buffer and ends that scene before Present.
    // Unless they were drawn into the scene, our nameplates go on top here, in the same frame as the game's names.
    void Direct3DBeginScene(bool isRenderingBackBuffer) override
    {
        if (!Ours()) WatchForShot();
        if (!Ours()) RecordDraw(isRenderingBackBuffer ? 'B' : 'b', D3DPT_POINTLIST, 0u, nullptr, 0u, 0u, 0u);
    }

    void Direct3DEndScene(bool isRenderingBackBuffer) override
    {
        if (!Ours()) RecordDraw(isRenderingBackBuffer ? 'E' : 'e', D3DPT_POINTLIST, 0u, nullptr, 0u, 0u, 0u);
        if (Ours() || !isRenderingBackBuffer) return;
        const headsup::CNumbers numbers;
        DrawLoneCursors();
        bool plates = false;
        if (!m_PlatesPlaced)
        {
            m_Names.UseScene(m_NameHook.SceneTarget(), m_NameHook.SceneDepth());
            plates = m_Names.NamesThisFrame();
        }
        if (plates)
        {
            m_Names.FinishText();
            if (!WithSavedState([&] { DrawNameplates(1.0f, 1.0f, false); })) PlatesNotDrawn();
        }
    }

    bool Direct3DDrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT primCount) override
    {
        UNREFERENCED_PARAMETER(startVertex);
        if (Ours()) return false;
        RecordDraw('P', type, primCount, nullptr, 0u, 0u, 0u);
        if (InSilentDraw()) return true;
        DrawNameplatesBeforeSceneCopy();
        DrawCombatPopupsBeforeSceneCopy();
        return false;
    }

    bool Direct3DDrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT numVertices, UINT startIndex, UINT primCount) override
    {
        if (Ours()) return false;
        RecordDraw('I', type, primCount, nullptr, 0u, 0u, 0u);
        if (InSilentDraw()) return true;
        DrawNameplatesBeforeSceneCopy();
        DrawCombatPopupsBeforeSceneCopy();
        const bool outlines = m_Settings.enabled && !Unseen() && m_Tracker.OutlinedCount() > 0;
        // Labels wait for a drawn body, and a timer is earned by one on screen.
        const bool bodies = (headsup::NameplatesOn(m_Settings) || headsup::PhTimersRun(m_Settings)) && !m_Tracker.Actors().empty();
        if (!outlines && !bodies) return false;
        const headsup::ActorInfo* owner = m_Outline.CharacterMeshOwner(m_Tracker,
            m_ModelHook.Running() ? std::optional<uintptr_t>(m_ModelHook.Drawing()) : std::nullopt);
        if (owner == nullptr) return false;
#ifdef HEADSUP_DEV
        headsup::CaptureStack(owner->index);
#endif
        m_Names.CountMesh(owner->index);
        if (outlines && owner->outline) m_Outline.DrawOutlined(type, minIndex, numVertices, startIndex, primCount, *owner, m_Settings);
        return false;
    }

    bool Direct3DDrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primCount, const void* vertices, UINT stride) override
    {
        if (Ours()) return false;
        RecordDraw('U', type, primCount, vertices, stride, 0u, headsup::VertexCount(type, primCount));
        if (headsup::CombatTextHook::Open())
        {
            headsup::CombatTextHook::Add(vertices, headsup::VertexCount(type, primCount), stride);
            MarkHidden();
            return true;
        }
        if (InSilentDraw() || GameFishBarDraw(vertices, headsup::VertexCount(type, primCount), stride)) return true;
        DrawNameplatesBeforeSceneCopy();
        DrawCombatPopupsBeforeSceneCopy();
        m_Names.OnDrawUP(m_Tracker, m_Settings);
        if (!InterfaceCopy(type, primCount, vertices, stride)) return false;
        DrawLoneCursors();
        if (!Unseen() || !m_Settings.screenshotHidesGame) return false;
        MarkHidden();
        return true;
    }

    bool Direct3DDrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT numVertices, UINT primCount,
        const void* indices, D3DFORMAT indexFormat, const void* vertices, UINT stride) override
    {
        UNREFERENCED_PARAMETER(indices);
        UNREFERENCED_PARAMETER(indexFormat);
        if (Ours()) return false;
        RecordDraw('X', type, primCount, vertices, stride, minIndex, numVertices);
        if (InSilentDraw() ||
            GameFishBarDraw(static_cast<const uint8_t*>(vertices) + static_cast<size_t>(minIndex) * stride, numVertices, stride))
            return true;
        DrawNameplatesBeforeSceneCopy();
        DrawCombatPopupsBeforeSceneCopy();
        return false;
    }

private:
    // The widgets whose settings the panel's open popup shows, in its pill's order.
    std::vector<headsup::PanelWidget> SettingsShownNow() const
    {
        const std::optional<headsup::PanelWidget> shown = m_BarInput.SettingsShown();
        return shown ? headsup::PillSettings(m_Settings, *shown) : std::vector<headsup::PanelWidget>{};
    }

    std::optional<headsup::HelpBand> HelpBandNow() const
    {
        // The screen in the game's menu resolution, and the help bar's bottom in it while the bar shows it.
        const std::optional<headsup::BarRect> reach = g_BarOn ? m_RmlBar.HelpBarReach() : std::nullopt;
        const float height = m_Names.BackBufferHeight();
        if (m_MenuHeight <= 0.0f || m_MenuWidth <= 0.0f || height <= 0.0f) return std::nullopt;
        const float down = m_MenuHeight / height;
        // In menu units: the game's menu resolution over the back buffer's. Without the help bar, windows go under
        // the top bar itself. Only a panel at the top moves the top windows and the game's strip, and only one at the
        // bottom the bottom windows.
        const headsup::BarRect panel = g_BarOn ? m_RmlBar.PanelNow() : headsup::BarRect{};
        const bool atTop = m_Settings.barPosition == headsup::BarPosition::Top, atBottom = m_Settings.barPosition == headsup::BarPosition::Bottom;
        const float barBottom = atTop ? panel.y + panel.height : 0.0f;
        const auto menuUnits  = [&](float pixels) {
            return pixels > 0.0f ? static_cast<int>(std::ceil((pixels + kWindowClearance) * down)) : 0;
        };
        return headsup::HelpBand{
            .bottom       = atTop ? menuUnits(reach ? reach->y + reach->height : barBottom) : 0,
            .clearance    = static_cast<int>(std::ceil(kWindowClearance * down)),
            .screenRight  = static_cast<int>(m_MenuWidth),
            .screenBottom = static_cast<int>(m_MenuHeight),
            .topBar       = menuUnits(barBottom),
            .fromBottom   = atBottom ? menuUnits(panel.height) : 0,
        };
    }

    // HeadsUp's own draws, which come back through the hooks.
    bool Ours() const { return m_Drawing || m_Outline.Drawing(); }

    // Only developer builds (with HeadsUp-dev) record draws, for /hu drawdump.
    void RecordDraw([[maybe_unused]] char hook, [[maybe_unused]] D3DPRIMITIVETYPE type, [[maybe_unused]] UINT count,
        [[maybe_unused]] const void* vertices, [[maybe_unused]] UINT stride, [[maybe_unused]] UINT firstVertex,
        [[maybe_unused]] UINT vertexCount)
    {
#ifdef HEADSUP_DEV
        m_DrawDump.Record(m_Device, m_Tracker, hook, type, count, vertices, stride, firstVertex, vertexCount);
#endif
    }
    // A draw call inside a window the player hides: dropped, and marked in a draw dump.
    bool InSilentDraw()
    {
        if (!headsup::WindowHook::Silent()) return false;
        MarkHidden();
        return true;
    }

    // A draw of the game's own fish bar while it is hidden: dropped, and marked in a draw dump.
    bool GameFishBarDraw(const void* vertices, UINT count, UINT stride)
    {
        const std::optional<headsup::WindowRect> party = headsup::WindowHook::KeptWindow();
        if (!party || !headsup::AboveWindow(headsup::VerticesBox(vertices, count, stride), *party)) return false;
        MarkHidden();
        return true;
    }

    void MarkHidden()
    {
#ifdef HEADSUP_DEV
        m_DrawDump.MarkHidden();
#endif
    }

    // Draws, then restore() puts back the game's states, and texture 0 by hand: without it the scene copy drew gray on
    // Windows. Under atom0s's proxy only the state blocks bring it back, as its GetTexture keeps the texture for good.
    template <typename Draw, typename Restore>
    void DrawThenRestore(Draw draw, Restore restore)
    {
        IDirect3DBaseTexture8* texture = nullptr;
        const bool read                = m_ReadTexture && SUCCEEDED(m_Device->GetTexture(0, &texture));
        const headsup::CopyState before = headsup::ReadCopyState(m_Device);
        m_Drawing = true;
        draw();
        m_Drawing = false;
        restore();
        if (const std::string lost = headsup::StatesNotRestored(before, headsup::ReadCopyState(m_Device)); !lost.empty())
            Note("Direct3D did not put back the game's " + lost + " after HeadsUp drew; HeadsUp puts them back itself.");
        headsup::RestoreCopyState(m_Device, before);
        if (!read) return;
        m_Device->SetTexture(0, texture);
        if (texture != nullptr) texture->Release();
    }

    // Every state Direct3D keeps, saved around draw. False when Direct3D could not save them, and nothing was drawn.
    template <typename Draw>
    bool WithSavedState(Draw draw)
    {
        DWORD saved = 0;
        if (m_Device == nullptr || FAILED(m_Device->CreateStateBlock(D3DSBT_ALL, &saved))) return false;
        IDirect3DSurface8* target = nullptr;
        IDirect3DSurface8* depth  = nullptr;
        m_Device->GetRenderTarget(&target);
        m_Device->GetDepthStencilSurface(&depth);
        DrawThenRestore(draw, [&] {
            m_Device->SetRenderTarget(target, depth);
            m_Device->ApplyStateBlock(saved); // after SetRenderTarget, which resets the viewport
            m_Device->DeleteStateBlock(saved);
        });
        if (target != nullptr) target->Release();
        if (depth != nullptr) depth->Release();
        return true;
    }

    // Only the states the quads change, which is all the bar changes on the bound target: the block recorded at its
    // first draw, texture 0 and stream 0. Every state, as WithSavedState, when Direct3D cannot record or capture it.
    template <typename Draw>
    bool WithQuadStates(Draw draw)
    {
        if (m_Device == nullptr) return false;
        if (!std::exchange(m_QuadStatesTried, true)) m_QuadStates = headsup::RecordQuadStates(m_Device);
        // One that stops capturing is let go, not deleted: its handle may not be HeadsUp's any more.
        if (m_QuadStates && FAILED(m_Device->CaptureStateBlock(*m_QuadStates))) m_QuadStates.reset();
        if (!m_QuadStates) return WithSavedState(draw);
        IDirect3DVertexBuffer8* stream = nullptr;
        UINT stride                    = 0;
        m_Device->GetStreamSource(0, &stream, &stride);
        DrawThenRestore(draw, [&] {
            m_Device->ApplyStateBlock(*m_QuadStates);
            m_Device->SetStreamSource(0, stream, stride);
        });
        if (stream != nullptr) stream->Release();
        return true;
    }

    void NotDrawn(const char* what) { Note(std::string(what) + " not drawn: Direct3D could not save the game's render states."); }
    void PlatesNotDrawn() { NotDrawn("nameplates are"); }
    void BarNotDrawn() { NotDrawn("the widget panel is"); }

    // Ashita's screenshot plugin, asked to hide, takes its fonts away for the frame it captures (shot_watch.h): that
    // frame is drawn as screenshot mode draws. HeadsUp's own hiding of the fonts is not a screenshot.
    void WatchForShot()
    {
        if (!m_Settings.enabled) return;
        const bool was = m_Shot.Hiding();
        if (m_Shot.Seen(m_Screenshot || m_AshitaCore->GetFontManager()->GetVisible()) && !was)
        {
            m_NameHook.HideAll();
            SendXIrisOutlines(); // the last Present sent this frame's
        }
    }
    bool Unseen() const { return m_Screenshot || m_Shot.Hiding(); }

    void SendXIrisOutlines()
    {
        if (m_XIrisOutlines == nullptr) return;
        const auto list = Unseen() ? std::vector<XIrisActorOutline>{} : headsup::XIrisOutlines(m_Tracker, m_Settings);
        m_XIrisOutlines(kName, list.data(), static_cast<uint32_t>(list.size()));
    }

    // The game draws its interface, every window, the chat and its own pointer, into one image and lays that over
    // the scene's copy: the second draw of a frame to cover the back buffer, each a single quad. A screenshot that
    // hides the game's windows blocks it, which leaves the scene.
    bool InterfaceCopy(D3DPRIMITIVETYPE type, UINT primCount, const void* vertices, UINT stride)
    {
        constexpr UINT kQuadTriangles = 2;
        if (primCount != kQuadTriangles ||
            !headsup::CoversTarget(vertices, headsup::VertexCount(type, primCount), stride, m_Names.BackBufferWidth(),
                m_Names.BackBufferHeight()))
            return false;
        DWORD fvf = 0;
        if (!headsup::BoundFvf(m_Device, fvf) || (fvf & D3DFVF_XYZRHW) == 0 || !m_Names.DrawingToBackBuffer())
            return false;
        return std::exchange(m_SceneCopied, true);
    }

    // The key is the player's own while they type; in screenshot mode it always answers, so nothing keeps it on.
    bool ShotKeyDown() const
    {
        if (m_Settings.screenshotKey == 0 || GetForegroundWindow() != g_GameWindow) return false;
        const bool typing = m_AshitaCore->GetChatManager()->IsInputOpen() != 0 ||
                            m_AshitaCore->GetGuiManager()->GetIO().WantTextInput || m_Rml.WantsText();
        return (m_Screenshot || !typing) && KeyDown(static_cast<uint8_t>(m_Settings.screenshotKey));
    }

    std::optional<headsup::SpellArea> PickedSpellArea() const
    {
        const ITarget* target = m_AshitaCore->GetMemoryManager()->GetTarget();
        return headsup::PickedSpellArea(target->GetActionTargetActive() != 0, target->GetActionType(), target->GetActionId());
    }

    // toX and toY: the bound render target's pixels per back-buffer pixel.
    void DrawNameplates(float toX, float toY, bool depthTest)
    {
        if (Unseen())
        {
            m_Nameplates.Clear();
            m_PlatesPlaced = true;
            return;
        }
        // Kept off the panel only while it hangs from the screen's top; elsewhere it is drawn over the scene.
        const headsup::BarRect panel = m_RmlBar.PanelNow();
        m_Nameplates.SetCoveredTop(g_BarOn && !g_BarHidden && panel.y == 0.0f ? panel.height : 0.0f);
        const headsup::PlateScene scene{m_Names.BackBufferWidth(), m_Names.BackBufferHeight(), m_Names.SteadyCamera(),
            [&](uint16_t index, bool picked) -> std::optional<headsup::DrawnName> {
                const headsup::NameFrame* frame = m_NameHook.Drawn(index);
                if (frame == nullptr) return std::nullopt;
                return headsup::NameFromFrame(*frame, m_Names.TargetScaleX(), m_Names.TargetScaleY(), picked);
            }};
        m_Nameplates.Update(m_Tracker, scene, m_Settings, toX, toY, m_CursorTargets, Now(), m_SelfIndex,
            m_Settings.phTimers ? m_TimerLines : std::vector<headsup::TimerLine>{}, PickedSpellArea());
        m_Nameplates.Draw(depthTest);
        m_PlatesPlaced = true;
    }

    // The game draws its 3D scene, names included, into an off-screen image and then copies that to the back buffer.
    // Drawn into the image just before the copy, at the name's depth, our nameplates are hidden by walls like the
    // game's names, and sit under the game's menus. The copy is the first draw to the back buffer after the names.
    void DrawNameplatesBeforeSceneCopy()
    {
        if (!headsup::NameplatesOn(m_Settings)) return;
        if (Unseen())
        {
            m_Nameplates.Clear();
            m_PlatesPlaced = true;
            return;
        }
        m_Names.UseScene(m_NameHook.SceneTarget(), m_NameHook.SceneDepth());
        if (!m_Names.SceneCopyStarting()) return;
        m_Names.FinishText();
        const bool saved = WithSavedState([&] {
            if (FAILED(m_Device->SetRenderTarget(m_Names.SceneTarget(), m_Names.SceneDepth()))) return;
            DrawNameplates(1.0f / m_Names.TargetScaleX(), 1.0f / m_Names.TargetScaleY(), true);
            m_DrewInScene = true;
        });
        if (!saved) PlatesNotDrawn();
    }

    // The game draws its combat popups into the scene image a few draws before it copies that image to the back buffer.
    // HeadsUp's go in at the copy, at the game's depth, after the nameplates so they sit over them; a frame with no
    // draw to the back buffer after its popups shows none.
    // Back-buffer pixels to those of the image the game draws its popups into.
    float PopupsToX() const { return static_cast<float>(m_CombatTextHook.TargetWidth()) / m_Names.BackBufferWidth(); }
    float PopupsToY() const { return static_cast<float>(m_CombatTextHook.TargetHeight()) / m_Names.BackBufferHeight(); }

    // While the Combat Text page is open, its samples run and the columns they go in show.
    bool PopupPreviewOn() const { return m_RmlMenu.CombatTextPageOpen() && m_PopupRun.draw; }

    // A target's body from the game's name over it and the steady camera's row of its feet, in the scene image's pixels.
    std::optional<headsup::PopupBody> PopupBodyOf(uint32_t target, float toX, float toY) const
    {
        const headsup::NameFrame* frame = m_NameHook.Drawn(static_cast<uint16_t>(target));
        if (frame == nullptr) return std::nullopt;
        const headsup::DrawnName name = headsup::NameFromFrame(*frame, m_Names.TargetScaleX(), m_Names.TargetScaleY());
        headsup::PopupBody body{name.box.maxY * toY, std::nullopt, name.box.CenterX() * toX};
        const headsup::ActorInfo* info = m_Tracker.FindIndex(static_cast<uint16_t>(target));
        float feet                     = 0.0f;
        if (info != nullptr && m_Names.SteadyCamera() != nullptr && headsup::RowAtHeight(*m_Names.SteadyCamera(), info->feet, 0.0f, feet))
            body.feet = feet * toY;
        return body;
    }

    // Each kind's side, the start height, Spread and the nudge as the settings say, and each target's body.
    headsup::PopupPlacing PopupPlacingNow(float toX, float toY) const
    {
        return headsup::PopupPlacing{headsup::PopupPlacementsOf(m_Settings),
            static_cast<float>(m_Settings.combatPopupHeight) / headsup::kPercent, static_cast<float>(m_Settings.combatPopupSpread) * toX,
            -static_cast<float>(m_Settings.combatPopupY) * toY,
            [this, toX, toY](uint32_t target) { return PopupBodyOf(target, toX, toY); }};
    }

    // The frame's popups as HeadsUp draws them.
    std::vector<headsup::ShownCombatPopup> ShownPopupsNow() const
    {
        return headsup::ShownCombatPopups(m_HeldPopups.Shown(), headsup::CombatPopupScale(m_Settings.combatPopupSize, m_Names.BackBufferHeight()),
            m_Settings.combatPopupColors, PopupPlacingNow(PopupsToX(), PopupsToY()), headsup::PopupSwitchesOf(m_Settings));
    }

    void DrawCombatPopupsBeforeSceneCopy()
    {
        // The page's columns show before its first sample pops: the game draws popups into the image it draws names into.
        if (PopupPreviewOn() && m_CombatTextHook.Target() == nullptr)
            m_CombatTextHook.UseImage(m_NameHook.SceneTarget(), m_NameHook.SceneDepth());
        if (m_PopupsDrawn || m_CombatTextHook.Target() == nullptr || m_Names.BackBufferWidth() <= 0.0f ||
            m_Names.BackBufferHeight() <= 0.0f || !m_Names.DrawingToBackBuffer())
            return;
        m_PopupsDrawn = true;
        if (!m_PopupRun.draw)
        {
            m_HeldPopups = {};
            return;
        }
        const bool preview = PopupPreviewOn();
        if (m_HeldPopups.Update(m_CombatTextHook.Popups(), Now(), m_Settings.combatPopupDuration, m_Settings.combatPopupFade, preview)
                .empty() &&
            !preview)
            return;
        const float toX = PopupsToX(), toY = PopupsToY();
        const std::vector<headsup::ShownCombatPopup> shown = ShownPopupsNow();
        // The page's samples pop over your own character only.
        const std::optional<headsup::PopupBody> you = preview ? PopupBodyOf(m_SelfIndex, toX, toY) : std::nullopt;
        const std::vector<headsup::SquareQuad> columns =
            you ? headsup::PopupColumns(*you, static_cast<float>(m_Settings.combatPopupSize) * toY, PopupPlacingNow(toX, toY),
                      headsup::kPopupColumnGap * toX)
                : std::vector<headsup::SquareQuad>{};
        const bool saved = WithSavedState([&] {
            if (FAILED(m_Device->SetRenderTarget(m_CombatTextHook.Target(), m_CombatTextHook.Depth()))) return;
            m_CombatPopups.Draw(m_Device, shown, headsup::CombatPopupFont(m_Settings), m_Settings.combatPopupFontWeight,
                m_Settings.combatPopupOutline, headsup::ToArgb(m_Settings.combatPopupOutlineColor), toX, toY, columns, m_SelfIndex);
        });
        if (!saved) NotDrawn("combat popups are");
    }

    // Every name and outline, HeadsUp's bar and menu, and every addon's ImGui, font and primitive drawing go, and come
    // back when it is run again or HeadsUp unloads. The game's own windows stay unless the settings take them too.
    void SetScreenshot(bool on)
    {
        if (on == m_Screenshot) return;
        m_Screenshot                  = on;
        IGuiManager* gui              = m_AshitaCore->GetGuiManager();
        IFontManager* fonts           = m_AshitaCore->GetFontManager();
        IPrimitiveManager* primitives = m_AshitaCore->GetPrimitiveManager();
        if (on)
        {
            m_GuiAlpha = gui->GetStyle().Alpha;
            m_GuiFlags = gui->GetIO().ConfigFlags;
            gui->GetStyle().Alpha = 0.0f;
            gui->GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
            m_FontsWereVisible      = fonts->GetVisible();
            m_PrimitivesWereVisible = primitives->GetVisible();
            fonts->SetVisible(false);
            primitives->SetVisible(false);
            Print("screenshot mode: names, outlines, the bar, the menu and every addon window are hidden; /hu screenshot brings them back.");
        }
        else
        {
            gui->GetStyle().Alpha    = m_GuiAlpha;
            gui->GetIO().ConfigFlags = m_GuiFlags;
            fonts->SetVisible(m_FontsWereVisible);
            primitives->SetVisible(m_PrimitivesWereVisible);
            Print("screenshot mode off.");
        }
    }

    // Whose names the hook may meet next frame, and what it does with each.
    std::vector<headsup::NameOwner> NameOwners() const
    {
        std::vector<headsup::NameOwner> owners;
        owners.reserve(m_Tracker.Actors().size());
        // The routine places a name in the scene image's pixels, the plates in the back buffer's.
        const bool moves    = m_Settings.forceVanillaText && headsup::NameplatesOn(m_Settings) && m_Names.TargetScaleY() > 0.0f;
        const float toScene = moves ? 1.0f / m_Names.TargetScaleY() : 0.0f;
        for (const headsup::ActorPtr actor : m_Tracker.Actors())
            if (const headsup::ActorInfo* info = m_Tracker.Find(actor))
                owners.push_back({actor, info->index,
                    headsup::HookActionFor(*info, m_Settings, m_Player, m_Screenshot, m_Nameplates.NamesFailed()),
                    m_Nameplates.NameMoveOf(info->index) * toScene});
        return owners;
    }

    // At Present, a render boundary: the game is not inside its name routine or its target window's draw.
    void StartHooks()
    {
        if (std::exchange(m_HooksTried, true)) return;
        if (const std::string failure = m_NameHook.Start(); !failure.empty())
            Print("could not hook the game's names: " + failure + ".");
        if (const std::string failure = m_ArrowHook.Start(); !failure.empty())
            Print("could not hook the game's target arrows, so it draws its own and HeadsUp none: " + failure + ".");
        if (const std::string failure = m_CombatTextHook.Start(); !failure.empty())
            Print("could not hook the game's combat popups, so it draws its own: " + failure + ".");
        else if (!m_CombatTextHook.TieProblem().empty())
            Note("could not tie the game's combat popups to their messages, so every miss shows Miss and every popup "
                 "the game's color: " + m_CombatTextHook.TieProblem() + ".");
        else if (!m_CombatTextHook.EarlyProblem().empty())
            Note("could not start the game's combat popups as soon as their actions arrive, so they wait for each hit: " +
                 m_CombatTextHook.EarlyProblem() + ".");
        if (const std::string failure = m_ModelHook.Start(); !failure.empty())
            Note("could not hook the game's model draws, so outlines guess whose each one is: " + failure + ".");
        if (const std::string failure = m_PointerFix.Start(); !failure.empty())
            Note("could not fix the game's mouse pointer: " + failure + ".");
        else if (!m_PointerFix.ImGuiProblem().empty())
            Note("could not line up Ashita's windows with the mouse after a resize: " + m_PointerFix.ImGuiProblem() + ".");
        ReadGameFont();
        SayGameFontFailure();
        ReadWindowSkins();
        if (!m_GamePearlFailure.empty())
            Note("the game's linkpearl could not be read (" + m_GamePearlFailure + "): the linkshell's is drawn as XIUI's.");
        if (!m_PlayOnlineIconsFailure.empty())
            Note("the game's PlayOnline icons could not be read (" + m_PlayOnlineIconsFailure +
                 "): the connection widget shows only their counts.");
        if (!m_NationCrestsFailure.empty())
            Note("the nations' crests could not be read (" + m_NationCrestsFailure + "): the Zone widget shows no crests.");
#ifdef HEADSUP_DEV
        if (!m_ExtraPicturesFailure.empty())
            Note("the extras' pictures from the game could not be read (" + m_ExtraPicturesFailure + "): they show without them.");
#endif
    }

    // A file of the game's install where the game reads it: while XIPivot is loaded, the first of its overlays that
    // holds the file. Its bytes, or why there are none (failure, which names the file once one was found).
    std::optional<std::vector<uint8_t>> GameFileBytes(std::string_view file, std::string& failure)
    {
        const std::string pivotFolder = headsup::ModuleFolder(kPivotModule);
        const std::string pivotIni =
            pivotFolder.empty() ? "" : ReadText(std::string(m_AshitaCore->GetInstallPath()) + kPivotConfig);
        const std::string gameFolder = headsup::ModuleFolder(headsup::kGameModule);
        for (const std::string& path : headsup::GameFileCandidates(pivotIni, pivotFolder + kPivotDats, gameFolder, file))
        {
            std::string problem;
            std::optional<std::vector<uint8_t>> bytes = ReadBytes(path, kMaxDatBytes, problem);
            if (!bytes && problem.empty()) continue;
            failure = path + ": " + problem;
            return bytes;
        }
        failure = "the game's " + std::string(file) + " was not found under " + gameFolder;
        return std::nullopt;
    }

    // A model of the game's, read from its files through its tables of where they are. None, saying why, when it
    // cannot be.
    std::optional<headsup::ModelFile> ReadModelFiles(const std::vector<uint32_t>& files, std::string& failure)
    {
        headsup::ModelFile model;
        for (uint32_t id : files)
        {
            const auto file = headsup::DatFileOf(*m_FileTables, id);
            if (!file)
            {
                failure = "the game's tables have no file " + std::to_string(id);
                return std::nullopt;
            }
            const auto bytes = GameFileBytes(*file, failure);
            if (!bytes) return std::nullopt;
            headsup::Read<headsup::ModelFile> read = headsup::ReadModelFile(*bytes);
            if (!read.value)
            {
                failure += read.failure;
                return std::nullopt;
            }
            headsup::AddModelFile(model, std::move(*read.value));
        }
        return model;
    }

    bool ReadFileTables(std::string& failure)
    {
        if (m_FileTables) return true;
        headsup::FileTables tables;
        for (int folder = 1; folder <= headsup::kRomFolders; ++folder)
        {
            auto vtable = GameFileBytes(headsup::VTableFile(folder), failure);
            auto ftable = GameFileBytes(headsup::FTableFile(folder), failure);
            if (!vtable || !ftable) return false;
            tables[static_cast<size_t>(folder - 1)] = {std::move(*vtable), std::move(*ftable)};
        }
        m_FileTables = std::move(tables);
        return true;
    }

    std::optional<headsup::ModelFile> ReadNpcModel(uint16_t model, std::string& failure)
    {
        if (!ReadFileTables(failure)) return std::nullopt;
        return ReadModelFiles({headsup::NpcModelFileId(model)}, failure);
    }

    std::optional<headsup::ModelFile> ReadPlayerModel(const headsup::PlayerLook& look, std::string& failure)
    {
        if (!ReadFileTables(failure)) return std::nullopt;
        if (!m_PlayerTables)
        {
            const auto dll = GameFileBytes(headsup::kGameModule, failure);
            if (!dll) return std::nullopt;
            m_PlayerTables = headsup::FindPlayerTables(*dll);
            if (!m_PlayerTables)
            {
                failure = "the game's tables of player models were not found in " + std::string(headsup::kGameModule);
                return std::nullopt;
            }
        }
        const auto files = headsup::PlayerFileIds(*m_PlayerTables, look);
        if (!files)
        {
            failure = "the files of a look were not found";
            return std::nullopt;
        }
        return ReadModelFiles(*files, failure);
    }

    // Your look as the game has it now, for Setup's preview to draw you.
    headsup::PlayerLook OwnLook()
    {
        IEntity* e       = m_AshitaCore->GetMemoryManager()->GetEntity();
        const uint32_t i = m_SelfIndex;
        return {headsup::FaceAndRace(static_cast<uint8_t>(e->GetLookHair(i)), e->GetRace(i)), e->GetLookHead(i), e->GetLookBody(i),
            e->GetLookHands(i), e->GetLookLegs(i), e->GetLookFeet(i), e->GetLookMain(i), e->GetLookSub(i), e->GetLookRanged(i)};
    }

    // Setup's preview drawn for the step open, before the window that shows it.
    void DrawSetupPreview()
    {
        const char* name = m_AshitaCore->GetMemoryManager()->GetEntity()->GetName(m_SelfIndex);
        const headsup::SetupPreview::Readers read{
            [this](uint16_t model, std::string& failure) { return ReadNpcModel(model, failure); },
            [this](const headsup::PlayerLook& look, std::string& failure) { return ReadPlayerModel(look, failure); }};
        WithSavedState([&] {
            const headsup::SetupRun& run = *m_RmlMenu.SetupShown();
            m_SetupPreview.Render(m_Settings, run.step, run.zoom, run.panX, run.panY, Now(), name != nullptr ? name : "", OwnLook(), read);
        });
        if (const std::string failure = m_SetupPreview.TakeFailure(); !failure.empty())
            Print("Setup's preview could not draw the game's models (" + failure + "). The rest of Setup works without it.");
    }

    // The font the game writes its names in and the pearl it draws before them.
    void ReadGameFont()
    {
        std::string where;
        const std::optional<std::vector<uint8_t>> bytes = GameFileBytes(headsup::kGameFontFile, where);
        if (!bytes)
        {
            m_GameFontFailure        = where;
            m_GamePearlFailure       = where;
            m_PlayOnlineIconsFailure = where;
            m_NationCrestsFailure    = where;
#ifdef HEADSUP_DEV
            m_ExtraPicturesFailure = where;
#endif
            return;
        }
        headsup::Read<headsup::ColorPicture> pearl = headsup::ReadGamePearl(*bytes);
        if (pearl.value) m_GamePearl = std::move(pearl.value);
        else m_GamePearlFailure = where + pearl.failure;
        headsup::Read<headsup::PlayOnlineIcons> icons = headsup::ReadPlayOnlineIcons(*bytes);
        if (icons.value) m_PlayOnlineIcons = std::move(icons.value);
        else m_PlayOnlineIconsFailure = where + icons.failure;
        headsup::Read<headsup::NationCrests> crests = headsup::ReadNationCrests(*bytes);
        if (crests.value) m_NationCrests = std::move(crests.value);
        else m_NationCrestsFailure = where + crests.failure;
#ifdef HEADSUP_DEV
        if (const std::string failure = headsup::dev::GamePictures(*bytes); !failure.empty()) m_ExtraPicturesFailure = where + failure;
#endif
        headsup::Read<headsup::GameFontFace> font = headsup::ReadGameFont(*bytes);
        if (!font.value)
        {
            m_GameFontFailure = where + font.failure;
            return;
        }
        m_GameFontFailure.clear();
        m_NameHook.SetNameAdvances(headsup::NameAdvancesOf(*font.value));
        m_SetupPreview.Plates().SetGameFont(font.value);
        m_CombatPopups.SetGameFont(font.value);
        m_Nameplates.SetGameFont(std::move(font.value));
    }

    // The game's eight window skins, and where it keeps the Window Type it is set to.
    void ReadWindowSkins()
    {
        for (int type = 0; type < headsup::kWindowTypes; ++type)
        {
            std::string where;
            const std::optional<std::vector<uint8_t>> bytes = GameFileBytes(headsup::WindowSkinFile(type), where);
            headsup::Read<headsup::WindowSkin> skin =
                bytes ? headsup::ReadWindowSkin(*bytes) : headsup::Read<headsup::WindowSkin>{std::nullopt, ""};
            if (skin.value) m_WindowSkins[static_cast<size_t>(type)] = std::move(skin.value);
            else m_SkinFailures[static_cast<size_t>(type)] = where + skin.failure;
        }
        if (const std::string failure = m_WindowTypeReader.Find(); !failure.empty())
            Note("Game Window's Follow Game draws Type 1, as the game's Window Type cannot be read: " + failure + ".");
    }

    // The game's art the panel and the window are drawn in while they use it: the Window Type's, the game's own read
    // every frame (one call into its config), at the menu's scale on the back buffer.
    void UpdateSkin()
    {
        if (!headsup::UsesGameArt(m_Settings)) return;
        const int type    = headsup::SkinTypeOf(headsup::OwnPalette(m_Settings).windowType, m_WindowTypeReader.Read());
        const float scale = m_MenuHeight > 0.0f ? m_Names.BackBufferHeight() / m_MenuHeight : 1.0f;
        if (m_SkinLook && type == m_SkinLook->frame.type && scale == m_SkinLook->frame.scale) return;
        const std::optional<headsup::WindowSkin>& skin = m_WindowSkins[static_cast<size_t>(type)];
        m_SkinLook.reset();
        if (skin) m_SkinLook = headsup::SkinLookOf(*skin, type, scale);
        else if (!std::exchange(m_SkinWarned[static_cast<size_t>(type)], true))
            Print("the game's window art for Type " + std::to_string(type + 1) + " could not be read (" +
                  m_SkinFailures[static_cast<size_t>(type)] + "): Game Window looks as Phoenix Gold until HeadsUp reloads.");
    }

    const headsup::GameSkinLook* SkinNow() const { return m_SkinLook ? &*m_SkinLook : nullptr; }

    // The linkshell's pearl in the game's light and colors, drawn again when the settings ask for another outline.
    void LightGamePearl()
    {
        if (!m_GamePearl || m_PearlOutlineDrawn == m_Settings.pearlOutline) return;
        m_PearlOutlineDrawn = m_Settings.pearlOutline;
        std::vector<unsigned char> lit =
            headsup::GameLitPearl(*m_GamePearl, headsup::IconImage(headsup::Icon::Linkshell), m_Settings.pearlOutline);
        m_SetupPreview.Plates().SetGamePearl(lit);
        m_Nameplates.SetGamePearl(std::move(lit));
    }

    // Once, when a nameplate is set in the game's font and it could not be read.
    void SayGameFontFailure()
    {
        if (m_GameFontFailure.empty() || !headsup::UsesGameFont(m_Settings) || std::exchange(m_GameFontWarned, true)) return;
        Note("the game's font could not be read (" + m_GameFontFailure + "): nameplates set in it are drawn in " +
              headsup::kDefaultFont + " until HeadsUp is reloaded.");
    }

#ifdef HEADSUP_DEV
    void WriteStackDump()
    {
        std::string path;
        std::FILE* out = OpenLog("stackdump", path);
        if (out == nullptr) return;
        const size_t draws = headsup::WriteStackDump(out, m_Tracker, m_AshitaCore);
        std::fclose(out);
        Print("wrote the stack at " + std::to_string(draws) + " character draws to " + path);
    }

    void WriteNameDump()
    {
        std::string path;
        std::FILE* out = OpenLog("namedump", path);
        if (out == nullptr) return;
        const size_t calls = headsup::WriteNameDump(out, m_Tracker, m_NameHook.ModuleBase(), m_NameHook.CallerReturns());
        std::fclose(out);
        Print("wrote " + std::to_string(calls) + " name calls to " + path);
    }

    void WriteDrawDump()
    {
        std::string path;
        std::FILE* out = OpenLog(m_DrawDump.FilePrefix().c_str(), path);
        if (out == nullptr) return;
        std::vector<std::string> popups;
        for (const headsup::CombatPopup& popup : m_CombatTextHook.Popups())
            popups.push_back("call " + headsup::DescribeCombatPopup(popup));
        if (m_PopupsDrawn)
            for (const headsup::ShownCombatPopup& popup : ShownPopupsNow())
                popups.push_back("drawn " + headsup::DescribeCombatPopup(popup));
        const size_t draws = m_DrawDump.Write(out, headsup::DrawDump::Sources{m_AshitaCore, m_Names, m_NameHook, m_Nameplates.CursorNames(),
                                                       m_Nameplates.LastShown(), [&](uint32_t index) { return m_GameState.PlayerStatusOf(index, m_SelfIndex); },
                                                       std::move(popups)});
        std::fclose(out);
        m_DrawDump.Wrote(path, draws);
        if (!m_DrawDump.Watching()) Print("wrote " + std::to_string(draws) + " draw calls to " + path);
    }
#endif

    void OnCheckReply(const headsup::CheckReply& reply)
    {
        m_Checks.Received(reply, headsup::CheckLifetime(headsup::MobById(reply.serverId)), Now());
    }

    void Print(const std::string& message)
    {
        const std::string line = Ashita::Chat::Header(kName) + Ashita::Chat::Message(message);
        m_AshitaCore->GetChatManager()->Write(kChatMode, false, line.c_str());
    }

    bool Logging() const { return m_Settings.debugMode && m_Settings.logging; }

    // What HeadsUp works around and carries on from: to the log while Logging is on, else nowhere.
    void Note(const std::string& message)
    {
        if (!Logging() || m_NoteFileRefused) return;
        if (m_NoteFile == nullptr && (m_NoteFile = OpenLog(kNoteLog, m_NoteFileName)) == nullptr)
        {
            m_NoteFileRefused = true;
            return;
        }
        char stamp[16];
        const std::time_t now = std::time(nullptr);
        std::strftime(stamp, sizeof(stamp), "%H:%M:%S", std::localtime(&now));
        if (const std::optional<std::string> line = m_Notes.Line(message, stamp))
        {
            std::fprintf(m_NoteFile, "%s\n", line->c_str());
            std::fflush(m_NoteFile);
        }
    }

    // Ends the log with how often each note came again, once Logging is off or HeadsUp unloads.
    void CloseNotes()
    {
        if (m_NoteFile != nullptr)
        {
            for (const std::string& repeat : m_Notes.Repeats())
                std::fprintf(m_NoteFile, "%s\n", repeat.c_str());
            std::fclose(m_NoteFile);
            m_NoteFile = nullptr;
        }
        m_Notes           = {};
        m_NoteFileRefused = false;
    }

    // It scans the client's image, so once; the bar's widget and the dev dump share it.
    void FindStripText()
    {
        if (!m_StripTextFound) m_StripTextFound = m_StripText.Find();
    }

    // The client's own, which a reload does not lose as the last weather packet is; that while it cannot be read.
    std::optional<headsup::Weather> WeatherNow()
    {
        if (!std::exchange(m_WeatherTried, true))
            if (const std::string failure = m_WeatherReader.Find(); !failure.empty())
                Note("the weather widget goes by the last weather change: " + failure + ".");
        if (m_Zone != 0)
            if (const std::optional<headsup::Weather> weather = m_WeatherReader.Read()) return weather;
        return m_GameState.ZoneWeather();
    }

    std::optional<headsup::NetCounters> NetCountersNow()
    {
        if (!std::exchange(m_NetStatsTried, true))
            if (const std::string failure = m_NetStats.Find(); !failure.empty())
                Note("the connection widget shows no S and R: " + failure + ".");
        return m_NetStats.Read();
    }

    bool FishHookedNow() const
    {
        return headsup::FishHooked(m_AshitaCore->GetMemoryManager()->GetEntity()->GetStatus(m_SelfIndex));
    }

    // The game's record of the fish on the line, which it keeps a few seconds past the fight, drawing its bar.
    std::optional<headsup::FishStamina> FishNow()
    {
        if (!std::exchange(m_FishTried, true))
            if (const std::string failure = m_Fish.Find(); !failure.empty())
                Print("the fishing bar cannot show: " + failure + ".");
        return m_Fish.Read();
    }

    std::optional<headsup::FishBarView> FishBarNow()
    {
        if (!FishHookedNow()) return std::nullopt;
        const std::optional<headsup::FishStamina> fish = FishNow();
        const std::optional<float> share = fish ? headsup::FishShare(*fish) : std::nullopt;
        if (!share) return std::nullopt;
        const headsup::FishCatch& caught = m_GameState.Fish();
        // The player's font where RmlUi can read it, the theme's where it cannot.
        const char* font = headsup::FishBarFont(m_Settings);
        return headsup::FishBarView{*share, headsup::FishLine(m_Settings.fishBarLine, caught),
            headsup::FishFill(m_Settings, caught), m_Rml.EnsureFont(font) ? font : headsup::kDetailFont,
            headsup::FishSpent(*fish),
            m_Settings.fishBarCatches && caught.size ? CatchesNow(fish->full, *caught.size) : std::vector<headsup::FishBarRow>{}};
    }

    const std::vector<headsup::FishBarRow>& CatchesNow(int32_t bite, headsup::FishSize size)
    {
        if (m_CatchesFor == std::pair{bite, size}) return m_Catches;
        m_CatchesFor = std::pair{bite, size};
        m_Catches.clear();
        const Ashita::FFXI::player_t* raw = m_AshitaCore->GetMemoryManager()->GetPlayer()->GetRawStructure();
        const headsup::Angler angler = AnglerNow();
        if (size == headsup::FishSize::Monster)
            for (const headsup::FishMonster& monster : headsup::MonstersHere(angler))
                m_Catches.push_back(headsup::MonsterRow(monster));
        for (const headsup::HookOdds& odds : headsup::HookedOdds(PoolNow(angler), size, angler,
                 raw != nullptr && raw->CraftSkills.Fishing.IsCapped()))
        {
            const char* name = ItemName(odds.item);
            m_Catches.push_back(headsup::CatchRow(name != nullptr ? name : "Item " + std::to_string(odds.item), odds));
        }
        return m_Catches;
    }

    std::optional<headsup::PlayOnlineCounts> PlayOnlineNow()
    {
        if (!std::exchange(m_PlayOnlineTried, true))
            if (const std::string failure = m_PlayOnline.Find(); !failure.empty())
                Note("the connection widget shows no PlayOnline messages: " + failure + ".");
        return m_PlayOnline.Read();
    }

    // The game's CP932 as UTF-8, through Windows; "" when it cannot be converted.
    static std::string Cp932AsUtf8(const std::string& cp932)
    {
        constexpr UINT kCp932 = 932;
        const int wide = MultiByteToWideChar(kCp932, 0, cp932.data(), static_cast<int>(cp932.size()), nullptr, 0);
        if (wide <= 0) return "";
        std::wstring text(static_cast<size_t>(wide), L'\0');
        MultiByteToWideChar(kCp932, 0, cp932.data(), static_cast<int>(cp932.size()), text.data(), wide);
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(), wide, nullptr, 0, nullptr, nullptr);
        if (bytes <= 0) return "";
        std::string utf8(static_cast<size_t>(bytes), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), wide, utf8.data(), bytes, nullptr, nullptr);
        return utf8;
    }

    // Converted only when the game's bytes change, so the widget's text cache keeps still.
    std::optional<headsup::StripText> StripTextNow()
    {
        FindStripText();
        if (!m_StripText.Read(headsup::StripWindow::Help, m_HelpBytes) ||
            !m_StripText.Read(headsup::StripWindow::Title, m_TitleBytes))
        {
            m_StripConverted = false;
            return std::nullopt; // hidden; the dev dump says why
        }
        if (!m_StripConverted || m_HelpBytes != m_LastHelp || m_TitleBytes != m_LastTitle)
        {
            m_LastHelp       = m_HelpBytes;
            m_LastTitle      = m_TitleBytes;
            m_StripConverted = true;
            const auto convert = [](const std::string& bytes) { return Cp932AsUtf8(bytes); };
            m_Strip = headsup::StripText{
                headsup::Cp932ToUtf8(headsup::ShownCp932(m_TitleBytes.data(), m_TitleBytes.size()), convert),
                headsup::Cp932ToUtf8(headsup::ShownCp932(m_HelpBytes.data(), m_HelpBytes.size()), convert)};
        }
        return m_Strip;
    }

    void HookPresent(IDirect3DDevice8* device)
    {
        if (!PatchSlot(g_PresentSlot, device, kPresentSlot, reinterpret_cast<void*>(&HookedPresent), g_RealPresent))
            Note("the widget panel's pop-outs draw under other addons' windows: Present could not be hooked.");
        else if (g_PresentSlot != nullptr)
            g_AfterGui = [] { if (g_Plugin != nullptr) g_Plugin->DrawOverGui(); };
    }

    void HookReset(IDirect3DDevice8* device)
    {
        if (!PatchSlot(g_ResetSlot, device, kResetSlot, reinterpret_cast<void*>(&HookedReset), g_RealReset))
        {
            m_Rml.RefuseLayers();
            Note("the settings window is drawn opaque: Reset could not be hooked.");
        }
        else if (g_ResetSlot != nullptr)
            g_BeforeReset = [] { if (g_Plugin != nullptr) g_Plugin->BeforeReset(); };
    }

    void BeforeReset()
    {
        m_Rml.ReleaseLayers();
        m_SetupPreview.ReleaseTarget();
        headsup::CombatTextHook::ForgetImage();
    }

    // RmlUi's overlay (the popups and the settings window), over every ImGui window: in a scene of its own.
    void DrawOverGui()
    {
        if (m_Device == nullptr || FAILED(m_Device->BeginScene())) return;
        if (m_Rml.Running() && !m_Screenshot && m_RmlMenu.open && m_RmlMenu.SetupShown() != nullptr) DrawSetupPreview();
        if (!m_Screenshot && (m_Case || m_Rml.Running())) WithQuadStates([&] {
            DrawCase();
            if (m_Rml.Running()) m_Rml.RenderOverlay();
        });
        m_Device->EndScene();
    }

    // What the RmlUi settings window runs on: the window's own font, or a bundled one where Windows lacks it.
    headsup::MenuHost MenuHostNow()
    {
        headsup::MenuHost host{m_Rml.Overlay(), headsup::kBarlowCondensed, {}, KeyDown};
        host.skin = m_SkinLook;
        const headsup::MenuFont* font = headsup::MenuFontNamed(m_Settings.menuFont);
        if (font != nullptr && (font->file == nullptr ? m_Rml.EnsureFont(font->name)
                                                      : m_Rml.EnsureFontFile(font->name, headsup::WindowsFontPath(font->file))))
            host.textFont = font->name;
        host.menuFonts = m_MenuFonts;
#ifdef HEADSUP_DEV
        host.developer = true;
        if (m_WindowFile != nullptr) host.layout = &m_WindowFileView;
        if (const std::vector<headsup::PageName> extras = headsup::dev::SettingsPages(); !extras.empty())
        {
            m_ExtraLayout = headsup::WithExtraPages(*host.layout, extras, m_ExtraPages);
            host.layout   = &m_ExtraLayout;
        }
#endif
        return host;
    }

#ifdef HEADSUP_DEV
    std::string WindowFilePath() { return OwnFolder(kConfigFolder) + "\\" + kWindowFile; }

    // Takes config/headsup/settings_window.json as the window's layout when it is of this build's version, and the
    // built-in one when there is none or it does not fit. said: a line in the chat however it went.
    void ReadWindowFile(bool said)
    {
        const std::string path = WindowFilePath();
        std::ifstream in(path, std::ios::binary);
        m_WindowFile.reset();
        if (!in)
        {
            if (said) Print("no " + path + "; the window is the built-in one");
            return;
        }
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto read = std::make_unique<headsup::OwnedLayout>();
        if (const std::string problem = headsup::ReadWindowFile(text, headsup::kWindowLayout, headsup::kWindowFileVersion, *read);
            !problem.empty())
        {
            Print(std::string(kWindowFile) + ": " + problem + "; the window is the built-in one");
            return;
        }
        m_WindowFile     = std::move(read);
        m_WindowFileView = m_WindowFile->View();
        if (said) Print("read " + path);
    }

    // Writes the built-in layout to config/headsup/settings_window.json, never over a file already there.
    void ExportWindowFile()
    {
        const std::string path = WindowFilePath();
        if (std::ifstream(path).good())
        {
            Print(path + " is already there; move it away to export again");
            return;
        }
        std::ofstream out(path, std::ios::binary);
        out.write(headsup::kWindowFileText.data(), static_cast<std::streamsize>(headsup::kWindowFileText.size()));
        Print(out ? "wrote " + path : "could not write " + path);
    }
#endif

#ifdef HEADSUP_DEV
    // /hu play click X Y [right] | move X Y | drag X Y TOX TOY | wheel X Y NOTCHES | key NAME | type TEXT
    // Points are the back buffer's pixels; a wheel turns toward the user for positive notches.
    void Play(const std::vector<std::string>& args, const char* command)
    {
        constexpr int kDragSteps  = 6;
        constexpr int kWheelDelta = 120;
        constexpr uint32_t kUp    = 0xC0000001; // a key message's flags as the key goes up
        static const std::unordered_map<std::string, uint32_t> kKeys = {{"enter", VK_RETURN}, {"escape", VK_ESCAPE},
            {"tab", VK_TAB}, {"backspace", VK_BACK}, {"delete", VK_DELETE}, {"left", VK_LEFT}, {"right", VK_RIGHT},
            {"up", VK_UP}, {"down", VK_DOWN}, {"home", VK_HOME}, {"end", VK_END}, {"space", VK_SPACE}, {"a", 'A'}};
        auto number = [&](size_t at) { return at < args.size() ? headsup::NumberIn(args[at]).value_or(0.0f) : 0.0f; };
        auto at = [&](float x, float y) {
            return MAKELPARAM(static_cast<int>(x / g_BarScaleX), static_cast<int>(y / g_BarScaleY));
        };
        auto mouse = [&](uint32_t message, float x, float y, WPARAM wParam = 0) {
            m_Played.push_back(PlayedInput{false, message, wParam, at(x, y)});
        };
        std::string what = args.size() > 2 ? args[2] : "";
        float x = number(3), y = number(4);
        float toX = number(5), toY = number(6);
        // id NAME clicks the settings window's control of that id, and id NAME NAME drags the first onto the second.
        if (what == "id" && args.size() > 3)
        {
            // Both ends scrolled into view before either is placed: the second scroll would move the first.
            if (args.size() > 4) m_RmlMenu.CenterOf(args[4]);
            m_RmlMenu.CenterOf(args[3]);
            const std::optional<Rml::Vector2f> from = m_RmlMenu.CenterOf(args[3], false);
            const std::optional<Rml::Vector2f> to   = args.size() > 4 ? m_RmlMenu.CenterOf(args[4], false) : std::nullopt;
            if (!from || (args.size() > 4 && !to))
            {
                Print("/hu play id: the settings window has no such control.");
                return;
            }
            what = to ? "drag" : "click";
            x = from->x, y = from->y;
            if (to) toX = to->x, toY = to->y;
        }
        if (what == "move")
            mouse(WM_MOUSEMOVE, x, y);
        else if (what == "click")
        {
            const bool right = args.size() > 5 && args[5] == "right" && args[2] == "click";
            mouse(WM_MOUSEMOVE, x, y);
            mouse(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, x, y, right ? MK_RBUTTON : MK_LBUTTON);
            mouse(right ? WM_RBUTTONUP : WM_LBUTTONUP, x, y);
        }
        else if (what == "drag")
        {
            mouse(WM_MOUSEMOVE, x, y);
            mouse(WM_LBUTTONDOWN, x, y, MK_LBUTTON);
            for (int step = 1; step <= kDragSteps; ++step)
            {
                const float share = static_cast<float>(step) / kDragSteps;
                mouse(WM_MOUSEMOVE, x + (toX - x) * share, y + (toY - y) * share, MK_LBUTTON);
            }
            mouse(WM_LBUTTONUP, toX, toY);
        }
        else if (what == "wheel")
        {
            mouse(WM_MOUSEMOVE, x, y);
            mouse(WM_MOUSEWHEEL, x, y, MAKEWPARAM(0, static_cast<int16_t>(-number(5) * kWheelDelta)));
        }
        else if (what == "key" && args.size() > 3 && kKeys.count(args[3]) != 0)
        {
            m_Played.push_back(PlayedInput{true, 0, kKeys.at(args[3]), 1});
            m_Played.push_back(PlayedInput{true, 0, kKeys.at(args[3]), static_cast<LPARAM>(kUp)});
        }
        else if (what == "theme" || what == "height" || what == "seps" || what == "moves")
        {
            // A bar setting by number, saved as a change in the window is.
            const int value = static_cast<int>(number(3));
            if (what == "moves") m_Settings.shiftVanillaUi = value != 0;
            if (what == "theme") m_Settings.barTheme = static_cast<headsup::BarTheme>(value);
            if (what == "height") m_Settings.barHeight = value;
            if (what == "seps") m_Settings.panelSeparators = value;
            m_Settings          = headsup::Clamp(m_Settings);
            m_SettingsChangedAt = Now();
        }
        else if (what == "type" && m_Rml.Running())
        {
            // The text as typed, which the lower-cased arguments have lost.
            const char* text = std::strstr(command, " type ");
            if (text == nullptr) text = std::strstr(command, " TYPE ");
            if (text != nullptr) m_Rml.Overlay()->ProcessTextInput(Rml::String(text + std::strlen(" type ")));
        }
        else
            Print("/hu play: click X Y [right], move X Y, drag X Y TOX TOY, wheel X Y NOTCHES, key NAME, type TEXT, id NAME [NAME].");
    }
#endif

    void DrawBar()
    {
        m_Rml.RenderBar();
        // Without Present hooked nothing draws over ImGui: the overlay goes under it, with the bar.
        if (g_PresentSlot == nullptr)
        {
            DrawCase();
            m_Rml.RenderOverlay();
        }
    }

    // Where and with what you fish, as the server reads it: its y is your height, the client's Z.
    headsup::Angler AnglerNow() const
    {
        IMemoryManager* memory = m_AshitaCore->GetMemoryManager();
        IEntity* entity        = memory->GetEntity();
        const Ashita::FFXI::player_t* raw = memory->GetPlayer()->GetRawStructure();
        const headsup::VanaTime moon      = headsup::VanaAt(UnixMsOf(std::chrono::system_clock::now()));
        return headsup::Angler{static_cast<uint16_t>(memory->GetParty()->GetMemberZone(0)), entity->GetLocalPositionX(m_SelfIndex),
            entity->GetLocalPositionZ(m_SelfIndex), entity->GetLocalPositionY(m_SelfIndex), EquippedItem(headsup::kRodSlot),
            EquippedItem(headsup::kBaitSlot), raw != nullptr ? raw->CraftSkills.Fishing.GetSkill() : 0,
            headsup::FishingMoon(moon.moonPercent, moon.moonDirection)};
    }

    std::vector<headsup::PoolEntry> PoolNow(const headsup::Angler& angler) const
    {
        IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
        return headsup::CatchPool(angler, [player](uint16_t key) { return player->HasKeyItem(key); });
    }

    headsup::CaseSpot CaseSpotNow()
    {
        return headsup::CasePlace(m_Settings.fishCaseAcross, m_Settings.fishCaseDown, m_Settings.fishCaseScale,
            static_cast<float>(m_Names.BackBufferWidth()), static_cast<float>(m_Names.BackBufferHeight()));
    }

    // Its icons and texts for the size it shows at; a refused picture is said once and keeps the Case off until a reload.
    bool PrepareCase(const headsup::CaseRun& run, float unit)
    {
        const uint16_t caught = run.tiles[headsup::kCaseWinner];
        const char* name      = ItemName(caught);
        if (m_CaseRender.Prepare(m_Device, run, name != nullptr ? name : "", headsup::CaseSkillLine(caught), unit,
                [](uint16_t item) { return ItemPicture(item); }))
            return true;
        Print(kCaseRefused);
        m_CaseRefused = true;
        m_Case.reset();
        m_CaseSound.Stop();
        return false;
    }

    // A new Case in place of any playing.
    void StartCase(uint16_t caught, const headsup::Angler& angler)
    {
        if (!m_Settings.enabled || !m_Settings.fishCase || m_Device == nullptr || m_CaseRefused) return;
        headsup::CaseRun run = headsup::SpinCase(caught, PoolNow(angler), static_cast<uint32_t>(Now() * kSeedsPerSecond));
        const float unit     = CaseSpotNow().unit;
        if (!PrepareCase(run, unit)) return;
        m_CaseSound.Play(headsup::ClickTrack(headsup::CaseClicks(run, headsup::kCaseSeconds), headsup::kCaseSeconds), headsup::kClickRate);
        m_Case = CasePlay{std::move(run), Now(), headsup::kCaseSeconds, unit};
    }

    void DrawCase()
    {
        if (!m_Case || m_Screenshot || m_Device == nullptr) return;
        const headsup::CaseSpot spot = CaseSpotNow();
        if (spot.unit != m_Case->unit)
        {
            if (!PrepareCase(m_Case->run, spot.unit)) return;
            m_Case->unit = spot.unit;
        }
        m_CaseRender.Draw(m_Device, headsup::CaseFrame(m_Case->run, static_cast<float>(Now() - m_Case->started), m_Case->length, spot,
                                        static_cast<float>(m_Names.BackBufferWidth()), static_cast<float>(m_Names.BackBufferHeight()),
                                        m_Settings.fishCaseBackground, m_CaseRender.Words()));
    }

    bool PlayerLoaded() const
    {
        return m_AshitaCore->GetMemoryManager()->GetPlayer()->GetIsZoning() == 0 && !m_GameState.Loading();
    }

    // Ashita's nation is 0 for San d'Oria to 2 for Windurst, and 0 while your data loads, so it is kept from before.
    headsup::Nation NationNow()
    {
        if (PlayerLoaded())
            m_Nation = static_cast<headsup::Nation>(m_AshitaCore->GetMemoryManager()->GetPlayer()->GetNation() + 1);
        return m_Nation;
    }

    // RmlUi starts once the back buffer's size is known, and follows it after.
    void StartRml()
    {
        const int width  = static_cast<int>(m_Names.BackBufferWidth());
        const int height = static_cast<int>(m_Names.BackBufferHeight());
        if (width <= 0 || height <= 0 || m_Device == nullptr) return;
        if (m_Rml.Running())
        {
            m_Rml.Resize(width, height);
            if (const std::string failure = m_Rml.TakeFailure(); !failure.empty()) Note("RmlUi: " + failure + ".");
            return;
        }
        if (std::exchange(m_RmlTried, true)) return;
        const bool started = m_Rml.Start(m_Device, width, height,
            [this](const std::string& line) { Note("RmlUi: " + line); },
            [this](const std::string& name) {
                if (std::optional<headsup::Image> piece = headsup::SkinImage(m_WindowSkins, name)) return piece;
                if (std::optional<headsup::Image> picture = headsup::GamePictureImage(m_PlayOnlineIcons, m_NationCrests, name)) return picture;
#ifdef HEADSUP_DEV
                if (std::optional<headsup::Image> extra = headsup::dev::Picture(name)) return extra;
#endif
                if (const std::optional<uint16_t> item = headsup::ItemOfSource(name)) return ItemPicture(*item);
                if (std::optional<headsup::Image> status = headsup::StatusImage(name, GameStatusIcon)) return status;
                return headsup::HostImage(name);
            });
        if (!started) Print("RmlUi did not start: the widget panel and the settings window are off until HeadsUp reloads.");
        else
            m_Rml.SetLivePicture(headsup::kSetupPicture, headsup::SetupPreview::kWidth, headsup::SetupPreview::kHeight,
                [this] { return m_SetupPreview.Picture(); });
    }


    std::string OwnFolder(const char* ashitaFolder)
    {
        const std::string parent = std::string(m_AshitaCore->GetInstallPath()) + ashitaFolder;
        CreateDirectoryA(parent.c_str(), nullptr);
        const std::string folder = parent + "\\" + kFolder;
        CreateDirectoryA(folder.c_str(), nullptr);
        return folder;
    }

    std::string ConfigPath(std::string_view name) { return OwnFolder(kConfigFolder) + "\\" + std::string(name); }

    std::string CursorsFolder() { return ConfigPath(kCursorsFolder) + "\\"; }
    std::string ThemesFolder() { return ConfigPath(kThemesFolder) + "\\"; }

    // The names of the files in one of HeadsUp's own folders, which is made if it is not there.
    static std::vector<std::string> FolderEntries(const std::string& folder)
    {
        CreateDirectoryA(folder.c_str(), nullptr);
        std::vector<std::string> entries;
        WIN32_FIND_DATAA found{};
        const HANDLE search = FindFirstFileA((folder + "*").c_str(), &found);
        if (search != INVALID_HANDLE_VALUE)
        {
            do
                if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) entries.emplace_back(found.cFileName);
            while (FindNextFileA(search, &found) != 0);
            FindClose(search);
        }
        return entries;
    }

    std::string OutpostsPath() { return ConfigPath(kOutpostsFile); }
    std::string DedicationPath() { return ConfigPath(kDedicationFile); }
    std::string CraftSkillsPath() { return ConfigPath(kCraftSkillsFile); }
    std::string TurnInsPath() { return ConfigPath(kTurnInsFile); }

    // The saved turn-ins at first, a fetch's answer as it comes, and a fetch when the day has moved on from the one
    // kept, never sooner than kTurnInsRetry after one that got no answer or kTurnInsSameRetry after yesterday's again.
    void KeepTurnIns(int64_t unixMs, double now)
    {
        if (!std::exchange(m_TurnInsRead, true))
        {
            if (const std::optional<headsup::SavedGuildPatterns> saved = headsup::ReadGuildPatternsFile(ReadText(TurnInsPath())))
                if (std::optional<headsup::GuildPatterns> read = headsup::ReadGuildPatterns(saved->json))
                {
                    m_TurnIns    = std::move(read);
                    m_TurnInsDay = saved->day;
                }
        }
        if (const std::optional<headsup::WebGet::Answer> answer = m_TurnInFetch.Take())
        {
            std::optional<headsup::GuildPatterns> read = answer->ok ? headsup::ReadGuildPatterns(answer->body) : std::nullopt;
            m_TurnInsFailed = !read;
            const std::optional<int64_t> day = read ? headsup::GuildPatternsDayOf(read->pattern,
                m_TurnInsAsked.value_or(unixMs), m_TurnInsDay, m_TurnIns ? m_TurnIns->pattern : 0) : std::nullopt;
            if (day)
            {
                m_TurnIns    = std::move(read);
                m_TurnInsDay = day;
                if (!WriteText(TurnInsPath(), headsup::GuildPatternsFile(*day, answer->body))) Note("could not save the guild turn-ins to " + TurnInsPath() + ".");
            }
            else
                m_TurnInsRetry = now + (read ? kTurnInsSameRetry : kTurnInsRetry);
            m_TurnInsAsked.reset();
        }
        if (!m_TurnInsAsked && headsup::GuildPatternsDue(m_TurnInsDay, unixMs) && now >= m_TurnInsRetry)
        {
            m_TurnInFetch.Start(headsup::kGuildPatternsHost, headsup::kGuildPatternsPath);
            m_TurnInsAsked = unixMs;
        }
    }

    // Takes a fetch's answer, keeping the version known when the answer reads as no release, and fetches again every
    // kUpdateCheckSeconds.
    void KeepUpdate(double now)
    {
        if (const std::optional<headsup::WebGet::Answer> answer = m_UpdateFetch.Take(); answer && answer->ok)
            if (const std::optional<std::string> version = headsup::ReleaseVersion(answer->body))
                m_Update = headsup::NewerVersion(*version, kVersion) ? *version : std::string();
        if (now >= m_UpdateCheckAt)
        {
            m_UpdateFetch.Start(headsup::kReleaseHost, headsup::kReleasePath);
            m_UpdateCheckAt = now + headsup::kUpdateCheckSeconds;
        }
    }

    headsup::FriendsIncluded& Included()
    {
        if (!m_FriendsIncluded) m_FriendsIncluded = headsup::IncludedFrom(ReadText(ConfigPath(kIncludedFile)));
        return *m_FriendsIncluded;
    }

    // No message says the pointer left the game's window, so Windows' own pointer says whether it is still over it.
    bool PointerOverGame() const
    {
        POINT screen{}, at{};
        RECT client{};
        if (!GetCursorPos(&screen) || WindowFromPoint(screen) != g_GameWindow || !GetClientRect(g_GameWindow, &client))
            return false;
        at = screen;
        return ScreenToClient(g_GameWindow, &at) && PtInRect(&client, at);
    }

    // A notification, and its sound when it has one and its kind's wait is over.
    void Notify(headsup::NoticeKind kind, std::string name, bool test, double now, std::string aka = {})
    {
        m_Notices.Add(kind, std::move(name), test, std::move(aka));
        if (headsup::NoticeSoundOf(m_Settings, kind) != headsup::kNoSound && m_NoticeWaits.Due(kind, now)) PlayNotice(kind);
    }

    void PlayNotice(headsup::NoticeKind kind)
    {
        const int choice = headsup::NoticeSoundOf(m_Settings, kind);
        if (choice == headsup::kNoSound) return;
        auto [at, fresh] = m_NoticeSounds.try_emplace(choice);
        if (fresh)
        {
            if (choice == headsup::kChimeSound) at->second = headsup::SoundFromWav(headsup::ChimeWav());
            else if (const std::optional<std::string> file = headsup::NoticeSoundFile(choice))
            {
                std::string failure;
                if (const std::optional<std::vector<uint8_t>> bytes = GameFileBytes(*file, failure))
                    at->second = headsup::SoundFromSpw(*bytes);
                if (!at->second)
                    Note("the sound " + *file + " could not be played" + (failure.empty() ? "" : " (" + failure + ")") + ".");
            }
        }
        if (at->second) m_NoticeSound.Play(headsup::AtVolume(at->second->stereo, headsup::NoticeVolumeOf(m_Settings, kind)), at->second->rate);
    }

    headsup::OutpostFile& Outposts()
    {
        if (!m_Outposts)
        {
            m_Outposts = headsup::OutpostFileFrom(ReadText(OutpostsPath()));
        }
        return *m_Outposts;
    }

    // A conquest overseer's event in this zone: what it tells of your supply runs is kept, for every load after.
    void HeardOverseer(const headsup::GuardEvent& event)
    {
        const uint32_t character = m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberServerId(0);
        const headsup::ZoneRecord* zone = headsup::KnownZone(m_Zone);
        if (character == 0 || zone == nullptr || !Outposts()[character].Heard(event, zone->region)) return;
        if (!WriteText(OutpostsPath(), headsup::OutpostFileText(Outposts()))) Note("could not save the supply runs to " + OutpostsPath() + ".");
    }

    void ScanThemes() { m_ThemeFiles = headsup::FolderFileNames(FolderEntries(ThemesFolder()), headsup::kThemeExtensions); }

    std::string ThemePath(const std::string& name) { return ThemesFolder() + name + headsup::kThemeExtensions[0]; }

    // Writes the custom theme in use to its file when it changed since it was read or written last.
    void SaveCustomTheme()
    {
        if (m_Settings.barTheme != headsup::BarTheme::Custom) return;
        const std::pair<std::string, headsup::BarPalette> now{m_Settings.customThemeName, m_Settings.customPalette};
        if (m_ThemeWritten == now) return;
        const std::string path = ThemePath(now.first);
        if (!WriteText(path, headsup::ThemeFileText(now.second)))
        {
            Print("could not save the theme " + path + ".");
            return;
        }
        m_ThemeWritten = now;
        if (std::ranges::find(m_ThemeFiles, now.first) == m_ThemeFiles.end()) ScanThemes();
    }

    // Makes a saved theme the custom theme in use; false when the file gave no theme.
    bool LoadTheme(const std::string& name)
    {
        const std::string path = ThemePath(name);
        const std::optional<headsup::BarPalette> palette = headsup::PaletteFromThemeFile(ReadText(path));
        if (!palette)
        {
            Print("could not read a theme from " + path + ".");
            return false;
        }
        m_Settings.customPalette   = *palette;
        m_Settings.customThemeName = name;
        m_Settings.barTheme        = headsup::BarTheme::Custom;
        m_ThemeWritten             = {name, *palette};
        return true;
    }

    // Gives the custom theme in use a new name: its file is written under it and the old one goes.
    bool RenameTheme(const std::string& name)
    {
        const std::string was = ThemePath(m_Settings.customThemeName);
        if (!WriteText(ThemePath(name), headsup::ThemeFileText(m_Settings.customPalette)))
        {
            Print("could not save the theme " + ThemePath(name) + ".");
            return false;
        }
        DeleteFileA(was.c_str());
        m_Settings.customThemeName = name;
        m_ThemeWritten             = {name, m_Settings.customPalette};
        ScanThemes();
        return true;
    }

    void ScanCursors()
    {
        const std::vector<std::string> entries = FolderEntries(CursorsFolder());
        m_CursorFiles = headsup::FolderFileNames(entries, headsup::kCursorExtensions);
        m_CursorFileRead.reset(); // a file that could not be read may have been put right since
        m_PointerFailure.clear();
    }

    // The frames of the first file of the cursors folder by this name that has any, in the order of the cursor
    // extensions; a missing or oversized file is passed over unread.
    std::vector<headsup::CursorFrame> CursorFileFrames(const std::string& name)
    {
        for (const char* extension : headsup::kCursorExtensions)
        {
            std::string problem;
            const std::optional<std::vector<uint8_t>> bytes = ReadBytes(CursorsFolder() + name + extension, headsup::kMaxCursorFileBytes, problem);
            if (!bytes) continue;
            if (std::vector<headsup::CursorFrame> frames = headsup::ReadCursorFile(bytes->data(), bytes->size()); !frames.empty())
                return frames;
        }
        return {};
    }

    // The File cursor's picture, read when the settings come to name another file.
    void LoadCursorFile()
    {
        const bool wanted = m_Settings.cursorStyle == headsup::CursorStyle::File;
        if (!wanted || m_CursorFileRead == m_Settings.cursorFile) return;
        m_CursorFileRead = m_Settings.cursorFile;
        std::optional<headsup::Image> picture = headsup::CursorFilePicture(CursorFileFrames(m_Settings.cursorFile));
        if (!picture) Note("could not read the cursor " + m_Settings.cursorFile + " in " + CursorsFolder() + "; the feather stands in for it");
        m_SetupPreview.Plates().SetCursorFile(picture);
        m_Nameplates.SetCursorFile(std::move(picture));
    }

    std::FILE* OpenLog(const char* prefix, std::string& path)
    {
        char stamp[32];
        const std::time_t now = std::time(nullptr);
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
        path           = OwnFolder(kLogsFolder) + "\\" + prefix + "-" + stamp + ".txt";
        std::FILE* out = std::fopen(path.c_str(), "w");
        if (out == nullptr) Print("could not write " + path + "; nothing was recorded");
        return out;
    }

    // Ashita's configuration manager takes the settings file's path inside its config folder.
    // A developer's build takes a settings file from HEADSUP_SETTINGS in the game's environment, so a test client
    // changes a copy and not the files the player's own game reads; it has no profiles then.
    static const char* DevSettings()
    {
#ifdef HEADSUP_DEV
        const char* name = std::getenv("HEADSUP_SETTINGS");
        if (name != nullptr && *name != '\0') return name;
#endif
        return nullptr;
    }
    static bool ProfilesOn() { return DevSettings() == nullptr; }
    static std::string ProfileName(const std::string& profile)
    {
        return std::string(headsup::kProfilesFolder) + "/" + profile + headsup::kProfileSuffix;
    }
    // The settings file's name inside HeadsUp's config folder: the profile's, or settings.ini before there is one.
    std::string SettingsName() const
    {
        if (const char* dev = DevSettings()) return dev;
        return m_Profile.empty() ? kSettingsFile : ProfileName(m_Profile);
    }
    std::string ProfileFile(const std::string& profile) { return ConfigPath(ProfileName(profile)); }
    static bool Exists(const std::string& path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

    // The file's bytes; none for one that is missing or cannot be read.
    static std::string ReadText(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    // The file made anew with the text; false when it could not be written.
    static bool WriteText(const std::string& path, std::string_view text)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        return static_cast<bool>(out.flush());
    }

    // The file's bytes, at most max of them. None for a missing or empty file, and none with the problem said for one
    // too large or that could not be read.
    static std::optional<std::vector<uint8_t>> ReadBytes(const std::string& path, uint64_t max, std::string& problem)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        const std::streamoff size = in.tellg();
        if (!in || size <= 0) return std::nullopt;
        if (static_cast<uint64_t>(size) > max)
        {
            problem = "it is too large";
            return std::nullopt;
        }
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        in.seekg(0);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), size))
        {
            problem = "it could not be read";
            return std::nullopt;
        }
        return bytes;
    }

    void ScanProfiles()
    {
        m_ProfileNames = headsup::ProfileNames(FolderEntries(ConfigPath(headsup::kProfilesFolder) + "\\"));
    }

    void WriteCharacterProfiles()
    {
        if (!WriteText(ConfigPath(headsup::kCharactersFile), headsup::CharacterProfilesText(m_CharacterProfiles))) Print("could not write " + std::string(headsup::kCharactersFile) + "; profiles are picked again next time.");
    }

    // What changed, written while Save Automatically is on; off, it waits for Save.
    void SavePending()
    {
        if (m_Settings.autoSave && (m_SettingsChangedAt || m_SavedKeys.Unwritten())) SaveSettings();
    }

    // Your settings now written as a profile of this name, over nothing: false when it is there already or the
    // settings could not be read or written.
    bool CopySettingsTo(const std::string& profile)
    {
        const std::string path = ProfileFile(profile);
        std::string text;
        return !Exists(path) && ReadSettingsFile(text) && WriteText(path, text);
    }

    // The character uses this profile from now on: your settings saved to the one before, then this one's loaded.
    void UseProfile(const std::string& profile)
    {
        if (!m_Character.empty()) m_CharacterProfiles.byCharacter[m_Character] = profile;
        m_CharacterProfiles.last = profile;
        WriteCharacterProfiles();
        if (profile == m_Profile) return;
        SavePending();
        m_Profile = profile;
        LoadSettings();
        ScanProfiles();
        Print("using the profile " + profile + ".");
    }

    // A character logged in: their profile, or one named for them made from your settings now.
    void CharacterIn(const std::string& character)
    {
        m_Character     = character;
        const auto used = m_CharacterProfiles.byCharacter.find(character);
        const std::string profile = used != m_CharacterProfiles.byCharacter.end() ? used->second : character;
        if (!Exists(ProfileFile(profile))) CopySettingsTo(profile);
        UseProfile(profile);
    }

    void NewProfile(const std::string& name)
    {
        SavePending();
        if (!CopySettingsTo(name))
        {
            Print("could not make the profile " + name + ".");
            return;
        }
        UseProfile(name);
    }

    void RenameCurrentProfile(const std::string& name)
    {
        if (m_Profile.empty() || Exists(ProfileFile(name))) return;
        SavePending();
        if (MoveFileExA(ProfileFile(m_Profile).c_str(), ProfileFile(name).c_str(), MOVEFILE_WRITE_THROUGH) == 0)
        {
            Print("could not rename the profile " + m_Profile + ".");
            return;
        }
        headsup::RenameProfile(m_CharacterProfiles, m_Profile, name);
        WriteCharacterProfiles();
        m_Profile = name;
        LoadSettings(); // Ashita's copy of the file is under its old path
        ScanProfiles();
    }

    void DeleteProfile(const std::string& name)
    {
        if (name == m_Profile) return;
        if (DeleteFileA(ProfileFile(name).c_str()) == 0) Print("could not delete the profile " + name + ".");
        headsup::ForgetProfile(m_CharacterProfiles, name);
        WriteCharacterProfiles();
        ScanProfiles();
    }
    std::string SettingsPath() const { return std::string(kFolder) + "/" + SettingsName(); }
    std::string SettingsFile() { return ConfigPath(SettingsName()); }

    void LoadSettings()
    {
        IConfigurationManager* config = m_AshitaCore->GetConfigurationManager();
        const std::string file        = SettingsFile();
        // Ashita keeps a loaded file's values after the plugin unloads: without this, a file deleted since would load
        // as it was. A missing file is fine: every value keeps its default.
        config->Delete(kConfigAlias);
        if (const bool missing = !Exists(file); !config->Load(kConfigAlias, SettingsPath().c_str()) && !missing)
            Print("could not read " + file + "; using the defaults, which a change in the menu will write into that file");
        m_Settings    = m_SavedKeys.Load();
        m_AutoSaveWas = m_Settings.autoSave;
        if (m_SavedKeys.Outdated()) m_SettingsChangedAt = Now();
    }

    // The settings file's bytes: none for a missing file. False for one that cannot be read or is too large.
    bool ReadSettingsFile(std::string& text)
    {
        const std::string path = SettingsFile();
        std::FILE* in          = std::fopen(path.c_str(), "rb");
        if (in == nullptr) return !Exists(path);
        const long size = std::fseek(in, 0, SEEK_END) == 0 ? std::ftell(in) : -1;
        const bool fits = size >= 0 && size <= kMaxSettingsBytes && std::fseek(in, 0, SEEK_SET) == 0;
        if (fits) text.resize(static_cast<size_t>(size));
        const bool read = fits && std::fread(text.data(), 1, text.size(), in) == text.size();
        std::fclose(in);
        return read;
    }

    bool FileHolds(const std::vector<headsup::KeyText>& keys)
    {
        std::string text;
        return ReadSettingsFile(text) && headsup::HoldsIniValues(text, kSection, keys);
    }

    // The file with the keys set, written whole beside it under this process's own name, flushed to disk and put in
    // its place in one step.
    bool WriteSettingsFile(const std::vector<headsup::KeyText>& keys)
    {
        std::string text;
        if (!ReadSettingsFile(text)) return false;
        const std::string next = headsup::WithIniValues(text, kSection, keys);
        const std::string path  = SettingsFile();
        const std::string fresh = path + "." + std::to_string(GetCurrentProcessId()) + kNewFileSuffix;
        // Over one this process left at an earlier save, and never another client's.
        const HANDLE out =
            CreateFileA(fresh.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE) return false;
        DWORD wrote        = 0;
        const bool flushed = WriteFile(out, next.data(), static_cast<DWORD>(next.size()), &wrote, nullptr) != 0 &&
                             wrote == next.size() && FlushFileBuffers(out) != 0;
        if (CloseHandle(out) != 0 && flushed &&
            MoveFileExA(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0)
            return true;
        DeleteFileA(fresh.c_str());
        return false;
    }

    // Before Setup runs again: the settings file copied beside it, named for now.
    void BackUpSettings()
    {
        std::string text;
        if (!ReadSettingsFile(text) || text.empty())
        {
            Print("Setup could not save your settings first: HeadsUp could not read " + SettingsFile() + ". Cancel still puts them back while the game runs.");
            return;
        }
        SYSTEMTIME t{};
        GetLocalTime(&t);
        const std::string name = headsup::SetupBackupName({t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond},
            [&](const std::string& file) { return Exists(ConfigPath(file)); });
        const std::string path = ConfigPath(name);
        if (!WriteText(path, text))
        {
            Print("Setup could not save your settings to " + path + ". Cancel still puts them back while the game runs.");
            return;
        }
        Print("Your settings were saved to " + name + " in config/headsup. To put them back later, unload HeadsUp and copy it over " + SettingsName() + ".");
    }

    void SaveSettings()
    {
        const double before = Now();
        SaveCustomTheme();
        const std::vector<headsup::KeyText>& keys = m_SavedKeys.Save(m_Settings);
        m_LastSaveKeys                            = keys.size();
        if (!keys.empty())
        {
            // Ashita's set has already written each key into a file that loaded, and its Save cannot report a failed
            // write: the file is read back, and written here when it lacks them, as a new install's does.
            const bool held                  = FileHolds(keys) || (WriteSettingsFile(keys) && FileHolds(keys));
            const headsup::SaveNotice notice = m_SavedKeys.ReadBack(held);
            if (notice == headsup::SaveNotice::Failed)
                Print("could not save " + SettingsFile() + "; the change lasts until Ashita closes");
            if (notice == headsup::SaveNotice::Saved)
                Print("saved " + SettingsFile() + ", with the changes it could not take before");
        }
        m_LastSaveMs        = (Now() - before) * 1000.0;
        m_SettingsChangedAt = std::nullopt;
    }

    static int64_t UnixMsOf(std::chrono::system_clock::time_point clock)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(clock.time_since_epoch()).count();
    }

    double Now() const
    {
        LARGE_INTEGER counter;
        QueryPerformanceCounter(&counter);
        return m_QpcFrequency.QuadPart != 0 ? static_cast<double>(counter.QuadPart) / static_cast<double>(m_QpcFrequency.QuadPart) : 0.0;
    }

    void MeasureFrame()
    {
        const double now = Now();
        if (m_LastPresent > 0.0)
        {
            const double ms = (now - m_LastPresent) * 1000.0;
            m_FrameMs       = m_FrameMs == 0.0 ? ms : m_FrameMs + (ms - m_FrameMs) * kFrameTimeWeight;
            m_FrameStats.Add(now, ms);
        }
        m_LastPresent = now;
    }

    // A player's status from the game's memory, known at once, with what only the packets carry once seen.
    std::optional<headsup::PlayerStatus> CurrentStatus(IEntity* entity, uint16_t index, headsup::EntityKind kind)
    {
        if (kind != headsup::EntityKind::Player) return std::nullopt;
        const headsup::PlayerStatus memory = headsup::StatusFromRender(entity->GetRenderFlags1(index), entity->GetRenderFlags2(index),
            entity->GetLinkshellColor(index));
        headsup::PlayerStatus status = headsup::WithPacketStatus(memory, m_GameState.PlayerStatusOf(index, m_SelfIndex));
        status.levelSync             = m_GameState.SyncOf(index).synced || m_BuffSynced.count(index) != 0;
        return status;
    }

    // Each frame, as the window moves, resizes and gains or loses the focus. Windows may drop a clip on its own
    // (another window's, a focus change), so it is checked against the clip now and made again. Unseen under Wine.
    void LockCursor(bool on)
    {
        RECT client{};
        POINT origin{};
        headsup::ScreenRect area;
        const bool focused = g_GameWindow != nullptr && GetForegroundWindow() == g_GameWindow;
        if (focused && GetClientRect(g_GameWindow, &client) && ClientToScreen(g_GameWindow, &origin))
            area = {origin.x, origin.y, origin.x + client.right, origin.y + client.bottom};
        RECT now{};
        if (!GetClipCursor(&now)) return;
        switch (headsup::CursorClipStep(on && focused, area, {now.left, now.top, now.right, now.bottom}, m_CursorClipped))
        {
        case headsup::ClipStep::Clip:
        {
            const RECT clip{area.left, area.top, area.right, area.bottom};
            m_CursorClipped = ClipCursor(&clip) != 0;
            break;
        }
        case headsup::ClipStep::Release:
            ClipCursor(nullptr);
            m_CursorClipped = false;
            break;
        case headsup::ClipStep::Keep: break;
        }
    }

    void UpdatePointer()
    {
        const bool wanted = headsup::PointerSwapped(m_Settings);
        const std::tuple<headsup::PointerIcon, std::string, int> pick{m_Settings.pointerIcon, m_Settings.pointerFile, m_Settings.pointerSize};
        if (!wanted || pick != m_PointerFor)
        {
            m_PointerFailure.clear();
            m_PointerFor = pick;
            if (m_Pointer.Running()) m_Pointer.Stop();
        }
        if (!wanted) return;
        if (!m_Pointer.Running() && m_PointerFailure.empty())
        {
            const headsup::PointerIcon icon = m_Settings.pointerIcon;
            m_PointerFailure = m_Pointer.Start(
                icon == headsup::PointerIcon::Vanilla ? std::nullopt
                : icon == headsup::PointerIcon::Chocobo ? std::optional(headsup::ChocoboPointer())
                                                        : std::optional(CursorFileFrames(m_Settings.pointerFile)),
                m_Settings.pointerSize);
            if (!m_PointerFailure.empty())
                Note("the mouse pointer is the game's, as " +
                     (icon == headsup::PointerIcon::Vanilla   ? std::string("its own at another size")
                      : icon == headsup::PointerIcon::Chocobo ? std::string("the chocobo")
                                                              : m_Settings.pointerFile + " in " + CursorsFolder()) +
                     " could not be shown: " + m_PointerFailure + ".");
        }
        m_Pointer.Animate();
    }

    static double Seconds(const FILETIME& time)
    {
        constexpr double kTicksPerSecond = 1e7; // FILETIME counts 100 ns
        return static_cast<double>((static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime) / kTicksPerSecond;
    }

    // The space walked a few regions a frame, and the process's size and processor time read once a second, while the
    // Memory widget shows; the meter is fed with its popup shut too, so it has a figure when the popup opens.
    void GatherMemory(double now, headsup::BarState& s, bool cpu)
    {
        m_SpaceWalk.Step(now, headsup::RegionAt, kQueriesPerFrame);
        if (m_Cpu.Wants(now))
        {
            FILETIME created{}, exited{}, kernel{}, user{};
            if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) m_Cpu.Add(now, Seconds(kernel) + Seconds(user));
            m_Mapped = headsup::VirtualSizeNow();
        }
        if (const std::optional<headsup::FreeSpace> space = m_SpaceWalk.Last(); space && m_Mapped)
            s.memory = headsup::MemoryOf(*space, *m_Mapped, m_UnderWine);
        if (cpu) s.cpuPercent = m_Cpu.Percent();
    }

    headsup::LinuxXIState LinuxXINow(double now)
    {
        const std::lock_guard lock(m_LinuxXILock);
        if (!m_LinuxXIAt || now - *m_LinuxXIAt >= kLinuxXIStaleSeconds) return {};
        return m_LinuxXI;
    }

    headsup::BarState BarStateNow(double now)
    {
        headsup::BarState s = BarStateRead(now);
        headsup::HoldWhileLoading(s, m_Held, PlayerLoaded(), m_GameState.SkillsSent());
        return s;
    }

    headsup::BarState BarStateRead(double now)
    {
        const headsup::BarNeeds needs = headsup::NeedsOf(m_Settings, m_BarInput.Shown());
        headsup::BarState s;
        s.weather = WeatherNow();
        s.owners   = m_GameState.Owners();
        s.shares   = m_GameState.Shares();
        s.homePoint  = m_AshitaCore->GetMemoryManager()->GetPlayer()->GetHomepoint();
        s.phTimers   = m_TimerLines;
        s.pickedTabs = &m_BarInput.PickedTabs();
        s.scrolled   = &m_BarInput.Scrolled();
        s.typed      = &m_BarInput.Typed();
        s.friends    = &m_FriendEntries;
        if (needs.conquest)
        {
            s.nation = NationNow();
            s.outposts = &Outposts()[m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberServerId(0)];
        }
        if (needs.unixTime || needs.localTime || needs.statuses)
        {
            const auto clock = std::chrono::system_clock::now();
            s.unixMs         = UnixMsOf(clock);
            const std::time_t seconds = std::chrono::system_clock::to_time_t(clock);
            if (const std::tm* local = needs.localTime ? std::localtime(&seconds) : nullptr; local != nullptr)
            {
                s.earthYear   = local->tm_year + 1900;
                s.earthMonth  = local->tm_mon + 1;
                s.earthDay    = local->tm_mday;
                s.earthHour   = local->tm_hour;
                s.earthMinute = local->tm_min;
                s.earthSecond = local->tm_sec;
            }
        }
        // Today's guild point turn-ins while World Info, a pop-out with its cards or a Guild Turn-in button shows: kept
        // for the day in Japan, fetched again just after its reset, and none shown until then.
        if (headsup::TurnInsShown(m_Settings, m_BarInput.Shown()) && s.unixMs != 0)
        {
            KeepTurnIns(s.unixMs, now);
            s.turnIns       = m_TurnIns && m_TurnInsDay == headsup::JstDay(s.unixMs) ? &*m_TurnIns : nullptr;
            s.turnInsFailed = m_TurnInsFailed;
            s.crafts        = m_GameState.Crafts();
        }
        if (headsup::AnyCopyShown(m_Settings, headsup::BarWidget::Update))
        {
            KeepUpdate(now);
            s.update = m_Update;
        }
        if (needs.zone) s.zone = m_Zone;
        // Not during an event: at a dock two ships share, your own's departure plays while you still stand there, and
        // the other one is then the next to leave.
        if (needs.nearestShip && PlayerLoaded() && !m_Player.inEvent &&
            (m_NearestShipZone != m_Zone || now - m_NearestShipAt >= kNearestShipSeconds))
        {
            IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
            const headsup::WorldPoint you = headsup::FromEntityPosition(entity->GetLocalPositionX(m_SelfIndex),
                entity->GetLocalPositionY(m_SelfIndex), entity->GetLocalPositionZ(m_SelfIndex));
            if (const std::optional<size_t> found = headsup::NearestRoute(m_Zone, you, s.unixMs)) m_NearestRoute = found;
            m_NearestShipZone = m_Zone;
            m_NearestShipAt   = now;
        }
        s.nearestRoute = m_NearestRoute;
        if (needs.mapSquare && m_Zone != 0 && PlayerLoaded())
        {
            if (!std::exchange(m_MapSquareTried, true))
                if (const std::string failure = m_MapSquare.Find(); !failure.empty())
                    Note("the Zone widget shows no coordinates: " + failure + ".");
            s.mapSquare = m_MapSquare.Read();
        }
        if (needs.frames) s.frames = m_FrameStats.Report();
        if (needs.job)
        {
            IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
            IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
            const uint8_t mainLevel = player->GetJobLevel(player->GetMainJob());
            // When the sync target levels up, Phoenix sends the party's 0x0DD but no 0x061 until the next EXP, so
            // while synced your party slot has the level first (none while you are anonymous).
            const bool fromParty = headsup::LevelSyncInBuffs(player->GetBuffs()) && party->GetMemberMainJobLevel(0) != 0;
            const headsup::JobSample sample{player->GetMainJob(), mainLevel, player->GetSubJob(),
                headsup::SubLevelUnder(mainLevel, player->GetJobLevel(player->GetSubJob())),
                fromParty ? party->GetMemberMainJobLevel(0) : player->GetMainJobLevel(),
                fromParty ? party->GetMemberSubJobLevel(0) : player->GetSubJobLevel(), player->GetExpCurrent(),
                player->GetExpNeeded(), player->GetLimitPoints(), player->GetMeritPoints(), player->GetMeritPointsMax(),
                player->GetIsLimitModeEnabled()};
            m_Exp.Update(now, sample, party->GetMemberServerId(0));
            if (sample.mainJob != 0) s.job = headsup::JobReport{sample, m_Exp.PerHour(now), m_Chain.Now(now), m_Exp.Plot(now)};
        }
        if (needs.connection)
        {
            if (!m_CountersReadAt || now - *m_CountersReadAt >= headsup::kCounterSampling)
            {
                m_Counters         = NetCountersNow();
                m_PlayOnlineCounts = PlayOnlineNow();
                m_CountersReadAt   = now;
            }
            m_Connection.Frame(now, m_Counters);
            s.connection = m_Connection.Report(now, m_AshitaCore->GetMemoryManager()->GetPlayer()->GetIsZoning() != 0);
            s.connection->playOnline = m_PlayOnlineCounts;
        }
        if (needs.skills)
        {
            s.skills = SkillsInMemory();
            if (SkillTenthsAreYours()) // another character's would look known
            {
                s.skillTenths = m_SkillTenths.Tenths();
                s.latestSkill = m_SkillTenths.Latest();
            }
            const uint16_t weapon = EquippedItem(headsup::kMainSlot);
            const IItem* item     = weapon != 0 && g_Resources != nullptr ? g_Resources->GetItemById(weapon) : nullptr;
            s.mainWeaponSkill     = item != nullptr ? item->Skill : headsup::kSkillNone;
        }
        if (needs.party)
        {
            IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
            IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
            for (uint32_t m = 0; m < static_cast<uint32_t>(headsup::kPartySize); ++m)
            {
                if (party->GetMemberIsActive(m) == 0) continue;
                const char* name    = party->GetMemberName(m);
                const uint16_t zone = party->GetMemberZone(m);
                headsup::PartyMember member{name != nullptr ? name : "", party->GetMemberMainJob(m),
                    party->GetMemberMainJobLevel(m), party->GetMemberSubJob(m), party->GetMemberSubJobLevel(m),
                    party->GetMemberHP(m), party->GetMemberMP(m), party->GetMemberTP(m), party->GetMemberHPPercent(m),
                    party->GetMemberMPPercent(m), zone, zone == m_Zone};
                if (m == 0)
                {
                    member.hpMax = player->GetHPMax();
                    member.mpMax = player->GetMPMax();
                }
                else
                {
                    const std::optional<headsup::PartyMember>& was = m_PartySeen[m];
                    const bool same = was && was->name == member.name;
                    member.hpMax = headsup::PoolMax(member.hp, member.hpPercent, same ? was->hpMax : 0);
                    member.mpMax = headsup::PoolMax(member.mp, member.mpPercent, same ? was->mpMax : 0);
                }
                s.party[m] = std::move(member);
            }
            m_PartySeen  = s.party;
            s.partyLeads = (party->GetMemberFlagMask(0) & kPartyLeaderFlag) != 0;
            s.partyArmed = headsup::Armed(m_PartyArm, now);
        }
        std::vector<headsup::Fighter> fighters;
        bool alliance = false;
        if (needs.dps)
        {
            IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
            IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
            for (uint32_t m = 0; m < headsup::kPartyMembers; ++m)
            {
                if (party->GetMemberIsActive(m) == 0) continue;
                alliance             = alliance || m >= static_cast<uint32_t>(headsup::kPartySize);
                const char* name     = party->GetMemberName(m);
                const uint32_t index = party->GetMemberTargetIndex(m);
                const uint32_t pet   = index != 0 ? entity->GetPetTargetIndex(index) : 0;
                fighters.push_back({party->GetMemberServerId(m), pet != 0 ? entity->GetServerId(pet) : 0, name != nullptr ? name : ""});
            }
            s.damage = &m_DamageMeter;
        }
        m_DamageMeter.SetFighters(std::move(fighters), alliance);
        if (needs.fishing)
        {
            const Ashita::FFXI::player_t* raw = m_AshitaCore->GetMemoryManager()->GetPlayer()->GetRawStructure();
            s.angler        = AnglerNow();
            s.fishingCapped = raw != nullptr && raw->CraftSkills.Fishing.IsCapped();
            s.hasKeyItem    = HasKeyItem;
            s.itemName      = ItemName;
            s.legendaryRods = LegendaryRods();
#ifdef HEADSUP_DEV
            s.ahPrice = headsup::dev::PriceLookup();
#endif
        }
        if (needs.memory) GatherMemory(now, s, needs.cpu);
        if (needs.linuxxi) s.linuxxi = LinuxXINow(now);
        if (needs.statuses)
        {
            IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
            s.statuses = headsup::ActiveStatuses(player->GetBuffs(), player->GetStatusIcons(), player->GetStatusTimers(),
                s.unixMs);
        }
        if (needs.target)
        {
            s.target    = m_Tracker.FindIndex(m_CursorTargets.target);
            s.itemName  = ItemName;
            s.spellName = SpellName;
            s.knowsSpell = KnowsSpell;
            s.caster    = m_Player.caster;
            if (s.target != nullptr && s.target->kind == headsup::EntityKind::Mob)
                s.treasureHunter = std::max(YourTreasureHunter(), m_TreasureHunters.Of(s.target->serverId));
            if (needs.targetExp && s.target != nullptr && s.target->kind == headsup::EntityKind::Mob && s.target->alive)
                s.targetExp = TargetExpNow(*s.target, now);
        }
        if (s.target != nullptr)
            s.targetDistance = headsup::DistanceFromSquared(
                m_AshitaCore->GetMemoryManager()->GetEntity()->GetDistance(s.target->index));
        if (s.target != nullptr && s.target->serverId != 0)
            s.targetPhSeconds = m_PhTimers.SecondsLeft(s.target->serverId, now);
        if (s.target != nullptr && s.target->kind == headsup::EntityKind::Player)
            if (const headsup::PlayerCheck* check = m_GameState.PlayerCheckOf(s.target->serverId))
                s.targetCheck = *check;
        IInventory* inventory = m_AshitaCore->GetMemoryManager()->GetInventory();
        if (needs.strip)
        {
            s.strip = StripTextNow();
            if (const std::optional<int> bag = s.strip ? headsup::ContainerNamed(s.strip->caption) : std::nullopt)
            {
                const auto c = static_cast<uint32_t>(*bag);
                s.stripBag = headsup::BagOf(inventory->GetContainerCount(c), inventory->GetContainerCountMax(c));
            }
        }
        if (needs.gil)
        {
            s.nation     = NationNow(); // whose conquest points are yours
            s.currencies = m_GameState.Currencies(NationNow());
        }
        if (!needs.gil && needs.containers == 0) return s;
        const Ashita::FFXI::item_t* gil =
            needs.gil ? inventory->GetContainerItem(headsup::kInventory, headsup::kGilSlot) : nullptr;
        if (gil != nullptr) s.gil = headsup::GilOf(gil->Id, gil->Count);
        for (uint32_t c = 0; c < static_cast<uint32_t>(needs.containers); ++c)
            s.bags[c] = headsup::BagOf(inventory->GetContainerCount(c), inventory->GetContainerCountMax(c));
        return s;
    }

    void UpdateCursorTargets()
    {
        ITarget* target = m_AshitaCore->GetMemoryManager()->GetTarget();
        IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
        const Ashita::FFXI::targetwindow_t* window = target->GetRawStructureWindow();
        const auto held = [&](uint32_t slot) {
            return headsup::SlotTarget(target->GetTargetIndex(slot), target->GetIsActive(slot) != 0,
                target->GetIsModelActor(slot) != 0, entity->GetEntityMapSize());
        };
        const uint16_t slot0 = held(0);
        const bool picking =
            headsup::Picking(target->GetIsSubTargetActive() != 0, window != nullptr && window->m_Sub != 0, slot0);
        m_CursorTargets = headsup::TargetsFromSlots(picking, slot0, held(1), (target->GetLockedOnFlags() & kLockedOn) != 0);
        if (!picking) m_ArrowHook.ForgetPicked();
        uint32_t color = 0;
        if (picking)
            color = m_ArrowHook.CandidateColor(window,
                entity->GetActorPointer(m_AshitaCore->GetMemoryManager()->GetParty()->GetMemberTargetIndex(0)),
                m_CursorTargets.subTarget == headsup::kModelTarget ? 0 : entity->GetActorPointer(m_CursorTargets.subTarget));
        if (color == 0) color = m_ArrowHook.PickedColor();
        const std::optional<bool> outOfRange = picking ? headsup::PickedOutOfRange(color) : std::nullopt;
        m_CursorTargets.outOfRange           = outOfRange.value_or(false);
        m_CursorTargets.inRange              = outOfRange == false;
        m_CursorTargets.gameArrowsShown      = !m_ArrowHook.Running();
        PlaceCursorAnchors();
    }

    void PlaceCursorAnchors()
    {
        const Ashita::FFXI::targetwindow_t* window = m_AshitaCore->GetMemoryManager()->GetTarget()->GetRawStructureWindow();
        if (window == nullptr) return;
        const headsup::MenuSize size =
            headsup::MenuSizeOf(m_MenuWidth, m_MenuHeight, m_Names.BackBufferWidth(), m_Names.BackBufferHeight());
        headsup::PlaceAnchors(m_CursorTargets,
            headsup::CursorWindow{static_cast<float>(window->m_AnkX), static_cast<float>(window->m_AnkY),
                static_cast<float>(window->m_SubAnkX), static_cast<float>(window->m_SubAnkY)},
            size.width, size.height, m_Names.BackBufferWidth(), m_Names.BackBufferHeight());
    }

    // The cursor of a target without a nameplate sits on the target window's anchor, which the game moves only once
    // its scene is copied: read any earlier it is the frame before's, and the cursor trailed a moving camera. So it
    // is drawn under the game's interface, where the game's own arrow is, or at the scene's end where no interface
    // was laid over.
    void DrawLoneCursors()
    {
        if (std::exchange(m_LoneCursorsDrawn, true) || Unseen() || m_Device == nullptr) return;
        PlaceCursorAnchors();
        const float width = m_Names.BackBufferWidth(), height = m_Names.BackBufferHeight();
        const std::vector<headsup::LoneCursor> lone =
            m_Nameplates.LoneCursorsDue(m_Settings, m_Player, m_CursorTargets, width, height);
        if (lone.empty()) return;
        if (!WithSavedState([&] { m_Nameplates.DrawLoneCursors(lone, m_Settings, Now(), width, height); })) PlatesNotDrawn();
    }

    void UpdateParty(IParty* party, IPlayer* player)
    {
        m_PartyIds.clear();
        m_PartyJobs.clear();
        m_PartyPools.clear();
        for (uint32_t member = 0; member < headsup::kPartyMembers; ++member)
        {
            if (party->GetMemberIsActive(member) == 0) continue;
            const uint32_t serverId = party->GetMemberServerId(member);
            m_PartyIds.push_back(serverId);
            m_PartyJobs[serverId] = headsup::PlayerJobs{party->GetMemberMainJob(member), party->GetMemberMainJobLevel(member),
                party->GetMemberSubJob(member), party->GetMemberSubJobLevel(member)};
            m_PartyPools[serverId] = headsup::Pool{party->GetMemberHP(member), party->GetMemberMP(member),
                party->GetMemberMPPercent(member)};
        }
        m_OwnJobs = headsup::PlayerJobs{player->GetMainJob(), player->GetMainJobLevel(), player->GetSubJob(),
            player->GetSubJobLevel()};
        m_BuffSynced.clear();
        if (headsup::LevelSyncInBuffs(player->GetBuffs())) m_BuffSynced.insert(m_SelfIndex);
        for (uint32_t member = 0; member < kPartyIconMembers; ++member)
            if (party->GetStatusIconsServerId(member) != 0 &&
                headsup::LevelSyncInPartyIcons(party->GetStatusIcons(member), party->GetStatusIconsBitMask(member)))
                m_BuffSynced.insert(static_cast<uint16_t>(party->GetStatusIconsTargetIndex(member)));
    }

    // The item in an equipment slot, or 0. An equipped item's index holds its container over its slot.
    uint16_t EquippedItem(uint32_t slot) const
    {
        constexpr uint32_t kContainerShift = 8, kSlotBits = 0xFF;
        IInventory* inventory                       = m_AshitaCore->GetMemoryManager()->GetInventory();
        const Ashita::FFXI::equipmententry_t* entry = inventory->GetEquippedItem(slot);
        if (entry == nullptr || entry->Index == 0) return 0;
        const Ashita::FFXI::item_t* item = inventory->GetContainerItem((entry->Index >> kContainerShift) & kSlotBits, entry->Index & kSlotBits);
        return item != nullptr ? item->Id : 0;
    }

    // Your Treasure Hunter from your jobs and gear as the game holds them now.
    int YourTreasureHunter() const
    {
        IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
        uint16_t equipped[headsup::kEquipSlotCount] = {};
        for (uint32_t slot = 0; slot < headsup::kEquipSlotCount; ++slot) equipped[slot] = EquippedItem(slot);
        return headsup::TreasureHunterOf(player->GetMainJob(), player->GetMainJobLevel(), player->GetSubJob(),
            player->GetSubJobLevel(), equipped);
    }

    // Your magic accuracy as the game knows it; nullopt before the game reports your level.
    std::optional<headsup::Caster> CasterNow() const
    {
        // Ashita's stat IDs of INT, MND and CHR, in CasterStat order.
        constexpr uint32_t kStatIds[headsup::kCasterStatCount] = {4, 5, 6};
        IPlayer* player                   = m_AshitaCore->GetMemoryManager()->GetPlayer();
        const Ashita::FFXI::player_t* raw = player->GetRawStructure();
        if (raw == nullptr || player->GetMainJobLevel() == 0) return std::nullopt;
        headsup::CasterReading reading;
        reading.level = player->GetMainJobLevel();
        static_assert(sizeof(raw->CombatSkills) == sizeof(reading.combatSkills));
        std::memcpy(reading.combatSkills, &raw->CombatSkills, sizeof(reading.combatSkills));
        for (int i = 0; i < headsup::kCasterStatCount; ++i)
            reading.stat[i] = player->GetStat(kStatIds[i]) + player->GetStatModifier(kStatIds[i]);
        for (uint32_t slot = 0; slot < headsup::kEquipSlotCount; ++slot) reading.equipped[slot] = EquippedItem(slot);
        if (const int16_t* buffs = player->GetBuffs(); buffs != nullptr)
            reading.buffs = std::span(buffs, headsup::kStatusIconSlots);
        return headsup::CasterOf(reading);
    }

    // The legendary fishing rods in any of your bags.
    std::vector<uint16_t> LegendaryRods() const
    {
        IInventory* inventory = m_AshitaCore->GetMemoryManager()->GetInventory();
        std::vector<uint16_t> rods;
        for (uint32_t container = 0; container < kContainers; ++container)
        {
            const uint32_t last = headsup::LastItemSlot(inventory->GetContainerCountMax(container));
            for (uint32_t slot = headsup::kGilSlot + 1; slot <= last; ++slot)
                if (const Ashita::FFXI::item_t* item = inventory->GetContainerItem(container, slot);
                    item != nullptr && headsup::IsLegendaryRod(item->Id))
                    rods.push_back(item->Id);
        }
        return rods;
    }

    // Look Up Players: the players in view, their looks changing, the last answer taken and the next request sent.
    void UpdateLookups(const std::vector<headsup::ActorInput>& inputs, double now)
    {
        const std::vector<uint16_t> changed = m_GameState.TakeLookChanges();
        if (!m_Settings.lookUpPlayers) return;
        if (!std::exchange(m_SearchAddressTried, true))
            if (const std::string failure = m_SearchAddress.Find(); !failure.empty())
                Note("Look Up Players asks no one: " + failure + ".");
        const auto lookedUp = [](const headsup::ActorInput& a) {
            return a.kind == headsup::EntityKind::Player && !a.self && a.serverId != 0;
        };
        std::vector<headsup::InView> inView;
        for (const headsup::ActorInput& a : inputs)
            if (lookedUp(a)) inView.push_back(headsup::InView{a.serverId, a.distance});
        m_Lookups.Frame(inView, now);
        for (const uint16_t index : changed)
            for (const headsup::ActorInput& a : inputs)
                if (a.index == index) m_Lookups.LookChanged(a.serverId);
        if (std::optional<headsup::SearchClient::Result> result = m_Search.Take())
        {
            if (!result->failure.empty())
            {
                m_Lookups.Failed(now);
                Note("Look Up Players: " + result->failure + ".");
            }
            else
            {
                std::unordered_map<uint32_t, uint16_t> indexOf;
                for (const headsup::ActorInput& a : inputs)
                    if (lookedUp(a)) indexOf[a.serverId] = a.index;
                for (const headsup::LookupAnswer& answer : m_Lookups.Answered(result->players))
                {
                    const auto index = indexOf.find(answer.id);
                    m_GameState.LookedUp(answer.id, index != indexOf.end() ? index->second : 0, answer.player);
                }
            }
        }
        if (const auto address = m_SearchAddress.Read())
            if (const std::optional<std::vector<uint32_t>> ids = m_Lookups.NextRequest(now))
                m_Search.Ask(headsup::SearchEndpoint{address->first, address->second}, *ids,
                    static_cast<uint32_t>(GetTickCount()) ^ ++m_SearchNonce);
    }

    std::optional<headsup::PlayerJobs> JobsOf(uint16_t index, uint32_t serverId) const
    {
        const auto member                                 = m_PartyJobs.find(serverId);
        const std::optional<headsup::PlayerJobs> reported = m_GameState.ReportedJobs(serverId);
        const headsup::PlayerSync sync                    = m_GameState.SyncOf(index);
        return headsup::KnownJobs(index == m_SelfIndex ? &m_OwnJobs : nullptr,
            member != m_PartyJobs.end() ? &member->second : nullptr, reported ? &*reported : nullptr,
            headsup::SeenLevel(m_Settings.autoCheck || m_Settings.lookUpPlayers, sync.level, m_GameState.PlayerStatusOf(index, m_SelfIndex)));
    }

    // Your own title is the client's; another player's comes with a check of them.
    static std::string LocalZoneNow()
    {
        const auto clock          = std::chrono::system_clock::now();
        const std::time_t seconds = std::chrono::system_clock::to_time_t(clock);
        const std::tm* local      = std::localtime(&seconds);
        return local == nullptr ? std::string()
                                : headsup::LocalZoneName(UnixMsOf(clock), local->tm_year + 1900, local->tm_mon + 1,
                                      local->tm_mday, local->tm_hour, local->tm_min);
    }

    static headsup::CalendarDay TodayNow()
    {
        const std::time_t seconds = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        const std::tm* local      = std::localtime(&seconds);
        return local == nullptr ? headsup::CalendarDay{}
                                : headsup::CalendarDay{local->tm_year + 1900, local->tm_mon + 1, local->tm_mday};
    }

    uint32_t TitleOf(bool self, uint32_t serverId, IPlayer* player) const
    {
        if (self) return player->GetTitle();
        const headsup::PlayerCheck* check = m_GameState.PlayerCheckOf(serverId);
        return check != nullptr ? check->message.title : 0;
    }

    void UpdateTracker(double now)
    {
        IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
        IParty* party   = m_AshitaCore->GetMemoryManager()->GetParty();
        IPlayer* player = m_AshitaCore->GetMemoryManager()->GetPlayer();
        m_SelfIndex     = static_cast<uint16_t>(party->GetMemberTargetIndex(0));
        UpdateParty(party, player);
        if (!m_FriendsReadAt || now - *m_FriendsReadAt >= kFriendReadSeconds)
        {
            // A friend is told by the character the game's own friend list says they play.
            const bool inZone = m_Player.level > 0 && player->GetIsZoning() == 0;
            const uint8_t* slots = inZone ? m_FriendList.Slots() : nullptr;
            m_Friends            = slots != nullptr ? headsup::FriendCharacters(slots) : std::vector<uint32_t>{};
            m_FriendNames        = slots != nullptr ? headsup::FriendNames(slots) : std::vector<std::string>{};
            if (slots != nullptr)
            {
                m_FriendEntries = headsup::FriendEntries(slots);
                for (const headsup::FriendNews& news : m_FriendWatch.Read(party->GetMemberServerId(0), m_FriendEntries, now))
                    if (headsup::NoticeWanted(news, m_Settings, Included())) Notify(news.kind, news.name, false, now, news.aka);
            }
            m_FriendsReadAt = now;
        }
        const uint32_t count = std::min<uint32_t>(entity->GetEntityMapSize(), headsup::kMaxEntities);
        m_Inputs.clear();
        m_AliveMobs.clear();
        m_Pets.clear();
        m_Checkable.clear();
        m_Living.clear();
        const bool autoChecks = m_Settings.enabled && m_Settings.autoCheck;
        if (m_Checks.LevelIs(player->GetMainJobLevel())) m_AutoCheck.AskAgain();
        for (uint32_t i = 0; i < count; ++i)
        {
            if (entity->GetRawEntity(i) == nullptr) continue;
            const auto index    = static_cast<uint16_t>(i);
            const auto kind     = headsup::KindFromSpawnFlags(entity->GetSpawnFlags(i));
            const bool isMob    = kind == headsup::EntityKind::Mob;
            const bool isPlayer = kind == headsup::EntityKind::Player;
            // Before the actor is asked for: a player without one still owns their pet.
            m_Pets.push_back(headsup::PetLink{index, kind, entity->GetPetTargetIndex(i)});
            const uintptr_t actor = entity->GetActorPointer(i);
            if (actor == 0) continue;
            const uint32_t serverId = entity->GetServerId(i);
            const bool self         = index == m_SelfIndex;
            const uint8_t hpPercent = entity->GetHPPercent(i);
            const bool alive        = hpPercent > 0;
            const char* name        = headsup::EntityName(entity, i);
            const uint32_t claim    = entity->GetClaimStatus(i);
            const uint32_t state    = entity->GetStatus(i);
            if (isMob && !alive)
            {
                // The server sends a kill's EXP about a second after the mob dies, when its check is gone.
                if (const headsup::CheckResult* last = m_Checks.Result(serverId, now))
                {
                    std::erase_if(m_DeadLevels, [&](const auto& dead) { return now - dead.second.second > kDeadLevelKept; });
                    m_DeadLevels.try_emplace(serverId, last->level, now);
                }
                m_Checks.Forget(serverId); // the next spawn rolls a new level
                m_AutoCheck.Forget(serverId);
            }
            const headsup::MobRecord* record   = isMob ? headsup::MobById(serverId) : nullptr;
            const headsup::CheckResult* checked = isMob ? m_Checks.Result(serverId, now) : nullptr;
            const float distance                = headsup::DistanceFromSquared(entity->GetDistance(i));
            if (autoChecks)
            {
                headsup::CheckCandidate& candidate = m_Checkable.emplace_back();
                candidate.serverId  = serverId;
                candidate.index     = index;
                candidate.kind      = kind;
                candidate.distance  = distance;
                candidate.alive     = alive;
                candidate.known     = checked != nullptr;
                candidate.gaugeable = record == nullptr || (record->flags & headsup::kMobNotorious) == 0;
                candidate.name      = name;
            }
            if (isMob && alive) m_AliveMobs.push_back(serverId);
            if ((isMob || isPlayer) && alive) m_Living.push_back(serverId);
            const headsup::WorldPoint feet =
                headsup::FromEntityPosition(entity->GetLocalPositionX(i), entity->GetLocalPositionY(i), entity->GetLocalPositionZ(i));
            if (self) m_Activity.Pose(now, feet, entity->GetLocalPositionYaw(i));
            if (isMob && alive && headsup::SightingOf(record, m_Settings.respawnTracked) &&
                headsup::EarnsTimer(headsup::Targeted(headsup::TargetStateOf(index, m_CursorTargets)),
                    m_Names.MeshDraws(index) > 0, m_Activity.Active(now)))
                m_PhTimers.Earned(serverId);
            const auto pool = m_PartyPools.find(serverId);
            m_Inputs.push_back(headsup::ActorInput{
                .actor    = static_cast<headsup::ActorPtr>(actor),
                .index    = index,
                .serverId = serverId,
                .kind     = kind,
                .alive    = alive,
                .distance = distance,
                .name     = name,
                .checked  = checked,
                .status   = CurrentStatus(entity, index, kind),
                .pose     = isPlayer ? headsup::PoseFromStatus(state) : headsup::Pose::Standing,
                .feet = feet,
                .claimedByParty = isMob && headsup::ClaimedByParty(claim, m_PartyIds),
                .claimed        = isMob && headsup::IsClaimed(claim),
                .party          = isPlayer && headsup::InYourParty(serverId, self, m_PartyIds),
                .isFriend       = isPlayer && headsup::IsFriend(m_Friends, m_FriendNames, serverId, name),
                .engaged        = state == kEngagedStatus,
                .untargetable   = m_GameState.Untargetable(index),
                .calledForHelp  = isMob && m_GameState.CalledForHelp(index),
                .self           = self,
                .jobs           = isPlayer ? JobsOf(index, serverId) : std::nullopt,
                .title          = isPlayer ? TitleOf(self, serverId, player) : 0,
                .statuses       = isMob || isPlayer ? StatusesOf(party, player, serverId, self, now) : headsup::StatusList{},
                .hpPercent      = hpPercent,
                .pool           = isPlayer && pool != m_PartyPools.end() ? std::optional(pool->second) : std::nullopt,
            });
        }
        m_StatusTrack.Keep(m_Living);
        for (const headsup::ActorInput& input : m_Inputs)
            if (input.kind == headsup::EntityKind::Mob) m_TreasureHunters.Engaged(input.serverId, input.engaged);
        const std::unordered_map<uint16_t, uint16_t> petOwners = headsup::PetOwners(m_Pets);
        for (headsup::ActorInput& input : m_Inputs)
            if (const auto owner = petOwners.find(input.index); owner != petOwners.end())
            {
                const uint16_t ownerIndex = owner->second;
                const bool yours          = ownerIndex == m_SelfIndex;
                input.pet                 = true;
                input.ownerName           = headsup::EntityName(entity, ownerIndex);
                input.petRow = headsup::PetRowOf(yours, headsup::InYourParty(entity->GetServerId(ownerIndex), yours, m_PartyIds),
                    headsup::IsFriend(m_Friends, m_FriendNames, entity->GetServerId(ownerIndex), input.ownerName));
            }
        for (headsup::CheckCandidate& candidate : m_Checkable)
            candidate.pet = petOwners.contains(candidate.index);
        m_Player.level   = player->GetMainJobLevel();
        m_Player.caster  = CasterNow();
        m_Player.sitting = headsup::IsSittingStatus(entity->GetStatus(m_SelfIndex));
        // The status the server gave you says an event runs: your own stayed 0 through an NPC's dialog, a cutscene
        // and one begun at zone-in.
        m_Player.inEvent = headsup::IsEventStatus(entity->GetStatusServer(m_SelfIndex));
        m_Player.inCombat = headsup::PlayerInCombat(m_Inputs);
        m_Player.invisible = headsup::InvisibleInBuffs(player->GetBuffs());
        m_Tracker.Update(m_Inputs, m_Player, m_Settings, m_CursorTargets);
        UpdateLookups(m_Inputs, now);
        if (headsup::MayAutoCheck(autoChecks, player->GetIsZoning() != 0, m_Player.inEvent, m_Player.level))
            if (const std::optional<headsup::CheckCandidate> mob = m_AutoCheck.Due(m_Checkable, now))
            {
                auto request = headsup::CheckRequest(mob->serverId, mob->index); // Ashita takes the bytes as non-const
                m_AshitaCore->GetPacketManager()->AddOutgoingPacket(headsup::kCheckRequestPacket,
                    static_cast<uint32_t>(request.size()), request.data());
            }
        m_PhTimers.Update(now, m_AliveMobs, m_Settings.phUpMinutes);
        m_Zone = static_cast<uint16_t>(party->GetMemberZone(0));
        if (player->GetIsZoning() == 0 && m_Zone != 0 && party->GetMemberServerId(0) != 0)
        {
            m_GameState.Here(party->GetMemberServerId(0), m_Zone);
            if (!m_GameState.Crafts() && !m_GameState.Loading() && player->GetMainJobLevel() != 0)
                if (const Ashita::FFXI::player_t* raw = player->GetRawStructure(); raw != nullptr)
                {
                    std::array<uint16_t, headsup::kCraftGuilds> words{};
                    static_assert(sizeof(words) <= sizeof(raw->CraftSkills));
                    std::memcpy(words.data(), &raw->CraftSkills, sizeof(words));
                    m_GameState.HeldCrafts(headsup::CraftsOf(words));
                }
            // Never under Setup, which works on the settings as they are; it picks the profile once it closes.
            if (const char* name = party->GetMemberName(0); ProfilesOn() && !m_RmlMenu.InSetup() && name != nullptr &&
                                                             *name != '\0' && m_Character != name)
                CharacterIn(name);
        }
        m_TimerLines.clear();
        if (headsup::PhTimersRun(m_Settings)) m_TimerLines = m_PhTimers.Lines(m_Zone, now);
    }

    headsup::DebugSources DebugSourcesNow() const
    {
        return headsup::DebugSources{m_AshitaCore, m_Tracker, m_NameHook, m_Names, m_Nameplates, m_GameState, m_Checks,
            m_CursorTargets, m_Player, m_Settings, m_Pointer, m_PointerFailure, m_MenuWidth, m_MenuHeight, m_Zone, Now(), kVersion};
    }

    // The Test button's samples due now, over your character while the game draws it, colored as the game would color
    // each between you and another entity.
    void PopTestSamples(double now)
    {
        IEntity* entity = m_AshitaCore->GetMemoryManager()->GetEntity();
        while (const std::optional<headsup::PopupSample> sample = m_PopupTest.Next(now))
        {
            const uintptr_t actor = entity->GetActorPointer(m_SelfIndex);
            if (actor == 0 || (entity->GetRenderFlags0(m_SelfIndex) & headsup::kDrawnRenderFlag) == 0) continue;
            const auto otherInput = std::find_if(m_Inputs.begin(), m_Inputs.end(),
                [&](const headsup::ActorInput& input) { return input.index != m_SelfIndex; });
            const uint32_t other = otherInput != m_Inputs.end() ? otherInput->index : m_SelfIndex;
            m_CombatTextHook.StartPopup(headsup::SampleEvent(*sample, m_SelfIndex, other), sample->value,
                sample->yours ? m_SelfIndex : other, sample->yours ? other : m_SelfIndex, actor);
        }
    }

    void WriteDebugReport()
    {
        std::string path;
        std::FILE* out = OpenLog("debug", path);
        if (out == nullptr) return;
        uint32_t bodyDraws = 0;
        for (uint32_t index = 0; index < headsup::kMaxEntities; ++index)
            bodyDraws += m_Names.MeshDraws(static_cast<uint16_t>(index));
        const headsup::OutlineFacts outline{.toOutline = m_Tracker.OutlinedCount(),
            .meshes        = m_Outline.MeshesLastFrame(),
            .bodyDraws     = bodyDraws,
            .stencilTried  = m_Outline.StencilTried(),
            .stencil       = m_Outline.StencilAvailable(),
            .modelHook     = m_ModelHook.Running(),
            .proxy         = !m_ReadTexture,
            .direct3d      = headsup::Direct3DProductName(),
            .xiris         = m_XIrisOutlines != nullptr,
            .hiddenInEvent = headsup::HiddenInEvent(m_Settings, m_Player)};
        headsup::WriteDebugReport(DebugSourcesNow(), NetCountersNow(), outline, out);
        std::fclose(out);
        Print("wrote " + path + "; recording " + std::to_string(kCaptureFrames) + " frames");
        m_CapturePath = path;
        m_LastReport  = path;
        m_Capture     = headsup::kCaptureHeading;
        m_CaptureLeft = kCaptureFrames;
        m_CaptureLast = Now();
    }

    void CaptureFrame()
    {
        if (m_CaptureLeft <= 0) return;
        const double now = Now();
        m_Capture += headsup::CaptureFrameLine(DebugSourcesNow(), kCaptureFrames - m_CaptureLeft, (now - m_CaptureLast) * 1000.0,
            m_DrewInScene);
        m_CaptureLast = now;
        if (--m_CaptureLeft == 0)
        {
            if (std::FILE* out = std::fopen(m_CapturePath.c_str(), "a"))
            {
                std::fputs(m_Capture.c_str(), out);
                std::fclose(out);
                Print("frame capture added to " + m_CapturePath);
            }
            else
                Print("could not add the frame capture to " + m_CapturePath + "; the report before it is complete");
            m_Capture.clear();
        }
    }
};

extern "C" __declspec(dllexport) double __stdcall expGetInterfaceVersion(void)
{
    return ASHITA_INTERFACE_VERSION;
}

extern "C" __declspec(dllexport) IPlugin* __stdcall expCreatePlugin(const char* args)
{
    UNREFERENCED_PARAMETER(args);
    return new HeadsUp();
}

extern "C" __declspec(dllexport) void __stdcall expDestroyPlugin(void* instance)
{
    delete static_cast<IPlugin*>(instance);
}
