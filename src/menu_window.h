#pragma once

#include "menu_document.h"
#include "menu_nav.h"
#include "native_locate.h"
#include "plate_image.h"

#include <RmlUi/Core.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace headsup
{
    // A tab of a game window: its name and what it shows (GameButtonRml, GameListRml and the like).
    struct GameTab
    {
        std::string name, rml;
    };

    // One of HeadsUp's game windows: its title, its tabs from left to right (a window of one shows no tabs; one with no
    // title shows them in the title bar), its bar's markup (kGameBarId: a box under the window, as wide, shown while it
    // holds anything), and the settings window's page and card its cog opens. Its ids are its own: no two windows share one.
    // Its style is RCSS after the window's own, to size its parts by id. A window that owns Cancel is told of it as a
    // press of kGameCancelId, and Cancel closes nothing. Its scale sizes the whole of it against the settings window's
    // text, its tip scale the details it shows. Its repeat paces a held move while it is the newest. With its details
    // elsewhere, it shows no tip for an element's details (the settings window's tips still show) and Detailed says
    // what it would have shown.
    struct GameWindowSpec
    {
        std::string id, title;
        std::vector<GameTab> tabs;
        std::string bar;
        std::string settingsPage, settingsCard;
        std::string style{};
        bool ownsCancel = false;
        float scale = 1.0f, tipScale = 1.0f;
        MenuRepeat repeat{};
        bool detailsElsewhere = false;
    };

    // The details a window with its details elsewhere would show, and whether the pointer is over what holds them
    // rather than the keys or the pad having chosen it.
    struct GameDetailed
    {
        std::string details;
        bool byPointer = false;
    };

    // A list's entry: its first cell fills the entry, the rest stand at its right. A dim one is muted; a picked one is
    // lit and bold as the selection is, wherever the selection is. Its lead, markup, stands first, bold and of one width in every
    // entry, an empty one too. Its picture, an image's source, stands before the first cell and is loaded as its row
    // comes near the view, then kept (kGamePicturesKept); none when empty. Its details are markup, as
    // GameDetailsAttribute's. Its look is a class of its window's own style, GameLookStyle's for a color. With a star, a star stands at its right,
    // filled when true and under the pointer; a click on it is a press of StarPress and not of the entry.
    struct GameEntry
    {
        std::vector<std::string> cells;
        bool dim = false, picked = false;
        std::string picture{};
        std::string details{};
        std::optional<std::string> lead{};
        std::string look{};
        std::optional<bool> star{};
    };

    // A window's content. A list shows its rows before it scrolls, and its entries are "<id>-<n>" from 0; a row's parts
    // stand side by side, a column's one under another. A picked button shows as in effect. A text box shows its hint dimmed while it is empty; the
    // pointer selects it only by a click; selected,
    // it has the keyboard and keeps it as the pointer passes over the window, until a click elsewhere, and Enter in it is
    // a press of its id. A clearable one shows a cross at its left while it holds
    // text, and a click on the cross empties it. A key box holds no text: selected, it has the
    // keyboard, each digit, Backspace, Tab and Space is a press of TypedPress, each arrow of ArrowPress, and Enter of its id.
    std::string GameButtonRml(const std::string& id, const std::string& label, bool picked = false);
    constexpr int kGameListRows = 6; // entries a list shows before it scrolls, unless it says otherwise
    std::string GameListRml(const std::string& id, const std::vector<GameEntry>& entries, int rows = kGameListRows);
    std::string GameEntriesRml(const std::string& listId, const std::vector<GameEntry>& entries); // a list's inside, for SetRml
    // A list under its title, bold, both on the list's ground.
    std::string GameTitledListRml(const std::string& id, const std::string& title, const std::vector<GameEntry>& entries, int rows = kGameListRows);
    // A window's style for an entry's look of a color (ARGB): its text in it, selected or picked too, their bold copy as well.
    std::string GameLookStyle(const std::string& look, uint32_t color);
    std::string GameTextBoxRml(const std::string& id, const std::string& hint, bool clearable = false);
    std::string GameKeysRml(const std::string& id);
    constexpr char kGameBackspace = '\b', kGameTab = '\t';
    std::string TypedPress(const std::string& id, char key); // a digit, kGameBackspace, kGameTab or a space
    std::string ArrowPress(const std::string& id, MenuAction arrow);
    std::string StarPress(const std::string& entry);
    // A mark drawn in the window's text color, for a lead.
    std::string GameMarkRml(DrawnMark mark);
    constexpr float kGameMarkSide = 1.0f; // a mark's and a star's, in ems of the window's text
    constexpr float kGameListEdge = 1.0f; // a list's and a titled list's ground's edge, in pixels
    constexpr float kGameEntryHeight = 1.8f, kGameEntryGap = 0.25f; // a list's entry and the gap around each, in ems
    // Parts standing right of the window, one under another, the first level with where the aside stands in the markup.
    std::string GameAsideRml(const std::string& rml);
    // A box in the window's own look in every theme, its ground, edge, corners and padding as the window's, for a part
    // that stands apart from it, as an aside's; with no ground, its parts stand bare, with no ground, edge or padding.
    std::string GameBoxRml(const std::string& rml, bool ground = true);
    std::string GameRowRml(const std::string& rml);
    std::string GameColumnRml(const std::string& rml);
    std::string GameTextRml(const std::string& text, const std::string& id = {}, bool bold = false);
    // An attribute for any element of a window's markup, leading space and all: its details, markup shown in the
    // settings window's tip while the pointer is over it, and beside its window, level with it, while the keys or the
    // pad have it selected.
    std::string GameDetailsAttribute(const std::string& details);
    // An attribute, leading space and all, for an element of a window's markup that a click presses as press, and not
    // what holds it.
    std::string GamePressAttribute(const std::string& press);

    // Every game window's own: its cog, and its tabs by number ("tab-0"). Its close button is the settings window's,
    // kMenuCloseId.
    constexpr const char* kGameCogId    = "cog";
    constexpr const char* kGameCancelId = "cancel"; // pressed by Cancel on a window that owns it
    constexpr const char* kGameTabId    = "tab-";
    constexpr const char* kGameBarId    = "game-bar";
    constexpr const char* kGamePaneClass = "game-pane"; // a tab's content, its parts in its middle unless its window's style says
    constexpr const char* kGameNavClass = "selectable"; // what the selection can be on
    constexpr const char* kGameSelClass = "selected";   // where it is
    constexpr const char* kGameGroundClass = "ground";  // inside each: what lights it, drawn larger behind its text
    constexpr const char* kGamePictureClass = "pic";    // a list entry's picture
    constexpr const char* kGameLeadClass = "lead";      // and its lead
    constexpr const char* kGameStarClass = "star", *kGameStarOnClass = "on";
    constexpr const char* kGameClearClass = "clear"; // a clearable text box's cross
    constexpr const char* kGameSuffixClass = "suffix"; // and the words after its text
    constexpr const char* kGameRoundClass = "rounded"; // a box of a window's own markup, rounded as its controls are
    constexpr const char* kGameTitledClass = "titled"; // a titled list's ground, round it and its title
    // Entries' pictures kept loaded across the windows, the least recently shown let go past it: 2,048 of 32 by 32 at
    // 4 bytes a pixel is 8 MB.
    constexpr size_t kGamePicturesKept = 2048;

    // HeadsUp's game windows in the overlay, in the settings window's look, the newest over the rest. The keys and the
    // pad act on the newest; the mouse on any but one that has a sub-window open. Each has one element selected, which
    // the mouse's pointer selects too.
    class GameWindows : private Rml::EventListener
    {
    public:
        ~GameWindows() override { Close(); }
        // Each frame, before anything opens or acts: the context they are in, the look they take, and where the player
        // left each by its id, which it opens at.
        void Update(Rml::Context* context, const MenuLook& look, const std::vector<WindowPlace>& places);
        // Opens a window on its left-most tab, where the player left it or in the screen's middle; with a parent, as its
        // sub-window, which closes with it and keeps the mouse from it. False before the first Update, for an id open
        // already or a parent that is not.
        bool Open(const GameWindowSpec& spec, const std::string& parent = {});
        // A window and its sub-windows.
        void Close(const std::string& id);
        // Every window; before the context goes.
        void Close();
        // Does what the player asked of the newest window: Cancel closes it. A held move (one repeated while its key or
        // button stays down) keeps to the list it is in. True while any was open to take it.
        bool Act(MenuAction action, bool held = false);
        bool AnyOpen() const { return !m_Open.empty(); }
        bool IsOpen(const std::string& id) const;
        // Puts text, or markup, in one of a window's elements in place of what it held. A selection inside it is dropped,
        // and the next arrow selects the shown tab's first part.
        void SetText(const std::string& window, const std::string& id, const std::string& text);
        void SetRml(const std::string& window, const std::string& id, const std::string& rml);
        // A list entry's lead's markup and its look, in place: the list keeps its selection and scroll. An entry made
        // without a lead keeps none.
        void SetLead(const std::string& window, const std::string& entry, const std::string& rml);
        void SetLook(const std::string& window, const std::string& entry, const std::string& look);
        // A text box's text; empty for anything else.
        std::string TextOf(const std::string& window, const std::string& id) const;
        void SetValue(const std::string& window, const std::string& id, const std::string& text);
        // Words after a text box's hint while it is empty, and in a clearable one dimmed right after its text; no part of
        // its text and taking no pointer. Empty for none.
        void SetSuffix(const std::string& window, const std::string& id, const std::string& text);
        // A window's scale and tip scale, as its spec's.
        void SetScale(const std::string& window, float scale);
        void SetTipScale(const std::string& window, float scale);
        void SetRepeat(const std::string& window, const MenuRepeat& repeat);
        MenuRepeat Repeat() const; // the newest window's
        // Shows a tab, or selects an element, as the keys would; a list's entry at the top scrolls its list to stand first.
        void ShowTab(const std::string& window, size_t tab);
        void Select(const std::string& window, const std::string& id, bool atTop = false);
        // Once each: the elements pressed by a click or Confirm, by id, but for the tabs, close buttons and cogs; and
        // the settings page and card a cog asked for.
        std::vector<std::string> TakePressed() { return std::exchange(m_Pressed, {}); }
        std::optional<std::pair<std::string, std::string>> TakeSettingsAsked();
        // Once each: the windows dragged by their titles and let go, by id, at their top-left corners in pixels.
        std::vector<WindowPlace> TakeMoved() { return std::exchange(m_Moved, {}); }
        // The newest window's selected element, by id; empty with none open.
        std::string Selected() const;
        bool SelectedByKeys() const; // or by the pad, not the pointer
        bool Typing() const; // a text box of theirs has the keyboard
        // As of the last Update: none while no window with its details elsewhere has any chosen.
        const std::optional<GameDetailed>& Detailed() const { return m_Detailed; }
        size_t TabShown(const std::string& id) const;
        Rml::ElementDocument* DocumentOf(const std::string& id) const;

    private:
        struct Window
        {
            std::string id, parent, settingsPage, settingsCard, style;
            Rml::ElementDocument* document = nullptr;
            size_t tabs = 0, tab = 0;
            Rml::Element* selected = nullptr;
            bool byKeys            = false; // the selection was made by the keys or the pad, not the pointer
            bool ownsCancel        = false;
            bool picturesDue       = true; // what its lists show may have changed, or rows near the view wait for pictures
            float scale = 1.0f, tipScale = 1.0f;
            MenuRepeat repeat{};
            bool detailsElsewhere = false;
        };
        void ProcessEvent(Rml::Event& event) override;
        const Window* Find(const std::string& id) const;
        Window* Find(const std::string& id) { return const_cast<Window*>(std::as_const(*this).Find(id)); }
        void Restyle(Window& window) const;
        // The pictures of its lists' rows in view, then of rows nearer them, as many as are ahead.
        void ShowPictures(Window& window, int& ahead);
        void Draw(Rml::Element* picture);
        // A picture's texture, and wherever it is drawn.
        void LetGo(const std::string& source);
        void LetGoOfPictures();
        // The details of what the pointer is over, else of the newest window's selection while the keys chose it.
        void ShowTip();
        void HideTip();
        void Select(Window& window, Rml::Element* element, bool byKeys, bool atTop = false);
        void Activate(Window& window, Rml::Element* element);
        void ShowTab(Window& window, size_t tab, bool selectContent);
        // The shown tab's first part, else its name, else the close button.
        void SelectFirst(Window& window);
        void Move(Window& window, MenuAction move, bool held);
        // A page through the selection's list, by the rows it shows, the new selection where the last stood in the view
        // as far as the list scrolls; off a list, nothing.
        void Page(Window& window, bool down);
        // Over the settings window, as one so a sub-window stays over its parent.
        void PullToFront() const;

        std::vector<Window> m_Open; // oldest first
        Rml::Context* m_Context = nullptr;
        std::optional<MenuLook> m_Look;
        std::vector<std::string> m_Pressed;
        std::vector<WindowPlace> m_Places, m_Moved;
        std::optional<std::pair<std::string, std::string>> m_SettingsAsked;
        std::vector<std::string> m_Pictures; // the pictures' sources kept loaded, the least recently drawn first
        Rml::ElementDocument* m_Tip = nullptr;
        std::string m_TipShown;
        std::optional<Rml::Vector2f> m_TipAt;
        bool m_TipUp = false;
        float m_TipScale = 1.0f; // what the tip's style is at
        Rml::Vector2f m_Pointer; // where it last moved over a window
        std::optional<GameDetailed> m_Detailed;
    };
}
