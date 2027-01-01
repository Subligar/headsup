#!/usr/bin/env python3
"""Generate src/generated/window_pieces.h, window_layout.inc and window_file.inc from data/settings_window.json.

The file holds the settings window's words and their order: its pages, the cards on each, the settings in each card,
and the names and tips of options, rows and words. What each key is belongs to the code (PIECES): the file orders
and words them, and is refused, by the entry that does not fit, where it asks for what the code cannot draw.
--format writes the file again in its usual layout."""
import dataclasses
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from gen_mobdata import c_string  # noqa: E402

KINDS = ('mobs', 'players', 'self', 'npcs', 'pets')  # PlateKind's order; also the entity pages' keys
KEY = re.compile(r'[a-z0-9]+(?:-[a-z0-9]+)*\Z')
ID_MARK = '##'  # what a label holds before the name of its control's id
SOURCE = 'settings_window.json'
FIELDS = ('version', 'key', 'name', 'child', 'indent', 'description', 'tip', 'tipOnClaimRows', 'tipBottomLine', 'kinds', 'options',
          'rows', 'settings', 'cards', 'pages', 'entity', 'lists', 'words')  # the order --format writes them in


class DataError(ValueError):
    pass


@dataclasses.dataclass(frozen=True)
class List:
    options: int
    nameless: frozenset = frozenset()
    extra: dict = dataclasses.field(default_factory=dict)  # an option (from 0) with a second tip: that tip's field


@dataclasses.dataclass(frozen=True)
class Card:
    switch: bool = False  # a switch in its title, the one control of its setting: the card cannot go


@dataclasses.dataclass(frozen=True)
class Setting:
    entity: bool = False  # part of an entity's design: drawn for the kind of the page it is on
    kinds: tuple = None  # the kinds the code has it on, where not every one
    unnamed: bool = False  # a whole piece with no label of its own
    options: int = 0
    nameless: frozenset = frozenset()  # options that show a shape or a name of their own
    rows: dict = None  # its rows by key in the code's order, each with the kinds the code has it on or None
    rows_fixed: bool = False  # its rows come in the code's order
    row_extra: dict = dataclasses.field(default_factory=dict)  # a row with a second tip: that tip's field
    words: dict = dataclasses.field(default_factory=dict)  # its words by key: whether each has a name


@dataclasses.dataclass(frozen=True)
class Pieces:
    pages: dict  # key: the Page enumerator
    cards: dict
    settings: dict
    lists: dict
    words: dict  # key: whether it has a name


@dataclasses.dataclass
class Entry:
    """A page, card, setting, row, option or word as the file gives it."""
    key: str = None
    name: object = None  # text, text by kind, or None
    tip: object = None
    extra: str = None  # a second tip
    child: bool = False
    indent: bool = False
    description: str = None
    kinds: tuple = None
    piece: str = None  # a card's key in the code; None for a card of the file's own
    options: list = dataclasses.field(default_factory=list)
    rows: list = dataclasses.field(default_factory=list)
    words: list = dataclasses.field(default_factory=list)
    settings: list = dataclasses.field(default_factory=list)
    cards: list = dataclasses.field(default_factory=list)


@dataclasses.dataclass
class Layout:
    pages: list
    entity: list
    lists: list
    words: list
    version: str = None  # the plugin's version the file was made for


def rows(*keys, kinds=None):
    return {key: kinds for key in keys}


VISIBILITY_ROWS = {**rows('aggressive', 'passive', 'nm-aggressive', 'nm-passive', 'nm-placeholder', 'claimed-yours',
                          'claimed-others', 'dead', 'no-data', kinds=('mobs',)),
                   **rows('players', 'party-members', 'friends', kinds=('players',)),
                   'self': ('self',), 'npcs': ('npcs',),
                   **rows('your-pets', 'party-pets', 'friend-pets', 'others-pets', kinds=('pets',))}

