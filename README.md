# MMQ: The Isle Edition

**A free map companion and encrypted pack tracker for *The Isle* (Evrima).**
Made to look and work like Mini Map Quest, the Tarkov map app, so anyone who knows MMQ feels at home. Version 1.5.

One small Windows program (MiniMapQuest_TheIsle.exe, about 0.8 MB). Nothing to install, no account, no ads, no payment.
It does not start with Windows, and it does not touch your audio.

[![MMQ.live Discord](https://img.shields.io/badge/Discord-MMQ.live-5865F2?logo=discord&logoColor=white)](https://discord.gg/W92PBZqf2f)

---

## New to *The Isle*? Here's what players actually use this for

*The Isle* is a dinosaur survival game. **You play as a dinosaur.** You hatch small, grow up (Hatchling, Juvenile, Sub-adult, Adult),
find food and water, and try not to get eaten by other players' dinosaurs. Players who group together are a **pack** (carnivores) or a **herd** (herbivores).

The game itself gives you **no minimap and no compass on the HUD**. So players constantly ask:

| Question players have | How this app answers it |
|---|---|
| *Where am I on the map?* | Your position marker on the Gateway map, updated whenever you copy your location in game. |
| *Where is my pack?* | Live packmate dots with names, dinosaur tags (e.g. Carno · Adult), distance and direction. |
| *Which way do I walk to the water / nest / my friend?* | Click a pin or packmate: you get **distance (m), compass bearing (e.g. NE 45°)** and an **ETA**. |
| *Where did I see that body / nest / dangerous pack?* | **Survival pins**: Sanctuary, Migration Zone, Water Source, Nest, Corpse / Food, Danger / KOS Pack, Custom. Pins can be shared with the pack. |
| *Where have I walked?* | A breadcrumb trail behind you (and behind packmates). |
| *Which way is north?* | A compass ring around your marker, so you can match it with the in-game scent compass (**Q**). |

Words you will see:
- **Gateway**: the main Evrima map (island).
- **Sanctuary**: a safer area meant for young dinosaurs.
- **Migration Zone**: an area where the game wants dinosaurs to move to find food.
- **KOS**: "kill on sight", a hostile player or pack.

## Quick start (30 seconds)

1. Double-click **MiniMapQuest_TheIsle.exe**.
2. On first run it offers to **download the Gateway map** from VulnonaMAP. Choose **Yes** for the real map picture, or **No** to use the built-in stylized map (works offline). You can download later with the **Get map** button or Menu, *Download Gateway map*.
3. Click **?** (or press **F1**) any time for the Quick Start help inside the app.

### Try it without the game: Demo Mode

You don't need *The Isle* installed to test this.
Click **Demo** in the toolbar (or Menu, *Demo Mode*, or run the exe with the --demo option).
A simulated dinosaur walks around Gateway, leaves a trail, and three simulated packmates
(**Rexy** Carno · Adult, **Spike** Stego · Sub, **Sky** Ptera · Juvie) move around it.
Try zooming, clicking packmates to navigate to them, right-clicking to drop pins and pings, and the roster panel.
If you also join a pack room while in Demo Mode, your simulated position is shared with that room, so two PCs can test pack sync.

## Using it with *The Isle*

1. Set *The Isle* to **Borderless Windowed** (or Windowed). Overlays cannot draw over exclusive fullscreen.
2. Put this window on top of the game (it is always-on-top by default) or on a second monitor.
3. In game, press **Tab** to open the Status panel and **click the Asset Location numbers**. The game copies your X, Y, Z to the Windows clipboard.
4. The app notices the new clipboard text and moves your marker. You never paste anything.
   (Some players mention a bindable "Copy Location" key; sources disagree on whether it exists. Either way the coordinates land on the clipboard and the app picks them up.)

Position only updates when you copy it, so the status bar shows **"updated … ago"**, and old packmate positions fade.

The parser accepts:
- Evrima: -123,456.789, 123,456.789, 12,345.6
- European formats: -123.456,789, 123.456,789, 12.345,6 and -123 456,789, … as well as apostrophes, non-breaking spaces and the Unicode minus
- Optional "Asset Location:" prefix and X=…, Y=…, Z=… labels
- Legacy: (Lat: -123,456.789 Long: 123,456.789 Alt: 12.345)

Other text you copy (chat, links, notes) is ignored.

## Controls

| Action | How |
|---|---|
| Move window | Drag the title bar |
| Resize | Drag any edge or corner |
| Zoom | Mouse wheel (or + / -) |
| Pan | Drag the map (your next GPS copy still snaps back to you while Snap & zoom on GPS copy is on) |
| Snap & zoom on GPS copy | On by default. Menu > View > Snap & zoom on GPS copy turns it off or on |
| Navigate to a pin or packmate | Click it (distance, bearing, ETA appear at the bottom). Esc clears the target. |
| Add pin / ping / navigate | Right-click the map |
| Ping / rally at a spot | Double-click the map (sent to the pack if you are in a room) |
| Whole map | Menu, *Show whole map*, or double-click the title bar |
| All settings | **Menu** button (Map & Style, View, Layers & Customization, Pack / Multiplayer Room, Overlay & Hotkeys, Help & Credits) |
| Help | **?** button or F1 |
| Floating Mini-Map | Gold **Mini** button (top right) or Num0. Opens a separate Mini-Map window. The main map stays open. |
| Layers | **Layers** button (bottom left), the bottom-bar layer chips, or Menu > Layers & Customization |
| Customize a layer | Right-click a bottom-bar layer chip, or click its color swatch or gear in the Layers panel: Color, Size, Opacity, Reset to Default |
| Map Style | **Detailed / Light / Dark** picker (top bar), or Menu > Map & Style |
| Marker sizes | **Markers** button (bottom bar): S / M / L / XL or +/-10% for player, packmates, POIs and pins |
| Quests & Survival Goals | **Quests** button (bottom bar) - placeholder for future Isle objectives |

## Version 1.5: Snap & zoom on GPS copy

- **Snap & zoom on GPS copy (on by default):** every time you copy your Asset Location in game, the main map jumps straight to your player pin **and zooms in to 335%** of the whole-map (Fit) view. If you are already zoomed in closer than 335%, it centers on you and keeps your closer zoom; it never zooms out.
- **Panning does not turn it off.** Drag the map to scout the island, and your next GPS copy still snaps back to you and zooms in. Clicking GPS again while standing still (same coordinates) also snaps back.
- **Toggle:** **Menu > View > Snap & zoom on GPS copy**. The choice is saved in `MiniMapQuest_TheIsle.ini` as `snap_zoom_gps=1` (on) or `snap_zoom_gps=0` (off).
- **Follow me (keep centered)** is a separate option and stays off by default. When it is on, the map stays centered on you after every position update, but dragging the map turns it off, and it never changes your zoom. **Snap & zoom on GPS copy** works whether Follow me is on or off.
- Demo Mode's simulated walking never snaps or zooms the map; only real GPS copies from the clipboard do.

## Version 1.4: all-in-one update

- **Menu wording:** **Pack / Multiplayer Room**, with **Join / create Multiplayer Room (Pack)...**.
- **Pins and favorite icons:** right-click a custom pin for **Edit Pin...** (label, color, size 1x / 2x / 3x, optional favorite star) or **Delete Pin**. Right-click near a built-in POI, water, sanctuary, migration or food icon for **Highlight / Favorite: 1x (Normal)**, **2x (Double)** or **3x (Triple ★)**. Pin edits stay in `pins_isle.json`; icon highlights stay in `icon_favorites.json`. (GUI overhaul, per-layer customization, map styles)

Version 1.4 combines everything from the earlier map-style and playtester update with the complete GUI overhaul.

- **Complete GUI overhaul, matching the Tarkov Mini Map Quest theme:** the same dark bar and button palette, square buttons, gold **Mini** button, Segoe UI and panel borders.
- **No more duplicate controls:** the top bar holds the title, the live coordinates, the **Detailed / Light / Dark** Map Style picker, **Menu**, **Mini**, **?**, and the window buttons. The bottom bar holds the quick layer chips (**Layers**, **Sanctuaries**, **Migrations**, **Water**, **Food**, **Regions**, **POIs**, **Pack**, **Trail**) plus zoom, **Center** and fit. The old right-edge strip is gone.
- **Regrouped Menu:** Map & Style, View, Layers & Customization, Pack / Multiplayer Room, Overlay & Hotkeys, Help & Credits.
- **Solid main map:** the main map is always drawn at 100% opacity, and the main-map opacity control is removed. The floating Mini-Map keeps its own opacity setting.
- **Per-layer customization:** right-click any bottom-bar layer chip, or click the color swatch or gear icon in the **Layers** panel, to change that layer's **Color** (12 swatches or a hex code), **Size** (60-200%), and **Opacity** (15-200%), or **Reset to Default**. Changes show on the map right away and are saved in the `[layer_styles]` section of MiniMapQuest_TheIsle.ini. Menu > Layers & Customization can also open each layer's editor or reset all layers.
- **Map Style switcher:** VulnonaMAP Detailed (by Coco.N), IsleMaps Light and IsleMaps Dark (by Pont & Emeara), each with its own calibration, switched instantly.
- **Playtester upgrades:** brighter Sanctuary and Migration zones, a high-contrast gold player chevron with distinct per-player pack colors, zoom-aware primary and secondary region labels (Auto / On / Off), and cleaner Food / AI spawns that stay as small markers when zoomed out.

## Earlier: Map Style switcher and playtester fixes (included in v1.4)

- **Map Style** (bottom bar **Map: Detailed / Light / Dark** button cycles; or **Menu > Map Style**). Switching is instant, needs no restart, and keeps your zoom, pan, pins, trails and overlays. The choice is saved as `map_style` in the INI.
  - **VulnonaMAP (Detailed)**: the existing detailed Gateway basemap plus its water overlay.
  - **IsleMaps Light (Clean)**: the clean simplified terrain map from IsleMaps (smooth green terrain, clear rock outcrops, no tree-canopy speckle), with the IsleMaps water layer.
  - **IsleMaps Dark (Night)**: the same clean terrain in a dark, low-glare style.
  - Each style uses its own calibration, so your position, pack markers, trails, POIs, water and zones stay aligned. IsleMaps covers a slightly larger frame (world X -618,000 to 616,000 cm, world Y -560,000 to 674,000 cm, 2500 x 2500) than VulnonaMAP.
  - Map pictures are **not included**. Each style downloads once, only when you choose it, into `maps\` next to the exe (`gateway_basemap.webp`, `gateway_water.webp`, `islemaps_light.png`, `islemaps_dark.png`, `islemaps_water.png`) and then works offline.
  - If a custom map image was loaded, choosing a Map Style returns to the Gateway styles, so switching never gets stuck.
- **Sanctuary and Migration zones** are drawn with stronger fill and a dark outline plus bright border. **Menu > Zone Opacity** sets 0% to 200% (`zone_opacity`).
- **Your marker** is a bold gold chevron with a dark outline and light halo, plus a readable name pill. **Packmates** get distinct colours: Red, Purple, Cyan, Yellow, Orange, Lime, Pink, White. The colour name is shown in the pack roster next to the colour dot.
- **Primary vs secondary regions**: major regions (Delta, Highland, South Plains, Swamps, Water Access, North Plains, Port, ...) stay visible at every zoom. Secondary sub-regions and landmarks (sites, gates, tunnels, bridges, ...) appear automatically when you zoom in. **Menu > Secondary Regions** or the Layers panel sets Auto / On / Off (`secondary_regions`).
- **Food / AI spawns**: new **Food** button on the bottom bar,  When zoomed out, spawns are small dots and triangles. Full labels appear as you zoom in, on hover, or when the Food size is raised. Layer size can go down to 25%.

## Version 1.2: separate floating Mini-Map

- **Name in the app:** MMQ: The Isle Edition. The program file is still `MiniMapQuest_TheIsle.exe`.
- **Floating Mini-Map:** Mini or Num0 opens a separate Mini-Map window. The main map stays open and keeps its size and position. Mini again, or the Mini-Map close button, closes only the Mini-Map.
- The floating Mini-Map can be resized by dragging any edge or corner, zoomed with the mouse wheel, and moved by its title bar. It remembers its own position, size, zoom, opacity, always-on-top and click-through lock (`mini_x`, `mini_y`, `mini_w`, `mini_h`, `mini_zoom`, `mini_opacity`, `mini_topmost`, `mini_click_through`). Compact controls are on by default at 130%.
- If a saved Mini-Map rectangle hangs off a monitor, it is moved fully back onto that monitor so every edge can be grabbed.
- **Top-right buttons:** gold **Mini**, **?**, full screen, minimize, close. The full-screen button uses the Tarkov MMQ square icon, and a restore icon while full screen is on.
- **Bottom bar:** Layers, **Quests**, Pack, Map Control, Zoom, Markers, Center, Follow, Trail, Roster, Lock, Menu. **Demo** stays, alone at the far right end of the bottom bar.
- **Spawns:** refreshed from VulnonaMAP Gateway_v0.21.7 data (1171 AI food spawns: 640 animal, 233 plant, 298 mineral). Coordinates use the same world X, world Y order as the POIs. Land animals and salt rocks no longer plot in the open ocean. A few aquatic or lagoon points (crab, turtle, frog, clam rock, gastrolith, and a few coastal plants) can still sit in shallow water.

## Version 1.1: Mini Map Quest family look

- **Top bar** like Tarkov MMQ: title, map and pin count on the left; full screen, **Quests**, gold **Mini**, ?, minimize and close on the right.
- **Bottom button bar** like Tarkov MMQ: Layers, Demo, Pack, Map Control, Zoom, Markers, Center, Follow, Trail, Roster, Lock, Menu. A thin status line above it shows your position and the navigation target.
- **Right-edge layer buttons** (like the floor buttons in Tarkov MMQ): POIs, Water, Sanctuaries, Migration, Spawns, Pins, Packmates.
- **Layers panel**: turn each Gateway layer on or off: Points of interest (place names), Water sources, Sanctuaries, Migration zones, Dinosaur / AI food spawns (animals = meat, plants, minerals), Custom pins & rally pings, Packmates, packmate trails, coordinate grid. POIs are drawn with brighter badges and outlined labels so they stand out.
- **Dinosaur / AI food spawns**: 723 spawn locations from VulnonaMAP Gateway data (430 animal, 265 plant, 28 mineral). These are AI food spawns, not player spawn points; the game's herbivore/carnivore player spawn zones are not published in that data.
- **Mini-Map mode**: switches the window to a compact corner map. Full Map and Mini-Map each remember their own position, size, zoom and opacity. Mini-Map follows you by default and shows compact controls (-, +, center, Full) at 130%, the same default as Tarkov MMQ.
- **Resize anything on the map**: player / tracking marker, packmate markers, POI icons & labels, custom pins. Choose **Fixed** (same screen size at any zoom) or **Track** (markers scale with zoom). All saved in MiniMapQuest_TheIsle.ini.
- **Numpad controls** (on by default, only while this window has focus, so typing elsewhere is never affected): Num+ / Num- zoom, Num8/2/4/6 pan, Num5 center on me, Num0 Mini-Map mode, Num7 / Num1 player marker smaller / bigger. Turn them off in Map Control or Menu.
- **Quests & Survival Goals**: a placeholder tab with a simple personal survival checklist, ready for future Isle objectives, mutations and diet goals.
- Window position and zoom are now remembered between launches for both modes.

**Click-through lock:** click **Lock**. Mouse clicks then pass through the map to the game.
To unlock, use the tray icon (right-click, *Unlock click-through*), or turn on global hotkeys and press Ctrl+Alt+C.

**Optional global hotkeys** (off by default; Menu, *Enable global hotkeys*):
Ctrl+Alt+C click-through · Ctrl+Alt+F center on me · Ctrl+Alt+R roster · Ctrl+Alt+P ping my spot · Ctrl+Alt+D demo · Ctrl+Alt+T trail · Ctrl+Alt++ / Ctrl+Alt+- zoom.

## Pack / herd sync (free and end-to-end encrypted)

1. Click **Pack**. A room code like E-ABCD-EFGH-JKMN is generated. You can also type your own shared phrase (6+ characters).
2. Send the code to your friends. Everyone who enters the same code joins the same room.
3. Set your **Display Name** and optional **Dino species** and **Growth stage** (shown as e.g. Stego · Sub).

How the privacy works (same design as Mini Map Quest multiplayer):
- The room code is **never sent**. The relay topic is isle1/ plus the first 16 hex characters of SHA-256("isle-topic-v1|" + code), so even the relay cannot see the room name.
- The encryption key is derived from the code with **PBKDF2-HMAC-SHA256, 100,000 iterations** (salt isle-key-v1).
- Every position, ping and shared pin is sealed with **AES-256-GCM**: 0x01 | nonce(12) | ciphertext | tag(16). The channel name is authenticated, so a message cannot be replayed onto another channel. Tampered messages are rejected.
- The relay is a free public MQTT broker over TLS (E codes go to broker.emqx.io, H codes to broker.hivemq.com). There is no MMQ server and nothing is stored after you leave.
- The isle1/ prefix keeps Isle rooms separate from Tarkov Mini Map Quest rooms.

Only players who choose to join your room share their position.

### Why this beats paid trackers
Some Isle trackers charge for squad features or need accounts, and at least one open-source overlay's group sync sends plain JSON with the room code in the topic name, so the relay (and anyone who learns the code) can read positions.
This one is **free, needs no account, and is end-to-end encrypted**, with live trails, pings and shared pins.

## Easy Anti-Cheat (EAC) safety

*The Isle: Evrima* uses Easy Anti-Cheat. This app is a normal, separate Windows program:
- It only **reads the Windows clipboard** (event-driven AddClipboardFormatListener, plus a light 500 ms sequence-number check as a fallback).
- It draws its **own independent window**. It never opens, reads, writes, hooks or injects into the game process, never reads game memory, never changes game files, and never sends input to the game.
- Its only network traffic is its own encrypted MQTT connection, and only while you are in a pack room (plus the optional one-time map download).

This is the same out-of-process approach the existing open-source Isle overlays use. It is the community's reasoning, not a guarantee from the developer or EAC.
Community servers can have their own rules about third-party tools, so check the rules of the server you play on.

## Maps and copyright

- The Gateway **basemap picture** is from VulnonaMAP (fan-made by Coco.N). Its artwork belongs to the game developer (Afterthought LLC), and redistribution is not permitted.
  So **no map picture is included** in this project or release. The app downloads it directly from vulnona.com to your own PC, for your personal use, only if you ask.
  It is saved as maps\gateway_basemap.webp next to the exe.
- The **IsleMaps Light** and **IsleMaps Dark** Gateway maps are created by **Pont & Emeara** (https://www.islemaps.com/). They are also **not included** in this project or release; the app downloads them from islemaps.com to your own PC, for your personal use, the first time you choose that style.
- The **built-in stylized map** is drawn by the app (ocean, coordinate grid, zones and place names), so it works offline and before any download.
- Place names, zone outlines (`maps\gateway_pois.json`, Gateway v0.21 snapshot), and AI food spawn coordinates (`maps\gateway_spawns.json`, Gateway v0.21.7 snapshot) are factual coordinates from VulnonaMAP, included with attribution.
- **Calibration** (maps\gateway_calibration.json): world X −607,000 … 509,000 cm, world Y −505,000 … 607,000 cm, axes swapped (image horizontal = world Y, image vertical = world X), reference image 7800 × 7817.
  The mapping is normalized, so it works at any image resolution. North is −X and east is +Y, so north is up.
- **Custom maps** (Spiro or future Evrima maps): Menu, *Load custom map image + calibration…*, or drag a PNG/JPG/WebP (and a calibration JSON) onto the window.
  The calibration format matches the Companion's calibration.json (world_bounds, pixel_bounds, swap_axes, invert_x, invert_y).

## Files

| File | Purpose |
|---|---|
| MiniMapQuest_TheIsle.exe | The app |
| MiniMapQuest_TheIsle.ini | Settings (created on exit) |
| pins_isle.json | Your saved pins |
| maps\ | Calibration, POI data, AI food spawn data, downloaded basemap |
| MiniMapQuest_TheIsle.log | Small log (pack join/leave) |
| src\ | Source code and automated tests |
| build.sh | Rebuild on Linux with mingw-w64 |

If the exe folder is not writable, settings go to %LOCALAPPDATA%\MiniMapQuest_TheIsle.

Command line: --demo starts in Demo Mode · --help opens Quick Start · --mini starts in Mini-Map mode · --selftest <folder> runs automated tests and writes results.

## Building from source

Linux with mingw-w64 (x86_64-w64-mingw32-g++ and windres):

    ./build.sh

This builds dist_release/MiniMapQuest_TheIsle.exe and dist_release/mmq_isle_tests.exe (console tests).
The WebP decoder is libwebp 1.5.0 (BSD license), built statically, so WebP maps load even without Microsoft's WebP extension.

## Tests

Run MiniMapQuest_TheIsle.exe --selftest <folder> or tests\run_tests.bat. They check:
- coordinate parsing across US, EU, labeled, prefixed and Legacy formats, and rejection of unrelated text
- Gateway world-to-map math against the documented formula, the inverse transform, and resolution independence
- distance, bearing, compass names and ETA
- SHA-256 and PBKDF2 test vectors, hashed isle1/ topic, AES-256-GCM round trip, tamper and wrong-key rejection, MQTT framing, JSON
- embedded calibration / POI data and WebP decoding
- v1.1: size percent clamping and stepping, Fixed vs Track marker scaling, Mini-Map window rect clamping, spawn data parser

tests\mmq_isle_net_test.exe E (or H) is an optional live test: two clients join one room through the real broker and exchange an encrypted position.

## Community & Support

Questions, bug reports, setup help and updates for MMQ: The Isle Edition: join the **[MMQ.live Discord](https://discord.gg/W92PBZqf2f)**.

## Credits and license

- Mini Map Quest design and encrypted multiplayer design: Richard George (SRGlive).
- Map data and basemap: [VulnonaMAP](https://vulnona.com/game/map/) by **Coco.N** ([Coco's Dev Room Discord](https://discord.gg/NuqdEub) · [Buy Me a Coffee](https://buymeacoffee.com/CocoN))
- Clean Light and Dark Gateway maps: **IsleMaps**, created by **Pont & Emeara** (https://www.islemaps.com/).
- WebP decoding: libwebp, Copyright Google Inc., BSD license (see THIRD_PARTY_NOTICES.md).
- App code: MIT License (see LICENSE).

*The Isle* is developed by Afterthought LLC. This project is not affiliated with or endorsed by Afterthought LLC.
