# Credits and licenses

HeadsUp is free software under the GNU General Public License, version 3 or later (see `LICENSE`).

- **Mob data, experience tables, /check rules, zone names, regions, weather pools, player titles and spell
  durations:** generated from Phoenix (phoenixffxi/Phoenix, GPL-3.0) by its own map server, except the zone names,
  regions, weather pools and titles, which are read from its source, data and SQL files, and the spell durations, which
  its own Lua duration routines give; the aggro and /check logic and how the weather is rolled follow Phoenix's source.
- **The search server's protocol:** the ID list request and answer, and the game's Blowfish variant with its starting
  tables (`src/ffxi_blowfish_tables.inc`), follow LandSandBoat (LandSandBoat/server, GPL-3.0): `src/common/blowfish.cpp`,
  `src/search/search_handler.cpp` and `src/search/packets/search_list.cpp`.
- **The game's model files:** how a model is found from its number and read (the file tables, the race and gear
  tables in `FFXiMain.dll`, skeletons, meshes, pictures and animations) follows Xim by Asura.Aamace (GPL-3.0,
  https://xim.pages.dev) and Vanalytics by Soverance (MIT, https://github.com/Soverance/Vanalytics), checked against
  the game's own files.
- **Ashita SDK:** AshitaXI/Ashita-v4beta at commit 4171c74 (LGPL-3.0), with the DirectX 8 SDK headers it ships,
  fetched into `third_party/ashita-sdk` by `tools/ashita-sdk/fetch.sh` when HeadsUp is built.
- **Fonts:** Montserrat, Marcellus SC, Cinzel, Cormorant SC, Atkinson Hyperlegible, Atkinson Hyperlegible Next and
  Barlow Condensed, bundled in `third_party/fonts` under the SIL Open Font License 1.1 (their notices ship beside
  them).
- **Status icons:** the HD, Tetsouou and XIView packs in `resources/icons/status` and the buff and debuff
  backgrounds (`BuffIcon.png`, `DebuffIcon.png`) are XIUI 1.8.4's (tirem/xiui, MIT License, see
  `third_party/xiui-icons/LICENSE`); its Tetsouou pack credits Tesouou on FFXIAH HD. Which statuses are debuffs
  (`kDebuffs` in `src/status_icons.cpp`) is copied from XIUI's `libs/bufftable.lua`.
- **Disconnecting icon:** `resources/icons/link_dead.png` is the game's own red circle (the 32x32 square at (0, 96) of
  `MENU ustatsHD` in `ROM/119/51.DAT`), upscaled with Real-ESRGAN's x4plus-anime model.