PIECES = Pieces(
    pages={'theme': 'Theme', 'entities': 'Entities', 'mobs': 'Mobs', 'players': 'Players', 'self': 'Self', 'npcs': 'Npcs', 'pets': 'Pets',
           'userinterface': 'UserInterface', 'targetcursor': 'TargetCursor', 'combattext': 'CombatText', 'helpbar': 'HelpBar', 'fishingbar': 'FishingBar', 'vanillaui': 'VanillaUi', 'notifications': 'Notifications', 'toppanel': 'TopPanel',
           'colors': 'Colors', 'configmenu': 'ConfigMenu', 'feedback': 'Feedback', 'credits': 'Credits'},
    cards={
        'nameplates': Card(switch=True), 'outline-style': Card(switch=True), 'target-cursor': Card(), 'combat-visibility': Card(), 'combat-appearance': Card(), 'combat-colors': Card(), 'combat-placement': Card(), 'combat-show': Card(),
        'colors-aggression': Card(), 'colors-toughness': Card(), 'colors-claim-status': Card(),
        'colors-targeting': Card(), 'colors-entity-type': Card(),
        'visibility': Card(), 'outline-design': Card(), 'nameplate-design': Card(), 'plate-statuses': Card(), 'plate-bars': Card(), 'line-style': Card(),
        'ornament': Card(), 'nameplate-opacity': Card(), 'detection-icons': Card(), 'badges': Card(),
        'weaknesses': Card(), 'statuses': Card(), 'placeholder-timers': Card(),
        'screenshot-mode': Card(), 'window-groups': Card(), 'fishing-appearance': Card(), 'fishing-case': Card(switch=True), 'notice-look': Card(), 'notice-friends': Card(), 'notice-party': Card(), 'base-game-ui': Card(),
        'top-panel': Card(switch=True), 'theme-colors': Card(), 'help-bar': Card(switch=True), 'widgets': Card(), 'layout': Card(), 'widget-appearance': Card(), 'popup-appearance': Card(),
        'mouse-pointer': Card(), 'settings-window': Card(), 'profiles': Card(), 'reset': Card(), 'debug-mode': Card(switch=True),
        'feedback-form': Card(),
    },
    settings={
        # Entities
        'base-font-size': Setting(), 'default-font': Setting(), 'base-icon-size': Setting(), 'linkpearl-outline': Setting(),
        'auto-check': Setting(), 'look-up-players': Setting(),
        'scale-with-distance': Setting(),
        'min-size': Setting(), 'max-size': Setting(), 'show-spell-reach': Setting(words={'off': True}), 'snap-in-range': Setting(), 'stack-line-to-entity': Setting(), 'vertical-offset': Setting(),
        'stack-names': Setting(), 'hide-during-conversation': Setting(), 'force-vanilla-text': Setting(),
        'thickness': Setting(), 'opacity': Setting(), 'smoothness': Setting(), 'outline-range': Setting(),
        'outline-fade-in': Setting(), 'stencil-note': Setting(),
        'cursor-style': Setting(options=5, nameless=frozenset({4})), 'width': Setting(), 'cursor-height': Setting(),
        'outline-thickness': Setting(), 'scale': Setting(), 'float': Setting(), 'cursor-vertical-offset': Setting(),
        'color': Setting(), 'edge-color': Setting(),
        'combat-popup-mode': Setting(options=3), 'combat-popup-on-self': Setting(), 'combat-popup-on-mobs-by-you': Setting(), 'combat-popup-on-mobs-by-others': Setting(), 'combat-popup-on-players': Setting(), 'combat-popup-font': Setting(), 'combat-popup-font-weight': Setting(options=7), 'combat-popup-size': Setting(), 'combat-popup-words': Setting(), 'combat-popup-labels': Setting(),
        'combat-popup-skillchain-names': Setting(), 'combat-popup-timing': Setting(options=2), 'combat-popup-outline': Setting(),
        'combat-popup-duration': Setting(), 'combat-popup-fade': Setting(), 'combat-popup-columns': Setting(unnamed=True), 'combat-popup-height': Setting(),
        'combat-popup-spread': Setting(), 'combat-popup-y': Setting(), 'combat-popup-custom-colors': Setting(), 'combat-popup-dealt-color': Setting(),
        'combat-popup-taken-color': Setting(), 'combat-popup-recovery-color': Setting(), 'combat-popup-miss-color': Setting(),
        'combat-popup-critical-color': Setting(), 'combat-popup-burst-color': Setting(), 'combat-popup-skillchain-color': Setting(),
        'combat-popup-spell-color': Setting(), 'combat-popup-buff-color': Setting(),
        'combat-popup-debuff-color': Setting(),
        'combat-popup-show': Setting(unnamed=True, rows=rows(
            'damage', 'critical', 'burst', 'skillchain', 'spell', 'miss', 'recovery', 'buffs', 'debuffs')),
        'combat-popup-on-enemies': Setting(options=3),
        'aggression-colors': Setting(unnamed=True, rows=rows(
            'passive', 'aggressive', 'nm-passive', 'nm-aggressive', 'nm-placeholder', 'no-data')),
        'toughness-colors': Setting(unnamed=True, rows=rows(
            'unknown-level', 'too-weak', 'easy-prey', 'decent-challenge', 'even-match', 'tough', 'very-tough',
            'incredibly-tough')),
        'claim-colors': Setting(unnamed=True, rows=rows('unclaimed', 'claimed-others', 'claimed-yours', 'called-for-help')),
        'targeting-colors': Setting(unnamed=True, rows=rows(
            'not-targeted', 'targeted', 'locked-on', 'sub-target', 'out-of-range')),
        'entity-type-colors': Setting(unnamed=True, rows=rows(
            'mob', 'player', 'friend', 'party-member', 'npc-or-object', 'pet')),
        # The entity pages
        'visibility': Setting(entity=True, unnamed=True, rows=VISIBILITY_ROWS,
                              words={'nameplates': True, 'outlines': True}),
        'outline-colors': Setting(entity=True, unnamed=True),
        'design': Setting(entity=True, unnamed=True, words={'move-up': False, 'move-down': False}),
        'max-icons-shown': Setting(entity=True, kinds=('players', 'self'), words={'all': True}),
        'gray-name-by-hp': Setting(entity=True, kinds=('mobs', 'players', 'self', 'pets')),
        'unused-tags': Setting(entity=True, unnamed=True),
        'plate-status-background': Setting(entity=True), 'status-party-only': Setting(entity=True, kinds=('players',)),
        'shown-statuses': Setting(entity=True, unnamed=True, words={'buffs': True, 'debuffs': True}),
        'plate-bars': Setting(entity=True, unnamed=True, rows={**rows('bar-position', 'bar-padding', 'bar-width', 'bar-height', 'hp-color'),
                                                               'mp-color': ('players', 'self')}),
        'line-styles': Setting(entity=True, unnamed=True, rows=rows(
            'sync-line-style', 'line-visibility', 'alignment', 'font', 'font-style', 'text-size', 'icon-size', 'padding',
            'horizontal-offset', 'text-color', 'shadow-strength', 'shadow-color', 'glow-strength', 'glow-size',
            'glow-color', 'disable-glow-in-combat'), row_extra={'padding': 'tipBottomLine'},
            words={'do-not-sync': True, 'sync-with': True, 'uses-style': True}),
        'ornament': Setting(entity=True, unnamed=True, rows=rows('visibility', 'width', 'height', 'color')),
        'no-target': Setting(), 'not-targeted': Setting(), 'is-targeted': Setting(), 'fade-in': Setting(),
        'range': Setting(),
        'detection': Setting(unnamed=True, rows_fixed=True, rows=rows(
            'aggression', 'links', 'sight', 'true-sight', 'sound', 'scent', 'use-of-spells', 'use-of-abilities',
            'low-player-hp'),
            words={'senses': True, 'hide': True, 'show': True}),
        'badge-font': Setting(), 'badge-numbers': Setting(options=3), 'count-your-accuracy': Setting(),
        'weak-color': Setting(), 'resist-color': Setting(),
        'status-resist-color': Setting(), 'immune-color': Setting(),
        'weak-from': Setting(), 'resist-from': Setting(), 'max-elements': Setting(words={'none': True, 'all': True, 'some': False}),
        'status-table': Setting(unnamed=True, rows=rows(
            'paralyze', 'bind', 'silence', 'slow', 'poison', 'light-sleep', 'dark-sleep', 'blind', 'stun', 'gravity'),
            words={'weak': True, 'resist': True}),
        'respawn-timers': Setting(), 'show-while-invisible': Setting(), 'show-with-name-hidden': Setting(), 'timer-size': Setting(), 'up-time': Setting(),
        # User Interface
        'key': Setting(), 'hide-game-windows': Setting(), 'fishing-bar': Setting(options=3), 'fishing-bar-width': Setting(), 'fishing-bar-height': Setting(), 'fishing-bar-spent-opacity': Setting(), 'fishing-bar-background': Setting(), 'fishing-bar-x': Setting(), 'fishing-bar-y': Setting(), 'fishing-bar-draggable': Setting(), 'fishing-bar-font': Setting(), 'fishing-bar-text-size': Setting(), 'fishing-bar-line': Setting(), 'fishing-bar-catches': Setting(), 'fish-color-by-catch': Setting(), 'fish-small-color': Setting(), 'fish-large-color': Setting(), 'fish-item-color': Setting(), 'fish-monster-color': Setting(), 'fish-line-color': Setting(), 'fish-rod-color': Setting(), 'case-scale': Setting(), 'case-background': Setting(), 'case-move': Setting(), 'case-test': Setting(),
        'notice-style': Setting(options=2), 'notice-width': Setting(), 'notice-height': Setting(), 'notice-fit': Setting(options=2), 'notice-rounding': Setting(),
        'notice-bar': Setting(), 'notice-master-volume': Setting(), 'notice-seconds': Setting(), 'notice-fade': Setting(), 'notice-anchor': Setting(options=3),
        'notice-edge': Setting(options=2), 'notice-align': Setting(options=3), 'notice-most': Setting(), 'notice-test': Setting(),
        'friend-notice-online': Setting(), 'friend-notice-offline': Setting(), 'friend-notice-online-sound': Setting(),
        'friend-notice-offline-sound': Setting(), 'friend-notice-volume': Setting(), 'friends-included': Setting(),
        'party-notice': Setting(), 'party-notice-buttons': Setting(), 'party-notice-place': Setting(options=3),
        'party-notice-sound': Setting(), 'party-notice-volume': Setting(),
        'groups': Setting(unnamed=True, words={'note': True, 'help-on': True, 'help-off': True, 'starts-at': True,
                                               'row-tip': False}),
        'game-help': Setting(), 'auto-adjust': Setting(),
        'window-defaults': Setting(unnamed=True, words={'headsup-defaults': True, 'headsup-help': True,
                                                        'game-defaults': True}),
        'window-list': Setting(unnamed=True, words={'note': True, 'find': True, 'name-hint': True, 'all-windows': False,
                                                    'hide': True, 'keep': True, 'row-tip': False}),
        # Widget Panel and Widgets
        'theme': Setting(words={'built-in': True, 'custom': True, 'copy': True, 'copy-again': True, 'delete': True, 'rename': True}), 'window-type': Setting(), 'widget-background': Setting(), 'show-separator': Setting(options=4), 'title-font': Setting(), 'text-font': Setting(),
        'height': Setting(), 'font-ratio': Setting(), 'line-separation': Setting(), 'icon-scale': Setting(), 'widget-spacing': Setting(), 'panel-rounding': Setting(), 'widget-padding': Setting(), 'corner-rounding': Setting(), 'text-scale': Setting(), 'popup-width': Setting(), 'popup-height': Setting(), 'popup-rounding': Setting(),
        'hide-readout': Setting(), 'hide-chat-expanded': Setting(), 'shift-vanilla-ui': Setting(),
        'panel-position': Setting(options=3), 'vertical-position': Setting(), 'panel-width': Setting(), 'horizontal-position': Setting(),
        'background-style': Setting(options=3),
        'separator-style': Setting(options=5, nameless=frozenset({1, 2, 3})), 'theme-background': Setting(),
        'theme-top': Setting(), 'theme-middle': Setting(), 'theme-bottom': Setting(), 'background-opacity': Setting(),
        'theme-border-thickness': Setting(), 'window-rounding': Setting(), 'section-rounding': Setting(), 'content-rounding': Setting(),
        'popup-opacity': Setting(),
        'status-icons': Setting(words={'vanilla': True}),
        'theme-palette': Setting(unnamed=True, rows=rows(
            'under-line', 'glow-below', 'accent', 'accent-end', 'pill', 'pill-border', 'title', 'subtitle', 'divider',
            'panel-top', 'panel-bottom', 'panel-border', 'panel-outer', 'text', 'heading', 'tag-fill', 'tag-border',
            'tag-text', 'highlight', 'border-color')),
        'save-automatically': Setting(), 'save-changes': Setting(words={'save': True, 'revert': True}),
        'profile-files': Setting(unnamed=True, words={'profile': True, 'use': True, 'delete': True, 'new': True, 'name-hint': True, 'create': True, 'rename': True}),
        'hide-game-help': Setting(), 'position': Setting(), 'background': Setting(), 'help-rounding': Setting(), 'help-text-size': Setting(), 'anchor': Setting(options=3), 'full-width': Setting(), 'shrink-to-text': Setting(), 'help-width': Setting(), 'help-height': Setting(),
        'widget-tabs': Setting(unnamed=True, rows=rows(
            'name', 'edit', 'design', 'popup-design', 'icon', 'alignment', 'show-zone-id', 'wrap-text', 'include-pets', 'show-damage', 'reset-damage', 'fishing-baits', 'fishing-bait', 'fishing-rod', 'combine', 'linked-padding', 'visibility', 'detection-icons', 'blue-magic', 'blue-magic-color', 'blue-magic-learned', 'drop-rates-th', 'th-levels-listed', 'currency-1', 'currency-2', 'skill-shown', 'bar-position', 'skill-order', 'always-show-magic', 'bag-1', 'bag-2', 'custom-icons', 'ship', 'shop', 'turn-in-1', 'turn-in-2', 'local-timezone', 'secondary-timezone', '24-hour',
            'seconds', 'date-format', 'job-text', 'job-text-align', 'synced-level', 'earned-align', 'tnl-align', 'percent-align', 'per-hour-align', 'chain-align', 'bar-width', 'bar-height', 'bar-back', 'bar-color', 'bar-text', 'bar-text-align', 'mem-text', 'status-display', 'status-background', 'timer-format', 'active-only',
            'own-looks', 'widget-spacing', 'widget-padding', 'show-background', 'corner-rounding', 'primary-font', 'secondary-font', 'font-size', 'uniform-font', 'font-ratio', 'line-separation', 'icon-scale', 'popup-text-scale'), words={'clone': True, 'remove-copy': True, 'combine-none': True, 'link-disabled': True, 'main-weapon': True, 'design-status-timers': True, 'add-from': True, 'settings': True, 'unchanged': True,
                                    'popup-row-full': True, 'popup-new-row': True}),
        'trays': Setting(unnamed=True),
        'create-widget': Setting(words={'all-made': True}),
        # Mouse Cursor and HeadsUp Config
        'pointer-icon': Setting(options=3, nameless=frozenset({2})), 'pointer-size': Setting(), 'pointer-fix': Setting(), 'lock-cursor': Setting(), 'keep-pointer': Setting(),
        'enable-headsup': Setting(), 'font': Setting(), 'size': Setting(),
        'window-opacity': Setting(),
        'reset-all-settings': Setting(words={'note': True, 'reset-everything': True, 'keep-them': True}),
        'debug-report': Setting(words={'watch': True, 'stop': True, 'saved': True}),
        # Feedback
        'feedback-type': Setting(options=3), 'feedback-topic': Setting(options=6), 'feedback-text': Setting(unnamed=True),
        'send-feedback': Setting(words={'missing': True, 'sending': True, 'sent': True, 'failed': True}),
        'logging': Setting(words={'file': True}),
        'mobs-outlined': Setting(), 'meshes-outlined': Setting(), 'stencil-buffer': Setting(words={'available': True, 'missing': True}), 'nameplates': Setting(),
        'drawn': Setting(words={'in-scene': True, 'on-top': True}), 'game-s-names': Setting(words={'not-hooked': True}),
        'frame-time': Setting(), 'last-save': Setting(words={'key': True, 'keys': True}),
        'your-level': Setting(words={'unknown': True, 'sitting': True}),
    },
    lists={
        'plate-mode': List(4), 'popup-columns': List(3), 'popup-kinds': List(10), 'popup-targets': List(4), 'outline-mode': List(4, extra={3: 'tipOnClaimRows'}), 'color-source': List(8),
        'show-condition': List(13), 'ornament-place': List(5), 'plate-bar-place': List(3), 'align': List(3), 'font-style': List(3),
        'smoothness': List(4), 'bar-theme': List(6), 'bar-sections': List(3),
        'bar-widgets': List(20), 'plate-lines': List(3), 'job-text': List(3), 'exp-bar-text': List(5), 'target-shows': List(5), 'widget-parts': List(80), 'popup-cards': List(58), 'custom-icons': List(3), 'icon-sides': List(3), 'edit-side': List(2), 'own-background': List(3), 'widget-aligns': List(4), 'status-display': List(3), 'timer-format': List(3), 'fishing-baits': List(3), 'skill-bar-positions': List(2), 'skill-orders': List(4), 'blue-learned': List(2), 'drop-rates-th': List(3), 'th-levels-listed': List(3), 'detection-icons': List(8), 'tags': List(40),
        'setup-theme': List(5), 'setup-mob-plates': List(4), 'setup-mob-design': List(3), 'setup-outlines': List(4),
        'setup-outline-thickness': List(3), 'setup-cursor': List(4), 'setup-players': List(2), 'setup-self': List(3),
        'setup-player-icons': List(3), 'setup-line-kinds': List(3), 'setup-npcs': List(2), 'setup-pets': List(3), 'setup-panel': List(4), 'setup-nameplates': List(3), 'setup-pointer': List(2),
        'setup-widget-groups': List(4), 'notice-sounds': List(24), 'window-anchors': List(9),
    },
    words={'switched-off': True, 'switch-off': True, 'switch-on': True, 'switched-off-top-panel': True,
           'switched-off-headsup': True, 'key-add': True, 'key-waiting': True, 'always': True, 'never': True, 'conditions': True, 'checks-all': True, 'checks-none': True, 'checks-picked': True, 'local': True, 'themes': True, 'use-window-rounding': True, 'flexible': True, 'custom-color': True,
           'default': True, 'auto': True, 'nearest': True, 'any': True, 'reset-to-default': False, 'cutoff-off': True, 'weak-off': False,
           'weak-rank': False, 'resist-off': False, 'resist-rank': False, 'unused-tags-these': True, 'unused-tags-name': True, 'or': True,
           'reload': True, 'export': True,
           'setup-title': True, 'setup-step': True, 'setup-start': True, 'setup-skip': True, 'setup-back': True,
           'setup-next': True, 'setup-finish': True, 'setup-custom': True, 'setup-zoom': True, 'setup-cancel': True, 'setup-warning': True,
           'setup-advanced': True, 'setup-simple': True,
           'setup-step-welcome': True, 'setup-step-theme': True, 'setup-step-nameplates': True, 'setup-step-top-panel': True,
           'setup-step-options': True,
           'setup-choice-theme': True, 'setup-choice-nameplates': True, 'setup-choice-mob-plates': True, 'setup-choice-mob-design': True,
           'setup-choice-outlines': True, 'setup-choice-outline-thickness': True, 'setup-choice-cursor': True,
           'setup-choice-players': True, 'setup-choice-self': True, 'setup-choice-player-icons': True, 'setup-choice-npcs': True, 'setup-choice-pets': True,
           'setup-choice-panel': True, 'setup-choice-pointer': True,
           'sends-packets': True, 'sends-auto-check': False, 'sends-look-up-players': False, 'sends-conquest': False, 'sends-world-conquest': False, 'sends-turn-ins': False,
           'sends-currencies': False},
)


def kind_bits(kinds) -> int:
    return sum(1 << KINDS.index(kind) for kind in kinds)


def pascal(key: str) -> str:
    name = ''.join(part[:1].upper() + part[1:] for part in key.split('-'))
    return 'N' + name if name[:1].isdigit() else name


class Reader:
    def __init__(self, source: str, pieces: Pieces, version: str = None):
        self.source = source
        self.pieces = pieces
        self.version = version
        self.placed = {}  # setting key: the card it is in, for "used twice"
        self.seen_cards = set()

    def bad(self, message: str):
        raise DataError(f'{self.source}: {message}')

    def fields(self, value, what: str, allowed):
        if not isinstance(value, dict):
            self.bad(f'{what} must be an object')
        for field in value:
            if field not in allowed:
                self.bad(f'{what} has an unknown field "{field}"')

    def key(self, value, what: str) -> str:
        key = value.get('key')
        if key is None:
            self.bad(f'{what} has no key')
        if not isinstance(key, str) or not KEY.match(key):
            self.bad(f'the key "{key}" must be lower-case letters, digits and single hyphens')
        return key

    def text(self, value, field: str, owner: str, kinds=None):
        """A name or a tip: text, or where kinds are given, text by kind that covers them."""
        if field not in value:
            return None
        text = value[field]
        if isinstance(text, dict):
            if kinds is None:
                self.bad(f'the {self.field_name(field)} of {owner} is by kind, which only the entity cards have')
            for kind, part in text.items():
                if kind not in KINDS:
                    self.bad(f'the {self.field_name(field)} of {owner} names "{kind}", which is no kind')
                self.plain(part, field, owner)
            for kind in kinds:
                if kind not in text:
                    self.bad(f'the {self.field_name(field)} of {owner} names no text for "{kind}"')
            return {kind: text[kind] for kind in KINDS if kind in text}
        self.plain(text, field, owner)
        return text

    def plain(self, text, field: str, owner: str):
        if not isinstance(text, str) or not text:
            self.bad(f'the {self.field_name(field)} of {owner} must be text')
        if field == 'name' and ID_MARK in text:
            self.bad(f'the name of {owner} holds "{ID_MARK}"')

    @staticmethod
    def field_name(field: str) -> str:
        return {'tipOnClaimRows': 'claim rows\' tip', 'tipBottomLine': 'bottom line\'s tip'}.get(field, field)

    def kinds(self, value, owner: str):
        if 'kinds' not in value:
            return None
        kinds = value['kinds']
        if not isinstance(kinds, list) or not all(isinstance(kind, str) for kind in kinds):
            self.bad(f'the kinds of {owner} must be a list of kinds')
        for kind in kinds:
            if kind not in KINDS:
                self.bad(f'the kinds of {owner} name "{kind}", which is none')
        return tuple(kind for kind in KINDS if kind in kinds)

    def named(self, value, owner: str, has_name: bool, kinds=None):
        name = self.text(value, 'name', owner, kinds)
        if has_name and name is None:
            self.bad(f'{owner} has no name')
        return name

    def layout(self, top) -> Layout:
        if not isinstance(top, dict) or set(top) != {'version', 'pages', 'entity', 'lists', 'words'}:
            self.bad('the top level must be an object with version, pages, entity, lists and words')
        version = top['version']
        if not isinstance(version, str) or not version:
            self.bad('the version must be text')
        if self.version is not None and version != self.version:
            self.bad(f'version {version} is not the plugin\'s {self.version}: run tools/gen_window.py --format')
        self.fields(top['entity'], 'the entity part', ('cards',))
        pages = self.pages(top['pages'])
        entity = self.cards(top['entity'].get('cards'), 'the entity cards', in_entity=True)
        self.left_out()
        return Layout(pages, entity, self.lists(top['lists']), self.window_words(top['words']), version)

    def listed(self, value, what: str) -> list:
        if not isinstance(value, list):
            self.bad(f'{what} must be a list')
        return value

    def pages(self, value) -> list:
        pages, seen = [], set()
        for number, page in enumerate(self.listed(value, 'pages'), start=1):
            if isinstance(page, dict) and 'key' not in page:
                self.bad(f'page {number} has no key')
            self.fields(page, f'page {number}', ('key', 'name', 'child', 'description', 'cards'))
            key = self.key(page, f'page {number}')
            owner = f'the page "{key}"'
            if key not in self.pieces.pages:
                self.bad(f'"{key}" is no page')
            if key in seen:
                self.bad(f'{owner} is used twice')
            seen.add(key)
            child = page.get('child', False)
            if not isinstance(child, bool):
                self.bad(f'the child of {owner} must be true or false')
            description = page.get('description')
            if description is not None:
                self.plain(description, 'description', owner)
            entry = Entry(key=key, name=self.named(page, owner, True), child=child, description=description)
            if key in KINDS:
                if 'cards' in page:
                    self.bad(f'{owner} shares the entity cards and cannot have cards of its own')
            else:
                entry.cards = self.cards(page.get('cards'), owner, in_entity=False, page=key)
                if not entry.cards and description is None:
                    self.bad(f'{owner} has no cards')
            pages.append(entry)
        for key in self.pieces.pages:
            if key not in seen:
                self.bad(f'the page "{key}" is left out')
        return pages

    def cards(self, value, where: str, in_entity: bool, page: str = None) -> list:
        if value is None:
            return []
        cards = []
        for number, card in enumerate(self.listed(value, f'the cards of {where}'), start=1):
            if isinstance(card, dict) and 'key' not in card:
                self.bad(f'card {number} of {where} has no key')
            key = card.get('key') if isinstance(card, dict) else None
            self.fields(card, f'the card "{key}"', ('key', 'name', 'description', 'kinds', 'settings'))
            key = self.key(card, f'card {number} of {where}')
            owner = f'the card "{key}"'
            if key in self.seen_cards:
                self.bad(f'{owner} is used twice')
            self.seen_cards.add(key)
            kinds = self.kinds(card, f'"{key}"')
            if kinds is not None and not in_entity:
                self.bad(f'"{key}" has kinds, which only the entity cards have')
            description = card.get('description')
            if description is not None:
                self.plain(description, 'description', owner)
            entry = Entry(key=key, name=self.named(card, owner, True), description=description, kinds=kinds,
                          piece=key if key in self.pieces.cards else None)
            place = f'card {key}, ' + (f'page {page}' if page else 'the entity cards')
            entry.settings = [self.setting(setting, key, place, in_entity, kinds)
                              for setting in self.listed(card.get('settings', []), f'the settings of {owner}')]
            if not entry.settings:
                self.bad(f'{owner} has no settings')
            cards.append(entry)
        return cards

    def setting(self, value, card: str, place: str, in_entity: bool, card_kinds) -> Entry:
        key = value.get('key') if isinstance(value, dict) else None
        if isinstance(value, dict) and key is None:
            self.bad(f'a setting of {place} has no key')
        known = self.pieces.settings.get(key)
        allowed = ['key', 'name', 'tip', 'kinds', 'indent']
        if known is not None:
            allowed += (['options'] if known.options else []) + (['rows'] if known.rows else []) + (
                ['words'] if known.words else [])
        self.fields(value, f'the setting "{key}"', allowed)
        key = self.key(value, f'a setting of {place}')
        if known is None:
            self.bad(f'"{key}" is no key of any setting ({place})')
        if key in self.placed:
            self.bad(f'the setting "{key}" is used twice (cards {self.placed[key]} and {card})')
        self.placed[key] = card
        owner = f'"{key}"'
        if known.entity and not in_entity:
            self.bad(f'{owner} is an entity\'s design and can only go in the entity cards ({place})')
        kinds = self.kinds(value, owner)
        if kinds is not None and not in_entity:
            self.bad(f'{owner} has kinds, which only the entity cards have')
        if known.kinds is not None and kinds != known.kinds:
            self.bad(f'{owner} must name the kinds the code has it on: {", ".join(known.kinds)}')
        shown = None
        if in_entity:
            shown = tuple(kind for kind in KINDS if (card_kinds is None or kind in card_kinds) and (
                kinds is None or kind in kinds))
            if not shown:
                self.bad(f'{owner} shows on no page: the kinds of its card leave none of its own')
            if not known.entity and len(shown) != 1:
                self.bad(f'{owner} would show on {len(shown)} pages: a setting that is not of an entity\'s design needs '
                         'one kind in the entity cards, on it or on its card')
        indent = value.get('indent', False)
        if not isinstance(indent, bool):
            self.bad(f'the indent of {owner} must be true or false')
        entry = Entry(key=key, kinds=kinds, indent=indent, tip=self.text(value, 'tip', owner, shown))
        entry.name = self.named(value, f'the setting "{key}"', not known.unnamed, shown)
        if known.unnamed and entry.name is not None:
            self.bad(f'the setting "{key}" has a name, and the code shows none')
        entry.options = self.options(value.get('options', []), owner, known.options, known.nameless, {})
        if known.rows:
            entry.rows = self.rows(value.get('rows', []), key, known, shown)
        if known.words:
            entry.words = self.words(value.get('words', []), known.words, f' of "{key}"')
        return entry

    def options(self, value, owner: str, count: int, nameless, extra) -> list:
        listed = self.listed(value, f'the options of {owner}')
        if len(listed) != count:
            self.bad(f'{owner} lists {len(listed)} options, and the control has {count}')
        options = []
        for index, option in enumerate(listed):
            what = f'option {index + 1} of {owner}'
            if isinstance(option, dict):
                for field in option:
                    if field in extra.values() and extra.get(index) != field:
                        holder = next(i for i, f in extra.items() if f == field)
                        self.bad(f'"{field}" belongs only to option {holder + 1} of {owner}')
            self.fields(option, what, ('name', 'tip') + ((extra[index],) if index in extra else ()))
            name = self.named(option, what, index not in nameless)
            if index in nameless and name is not None:
                self.bad(f'{what} has a name, and the control shows its own')
            options.append(Entry(name=name, tip=self.text(option, 'tip', what),
                                 extra=self.text(option, extra[index], what) if index in extra else None))
        return options

    def rows(self, value, setting: str, known: Setting, shown) -> list:
        rows, seen = [], set()
        for number, row in enumerate(self.listed(value, f'the rows of "{setting}"'), start=1):
            key = row.get('key') if isinstance(row, dict) else None
            extra = known.row_extra.get(key)
            self.fields(row, f'the row "{key}" of "{setting}"', ('key', 'name', 'tip', 'kinds') + ((extra,) if extra else ()))
            key = self.key(row, f'row {number} of "{setting}"')
            owner = f'the row "{key}" of "{setting}"'
            if key not in known.rows:
                self.bad(f'"{key}" is no row of "{setting}"')
            if key in seen:
                self.bad(f'{owner} is used twice')
            seen.add(key)
            kinds = self.kinds(row, owner)
            if known.rows[key] is None and kinds is not None:
                self.bad(f'{owner} has kinds, and the code has it on every kind its setting is on')
            if known.rows[key] is not None and kinds != known.rows[key]:
                self.bad(f'{owner} must name the kinds the code has it on: {", ".join(known.rows[key])}')
            row_shown = None if shown is None else tuple(k for k in shown if kinds is None or k in kinds)
            entry = Entry(key=key, kinds=kinds, name=self.named(row, owner, True, row_shown),
                          tip=self.text(row, 'tip', owner, row_shown),
                          extra=self.text(row, extra, owner, row_shown) if extra else None)
            rows.append(entry)
        for key in known.rows:
            if key not in seen:
                self.bad(f'the row "{key}" of "{setting}" is left out')
        if known.rows_fixed and [row.key for row in rows] != list(known.rows):
            self.bad(f'the rows of "{setting}" come in the code\'s order: {", ".join(known.rows)}')
        return rows

    def words(self, value, known: dict, of: str) -> list:
        words, seen = [], set()
        for number, word in enumerate(self.listed(value, f'the words{of}'), start=1):
            key = word.get('key') if isinstance(word, dict) else None
            self.fields(word, f'the word "{key}"{of}', ('key', 'name', 'tip'))
            key = self.key(word, f'word {number}{of}')
            owner = f'the word "{key}"{of}'
            if key not in known:
                self.bad(f'"{key}" is no word{of}')
            if key in seen:
                self.bad(f'{owner} is used twice')
            seen.add(key)
            name = self.named(word, owner, known[key])
            if not known[key] and name is not None:
                self.bad(f'{owner} has a name, and the code shows only its tip')
            words.append(Entry(key=key, name=name, tip=self.text(word, 'tip', owner)))
        for key in known:
            if key not in seen:
                self.bad(f'the word "{key}"{of} is left out')
        return words

    def lists(self, value) -> list:
        lists, seen = [], set()
        for number, listed in enumerate(self.listed(value, 'lists'), start=1):
            key = listed.get('key') if isinstance(listed, dict) else None
            self.fields(listed, f'the list "{key}"', ('key', 'options'))
            key = self.key(listed, f'list {number}')
            if key not in self.pieces.lists:
                self.bad(f'"{key}" is no list')
            if key in seen:
                self.bad(f'the list "{key}" is used twice')
            seen.add(key)
            known = self.pieces.lists[key]
            lists.append(Entry(key=key, options=self.options(listed.get('options', []), f'the list "{key}"',
                                                             known.options, known.nameless, known.extra)))
        for key in self.pieces.lists:
            if key not in seen:
                self.bad(f'the list "{key}" is left out')
        return lists

    def window_words(self, value) -> list:
        return self.words(value, self.pieces.words, '')

    def left_out(self):
        for key in self.pieces.settings:
            if key not in self.placed:
                self.bad(f'the setting "{key}" is left out')
        for key, card in self.pieces.cards.items():
            if card.switch and key not in self.seen_cards:
                self.bad(f'the card "{key}" is left out: its switch is the only one of its setting')


def parse(text: str, source: str = SOURCE, pieces: Pieces = PIECES, version: str = None) -> Layout:
    """The file's layout; with a version, the file must be of it."""
    try:
        top = json.loads(text)
    except json.JSONDecodeError as error:
        raise DataError(f'{source}: not JSON ({error})') from None
    return Reader(source, pieces, version).layout(top)


PLUGIN_VERSION = re.compile(r'constexpr const char\* kVersion\s*=\s*"([0-9.]+)";')


def plugin_version(source: str) -> str:
    """kVersion as src/plugin.cpp writes it."""
    found = PLUGIN_VERSION.search(source)
    if found is None:
        raise DataError('src/plugin.cpp: no kVersion')
    return found.group(1)


def c_text(text) -> str:
    return 'nullptr' if text is None else c_string(text)


def generate(layout: Layout, pieces: Pieces = PIECES, text: str = ''):
    """The enums of every piece the code draws, the file's tables in its order, and for a developer's build what a
    reader of the file takes from the code, with the file itself."""
    with_rows = [key for key, setting in pieces.settings.items() if setting.rows]
    words = [(pascal(key), key) for key in pieces.words] + [
        (pascal(setting) + pascal(word), word) for setting in pieces.settings for word in pieces.settings[setting].words]
    header = ['// Generated by tools/gen_window.py from data/settings_window.json. Do not edit.', '#pragma once', '',
              '#include <cstdint>', '', 'namespace headsup', '{']

    def enum(name, kind, values):
        header.extend([f'enum class {name} : {kind}', '{'] + [f'    {value},' for value in values] + ['};'])

    enum('CardPiece', 'uint8_t', ['Plain'] + [pascal(key) for key in pieces.cards])
    enum('SettingPiece', 'uint16_t', [pascal(key) for key in pieces.settings])
    header.append(f'constexpr int kSettingPieceCount = {len(pieces.settings)};')
    enum('WindowList', 'uint8_t', [pascal(key) for key in pieces.lists])
    enum('WindowWord', 'uint16_t', [name for name, _ in words])
    for setting in with_rows:
        enum(pascal(setting) + 'Row', 'uint16_t', [pascal(row) for row in pieces.settings[setting].rows])
    header += ['}', '']

    by_kind = []  # the arrays of text by kind

    def text_by_kind(text):
        if not isinstance(text, dict):
            return 'nullptr'
        by_kind.append('{' + ', '.join(c_text(text.get(kind)) for kind in KINDS) + '}')
        return f'kByKind{len(by_kind) - 1}'

    def shared(text):
        return 'nullptr' if isinstance(text, dict) else c_text(text)

    def bits(kinds):
        return 'kEveryKind' if kinds is None else str(kind_bits(kinds))

    options, rows, settings, cards, pages, lists, layout_words = [], [], [], [], [], [], []

    def add_options(entries):
        first = len(options)
        options.extend(f'    {{{c_text(o.name)}, {c_text(o.tip)}, {c_text(o.extra)}}},' for o in entries)
        return first

    for listed in layout.lists:
        first = add_options(listed.options)
        lists.append(f'    {{WindowList::{pascal(listed.key)}, {first}, {len(listed.options)}}},')
    all_cards = [card for page in layout.pages for card in page.cards] + layout.entity
    for card in all_cards:
        cards.append(f'    {{CardPiece::{pascal(card.piece) if card.piece else "Plain"}, "{card.key}", '
                     f'{c_text(card.name)}, {c_text(card.description)}, {bits(card.kinds)}, {len(settings)}, '
                     f'{len(card.settings)}}},')
        for s in card.settings:
            known = pieces.settings[s.key]
            first_option = add_options(s.options)
            first_row = len(rows)
            for row in s.rows:
                rows.append(f'    {{static_cast<uint16_t>({pascal(s.key)}Row::{pascal(row.key)}), "{row.key}", '
                            f'{shared(row.name)}, {shared(row.tip)}, {text_by_kind(row.name)}, {text_by_kind(row.tip)}, '
                            f'{c_text(row.extra)}, {bits(row.kinds)}}},')
            settings.append(f'    {{SettingPiece::{pascal(s.key)}, "{s.key}", {shared(s.name)}, {shared(s.tip)}, '
                            f'{text_by_kind(s.name)}, {text_by_kind(s.tip)}, {bits(s.kinds)}, '
                            f'{"true" if known.entity else "false"}, {first_option}, {len(s.options)}, {first_row}, '
                            f'{len(s.rows)}, {"true" if s.indent else "false"}}},')
            for word in s.words:
                layout_words.append(f'    {{WindowWord::{pascal(s.key) + pascal(word.key)}, {c_text(word.name)}, '
                                    f'{c_text(word.tip)}}},')
    entity_first = len(cards) - len(layout.entity)
    for page in layout.pages:
        first, count = (entity_first, len(layout.entity)) if page.key in KINDS else (
            sum(len(p.cards) for p in layout.pages[:layout.pages.index(page)]), len(page.cards))
        pages.append(f'    {{Page::{pieces.pages[page.key]}, "{page.key}", {c_text(page.name)}, '
                     f'{c_text(page.description)}, {"true" if page.child else "false"}, {first}, {count}}},')
    for word in layout.words:
        layout_words.append(f'    {{WindowWord::{pascal(word.key)}, {c_text(word.name)}, {c_text(word.tip)}}},')

    tables = ['// Generated by tools/gen_window.py from data/settings_window.json. Do not edit.']
    tables += [f'constexpr const char* kByKind{i}[] = {array};' for i, array in enumerate(by_kind)]
    for name, kind, lines in (('kLayoutOptions', 'LayoutOption', options), ('kLayoutRows', 'LayoutRow', rows),
                              ('kLayoutSettings', 'LayoutSetting', settings), ('kLayoutCards', 'LayoutCard', cards),
                              ('kLayoutPages', 'LayoutPage', pages), ('kLayoutLists', 'LayoutList', lists),
                              ('kLayoutWords', 'LayoutWord', layout_words)):
        tables += [f'constexpr {kind} {name}[] = {{'] + lines + ['};']
    reader = ['// Generated by tools/gen_window.py from data/settings_window.json. Do not edit.',
              '// What a reader of a developer\'s copy of the file takes from the code, and the file itself.',
              'constexpr SettingRule kSettingRules[] = {']
    reader += [f'    {{{"true" if s.rows_fixed else "false"}, {bits(s.kinds)}}},' for s in pieces.settings.values()]
    reader += ['};', 'constexpr CardPiece kSwitchedCards[] = {']
    reader += [f'    CardPiece::{pascal(key)},' for key, card in pieces.cards.items() if card.switch]
    reader += ['};', 'constexpr ListKey kListKeys[] = {']
    reader += [f'    {{WindowList::{pascal(key)}, "{key}"}},' for key in pieces.lists]
    reader += ['};', 'constexpr WordKey kWordKeys[] = {']
    reader += [f'    {{WindowWord::{pascal(key)}, "{key}", nullptr}},' for key in pieces.words]
    reader += [f'    {{WindowWord::{pascal(setting) + pascal(word)}, "{word}", "{setting}"}},'
               for setting in pieces.settings for word in pieces.settings[setting].words]
    reader += ['};', f'constexpr const char* kLayoutVersion = {c_text(layout.version)};',
               f'constexpr const char* kLayoutText = {c_string(text)};']
    return '\n'.join(header) + '\n', '\n'.join(tables) + '\n', '\n'.join(reader) + '\n'


def format_value(value, indent: int) -> str:
    pad, inner = '  ' * indent, '  ' * (indent + 1)

    def ordered(entry: dict):
        known = [field for field in FIELDS if field in entry] + [kind for kind in KINDS if kind in entry]
        return known + sorted(field for field in entry if field not in known)

    def leaf(item) -> bool:
        return not isinstance(item, (dict, list)) or (
            isinstance(item, list) and all(not isinstance(i, (dict, list)) for i in item))

    if isinstance(value, dict):
        fields = ordered(value)
        if all(leaf(value[field]) for field in fields):
            return '{' + ', '.join(f'{json.dumps(f)}: {json.dumps(value[f], ensure_ascii=False)}' for f in fields) + '}'
        lines = [f'{inner}{json.dumps(f)}: {format_value(value[f], indent + 1)}' for f in fields]
        return '{\n' + ',\n'.join(lines) + f'\n{pad}}}'
    if isinstance(value, list) and not leaf(value):
        return '[\n' + ',\n'.join(inner + format_value(item, indent + 1) for item in value) + f'\n{pad}]'
    return json.dumps(value, ensure_ascii=False)


def format_file(tree) -> str:
    return format_value(tree, 0) + '\n'


def main(argv) -> int:
    if len(argv) > 2 or (len(argv) == 2 and argv[1] != '--format'):
        print('usage: gen_window.py [--format]', file=sys.stderr)
        return 2
    root = pathlib.Path(__file__).resolve().parent.parent
    path = root / 'data' / 'settings_window.json'
    try:
        version = plugin_version((root / 'src' / 'plugin.cpp').read_text(encoding='utf-8'))
        text = path.read_text(encoding='utf-8')
        if len(argv) == 2:
            try:
                tree = json.loads(text)
            except json.JSONDecodeError as error:
                raise DataError(f'{SOURCE}: not JSON ({error})') from None
            if isinstance(tree, dict):
                tree['version'] = version
            path.write_text(format_file(tree), encoding='utf-8')
            text = path.read_text(encoding='utf-8')
        layout = parse(text, version=version)
    except (OSError, DataError) as error:
        print(f'gen_window: {error}', file=sys.stderr)
        return 1
    header, tables, reader = generate(layout, PIECES, text)
    out = root / 'src' / 'generated'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'window_pieces.h').write_text(header, encoding='utf-8')
    (out / 'window_layout.inc').write_text(tables, encoding='utf-8')
    (out / 'window_file.inc').write_text(reader, encoding='utf-8')
    cards = sum(len(page.cards) for page in layout.pages) + len(layout.entity)
    print(f'window: {len(layout.pages)} pages, {cards} cards, {len(PIECES.settings)} settings -> {out}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
