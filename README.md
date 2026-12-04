# Workshop Plus SF

An SFSE plugin for Starfield that opens the workshop from the hand scanner wherever you are: the same build mode you get when decorating your ship, in a city, a station, a cave or open ground. Open the scanner and press J (its Decorate button) or the outpost button with Shift held; you get workshop mode where you stand. The button alone still places outposts. And in workshop mode, the objects that were already there (furniture, containers, lights, doors, clutter) can be picked and moved like the ones you built.

Status: 0.17.0. Opening the workshop anywhere works in game since 0.1.0, and selecting other objects since 0.2.0. Moving doors with E (0.3.5), Shift + outpost button and outposts first (0.4.0), and the buttons the plugin adds to the scanner and workshop menus (0.8.0) work, as do J for Decorate, moving what you built after its workshop was removed (0.9.2), holding E to open a door, and pack-ins. Autosave on entering workshop mode (0.10.0), undo/redo of moves (0.11.4) the OSF Settings page (0.13.0) locked objects (0.14.0), the per-place settings (0.16.0) and the marker button and warnings (0.17.0) are untested.

Requires [SFSE](https://www.nexusmods.com/starfield/mods/106) and [Address Library for SFSE Plugins](https://www.nexusmods.com/starfield/mods/3256). Built for Starfield 1.16.244. No plugin (ESM/ESP) needed. Optional: [OSF Settings](https://github.com/ozooma10/osf-settings) 1.0.0, for an in-game settings page.

## Use

- **Outposts first:** the scanner's outpost button alone does what the game does: it places an outpost where one may go, opens the workshop already there (your ship, home or outpost), or shows the game's message. A workshop the plugin placed never stops a new outpost: where one may go, the button places the outpost.
- **Decorate button:** the scanner's button bar gets a Decorate button next to the outpost button, labelled DECORATE (the game's own word, in your game's language) with J on its key cap. Press J or click it to decorate (below); the outpost button with Shift held does the same. It is hidden in an outpost's area, where the outpost button itself reads Decorate.
- **Shift + outpost button (decorate), anywhere the game has no workshop:** the plugin places a workshop where you stand and the game opens workshop mode on it, with the ship decoration categories (decorations, furniture, displays, crafting, interior lights). When you leave workshop mode, the plugin removes that workshop (unless you keep it, below), so it never stands in the way of an outpost; what you built stays where you put it and saves as usual. The next time you decorate there, you get a new workshop, and the objects you built before can be picked and moved like anything else already there.
- **Keep or remove the marker:** in workshop mode on a workshop the plugin placed, a button on the workshop bar says what happens to it when you leave: MARKER: REMOVE (the default for decoration markers) or MARKER: KEEP. Press K or click it to switch. A marker you keep stays where it is, and the scanner opens it again in its area; from the next game session on it is like any other workshop there, with no button.
- **Outposts where the game refuses them:** with the outpost beacon as the plugin's workshop (`iWorkshopTemplate = 0x002C60E9`), decorating places a beacon where you stand, which makes a real outpost, also where the game refuses one (a restricted area, inside a city). The plugin keeps a beacon by default (`iRemoveMarkers = 1`). Where the game refused an outpost and the marker is to stay, a message says why the game refused it, and for a beacon refused for the place itself, that an outpost there can disturb the place's landing zone. With the default workshop, the ship decoration marker, decorating there leaves no outpost: the marker is removed when you leave, and what you built stays.
- **In your ship, your home or an outpost:** nothing changes, with or without Shift; the game opens its own workshop.
- **`iDecorateKey = 0`:** no key; the button alone opens a decorate workshop wherever the game would refuse an outpost, and places outposts where they may go.
- **In a vehicle:** nothing changes (the game asks you to get out).
- **Undo and redo (moves):** in workshop mode, Ctrl+Z puts back what you last moved, and Ctrl+Y (or Ctrl+Shift+Z) moves it again; things standing on it go with it. A history panel on the left lists what you did, with what you undid dimmed. The history lasts until you leave workshop mode. Placing and removing aren't in it yet.
- **Locked objects:** objects that moving could crash the game with can't be picked: the modules of any ship and what they spawn (a hab's walls, netting and built-in screens), and the pieces a pack-in placed (not the pack-in itself) unless `bPackInPieces = 1` there.
- **Safe delete:** the game deletes the object it has selected, which can be one you looked at before rather than the one you aim at; the plugin refuses delete (R) then, with a message (`sLockedMessage`).
- **Moving what was already there:** in workshop mode (any workshop: your ship, home, an outpost, or the plugin's), aim at furniture, a container, a light, a door, a decoration or a loose item and it is highlighted like your own items: E to move it. For doors, E then moves the door and holding E opens it (an OPEN button with E and the game's hold underline on its key cap shows next to the E button while you aim at such a door); `bDoors = 0` gives E back to opening. Which kinds are selectable is set separately for outposts, ships and homes (see the settings below); by default, plain statics (walls and floors included) and pack-ins (prefab groups such as signs and clutter sets) everywhere but in ships, and load doors, activators and terminals nowhere. Never selectable: people and creatures, markers, plants you can harvest, workshops, anything a quest uses, and objects that belong to another workshop. Anything you built is selectable whatever its kind, also after the workshop you built it in is gone.

## Settings

All settings are on the plugin's OSF Settings page (Workshop Plus), or in `Data\SFSE\Plugins\WorkshopPlusSF.ini` without OSF Settings.

With OSF Settings installed:

- its values replace the INI's, except two: `bEnabled = 0` in the INI still keeps the plugin from loading at all (the page's Enabled switches it off and on in play), and `bDebugLog` is read from the INI;
- changes there apply while the game runs; the Workshop setting (`iWorkshopTemplate`) applies at the next start, and offers the INI's form ID as a choice for a template other than the three below;
- keys are bound by pressing them: for the decorate key, either Shift (Ctrl, Alt) counts, whichever side you bind;
- if the plugin can't run on your game version, or a part of it can't, it says so in OSF Settings' Mod Issues tab, as well as in the log.

`Data\SFSE\Plugins\WorkshopPlusSF.ini`:

| Setting | Default | Does |
|---|---|---|
| `bEnabled` | 1 | 0 turns the plugin off |
| `iDecorateKey` | `0x10` | Key to hold with the scanner's outpost button to open a decorate workshop (Windows virtual-key code: `0x10` Shift, `0x11` Ctrl, `0x12` Alt); 0 for none (see above) |
| `iWorkshopTemplate` | `0x002EF273` | The workshop activator placed: `0x002EF273` ship decoration marker, `0x00024DC7` player home workshop, `0x002C60E9` outpost beacon (every outpost category) |
| `iAutosaveOnWorkshop` | 1 | Autosave when workshop mode starts: 0 never, 1 when you start decorating with the plugin, 2 any workshop mode (ship, outpost, decorating) |
| `iRemoveMarkers` | 1 | Which workshops the plugin placed are removed when you leave workshop mode on them (what you built stays): 0 none, 1 decoration markers (an outpost beacon it placed stays: it is the outpost), 2 all. The marker button switches it for the marker you're on. `bRemoveWorkshop` from earlier versions still loads (1 now means decoration markers only) |
| `bDebugLog` | 0 | More detail in the log, with a full description of each object you try to move (see below) |
| `[Markers] bMarkerButton` | 1 | In workshop mode on a workshop the plugin placed in this session, a button that switches between keeping and removing it when you leave |
| `[Markers] iMarkerKey` | `0x4B` | Its key (Windows virtual-key code; `0x4B` is K; 0 for none), shown on its key cap |
| `[Markers] sMarkerKeepLabel`, `sMarkerRemoveLabel` | `MARKER: KEEP`, `MARKER: REMOVE` | Its labels, saying what happens when you leave; a `$` key is the game's own text in your language |
| `[Markers] sMarkerKeptMessage`, `sMarkerRemovedMessage` | (English text) | The messages shown when you switch; empty for none |
| `[Markers] bRefusalWarning` | 1 | Where the game refused an outpost and the plugin placed its marker anyway, a warning when that marker is to stay: as workshop mode starts on it, or when you switch it to staying |
| `[Markers] sRefusalWarningText` | `The game refuses an outpost here ({}). This marker stays when you leave workshop mode.` | The warning; `{}` is the game's reason |
| `[Markers] sLandingZoneWarning` | `An outpost here can disturb this place's landing zone.` | Added for an outpost beacon refused for its place (restricted area, location); empty for none |
| `[Scanner] bDecorateButton` | 1 | A Decorate button on the scanner, next to the outpost button |
| `[Scanner] iDecorateButtonKey` | `0x4A` | Its key while the scanner is open (Windows virtual-key code; `0x4A` is J; 0 for none), shown on its key cap |
| `[Scanner] sDecorateLabel` | `$DECORATE` | Its label; a `$` key is the game's own text in your language |
| `[Selection] sLockedMessage` | `You can't edit this object.` | What a refused delete shows; a `$` key is the game's own text in your language |
| `[History] bHistory` | 1 | Ctrl+Z / Ctrl+Y undo and redo moves in workshop mode |
| `[History] bHistoryWindow` | 1 | Show the history panel |
| `[History] sHistoryTitle` | `HISTORY` | The panel's title |
| `[History] iHistoryLines`, `iHistoryFontSize` | 10, 16 | The panel's lines and font size |
| `[History] fHistoryX`, `fHistoryY` | 50, 300 | The panel's top-left corner in the menu's 1920x1080 layout |
| `[Selection] bSelectAnyObject` | 1 | In workshop mode, objects that aren't the workshop's can be picked and moved; which kinds, by place, below |
| `[Selection] bHoldToOpenDoor` | 1 | Hold E on a movable door to open it |
| `[Selection] fOpenDoorHoldTime` | 0.15 | Seconds that hold takes (after a 0.2 s start delay, as the game's holds); other holds keep their timing |
| `[Selection] sOpenDoorLabel` | `$OPEN` | The label of the hint button, shown with the hold underline on its key cap |
| `[Selection] iOpenDoorHoldKey` | `0x45` | The key held (Windows virtual-key code; `0x45` is E); change it if you moved the workshop's confirm control |
| `[Selection] bReleaseUnmoved` | 1 | An object you only looked at stops being the workshop's when you look away; 0 keeps every object you aimed at |

**By place.** The sections `[Outposts]`, `[Ships]` and `[Homes]` (in OSF Settings: Outposts, Ships, Homes and decorating) each say which kinds of objects can be picked there. Ships: a ship's own workshop, or any workshop that sees a ship's interior. Outposts: an outpost's beacon. Homes: player homes, and wherever you decorate with the plugin. Settings marked ⚠ can crash the game: turn them on at your own risk, and save first.

| Key | Outposts | Ships | Homes | Effect |
|---|---|---|---|---|
| `bObjects` | 1 | 1 | 1 | Any of the kinds below; `[Ships] bObjects = 0` if moving things in ships crashes your game |
| `bStatics` | 1 | 0 ⚠ | 1 | STAT, walls and floors included. ⚠ in ships: statics there crashed the game; the ones known to (spawned by a ship part or a pack-in) stay locked whatever this says, the others are untested |
| `bMovableStatics` | 1 | 1 | 1 | MSTT |
| `bPackIns` | 1 | 0 ⚠ | 1 | PKIN, a prefab group placed as one (moving it moves the group). ⚠ in ships: untested |
| `bPackInPieces` | 0 ⚠ | 0 ⚠ | 0 ⚠ | The single objects a pack-in placed. Editing these in a ship crashed the game every time (a ship part's stay locked anyway); elsewhere untested. 0: not selectable |
| `bFurniture` | 1 | 1 | 1 | FURN |
| `bContainers` | 1 | 1 | 1 | CONT |
| `bLights` | 1 | 1 | 1 | LIGH |
| `bDoors` | 1 | 1 | 1 | DOOR that opens in place; in workshop mode, E then moves it instead of opening it |
| `bLoadDoors` | 0 | 0 | 0 | DOOR to another place; you still arrive at the old spot when coming through from the other side |
| `bLooseItems` | 1 | 1 | 1 | MISC, BOOK, WEAP, ARMO, AMMO, ALCH |
| `bGeneric` | 1 | 1 | 1 | GBFM |
| `bActivators` | 0 ⚠ | 0 ⚠ | 0 ⚠ | ACTI; untested, and moving one can also break what its script does. Workshops and quest objects never count |
| `bTerminals` | 0 ⚠ | 0 ⚠ | 0 ⚠ | TERM; untested, and moving one can also break what its script does |

The `[Selection]` keys of 0.15.0 and earlier (`bSelectStatics`, `bSelectInShips`, `bSelectShipStatics` and the like) still load, and set the matching per-place keys.

## How it works

- **The scanner's question:** before it shows its outpost button, when you press it, and when it closes, the scanner asks the game for the workshop to open where you are (Address Library ID 73738): your ship's or home's, an outpost's, or none where an outpost beacon may go. The plugin replaces the scanner's five calls to it. When you press the button with the decorate key held and the answer is "nothing allowed here" or "an outpost may go here", the plugin answers "allowed", and when the scanner closes it hands over its own workshop. When the answer is one of the plugin's workshops (a created reference of the template, outside a ship) and you press the button alone, it asks the game's outpost test (ID 73737) and, if an outpost may go here, answers "none" so the game starts outpost placement.
- **The workshop:** a reference to a workshop activator, created where you stand with the engine's create-reference function (ID 46570), the one Papyrus `PlaceAtMe` and the console's placement commands use. The game opens workshop mode on it as on any other: it requires an activator with the `WorkshopKeyword` keyword and you inside its buildable area, which in an interior is the whole cell and outside is a radius around the workshop.
- **History:** when the workshop menu's move action (E) reaches its handler (ID 96259) for the object you aim at (the pick handle, ID 928943), the plugin notes where that object and everything stacked on it are (the references linked to it with `WorkshopStackedItemParentKEYWORD`, read from its linked-children extra data, type 0x4D), and what each stands on. The edit is over when the workshop engine (the `BSService` at ID 928905) is back in its idle state (`StateIdle`, vtable ID 466669) after leaving it, or at the latest when the next edit starts or you undo; it is recorded if anything moved, so a cancelled edit records nothing. (The engine runs each event as a queued command object, `TCmd`, through the run function stored in the command at +8; patching the command classes' vtables, as 0.11 to 0.16.1 did, never ran.) Undo and redo move them with the engine's MoveTo (ID 118176) and restore what each stands on (`SetLinkedRef`). The keys are taken from the menu controls' input processing (`MenuControls`, slot 1 of its vtable, ID 114220): in workshop mode, a Z or Y key press with Ctrl held gets the status "stop", which makes every menu handler skip it, until that key is released, so the workshop menu doesn't also switch category. The panel is a text field the plugin adds to the workshop menu's root timeline (`addChild`, public), in the menus' font (`$MAIN_Font`).
- **Autosave:** in the same per-frame check, when the workshop in use changes to one the setting covers, the plugin queues an autosave the way the game's own autosaves do: if the game allows saving (ID 98657), it sets the save manager's request kind (+0x54 = 3) and its autosave task bit (+0x50, bit 0x1; manager ID 883588). If saving isn't allowed right then, it tries again each frame for 5 seconds.
- **Which markers are the plugin's:** a ship's own decoration workshop is built on the same marker the plugin uses (`SFBGS006_SBShipDecorationMarker`), and the game's ship test (ID 119881, through the parent cell) doesn't always see a ship's interior. So the plugin treats as its own only the markers it placed in the current game session, and never removes any other; a marker of that kind it didn't place counts as a ship's workshop.
- **Removing the workshop:** each frame, the plugin reads which workshop the workshop engine has in use (its data, ID 928921, + 0x608). When that stops being one of the plugin's workshops, the plugin disables it and marks it deleted, as Papyrus `Delete` does (ID 63305, then `SetDelete`). The game keeps it in its list of workshops, so when the scanner's lookup returns a removed workshop, the plugin answers as if there were none: an outpost where one may go (the outpost test, ID 73737), else that test's refusal. Workshops left by earlier versions go the same way after the next time you decorate in them. Your builds stay linked to the removed workshop; a removed workshop counts as none, so the next workshop can pick them. A workshop that stays (`iRemoveMarkers`, or the marker button) is left where it was placed, and the scanner opens it again in its area. The plugin notes, for each workshop it places, whether it is an outpost beacon and the status of the scanner's lookup there (1 restricted area, 2 missing skill, 3 maximum outposts, 4 location; 5, in a vehicle, never gets a workshop); the warnings come from that status. The marker button is the bar's own button class, as the scanner's Decorate button is, with its own control, which no key sends; the plugin watches the key itself. Messages go through the HUD message event source, as `Debug.Notification` does.
- **What workshop mode can pick:** each frame it casts along the view (ID 121659) and asks a filter (ID 121612), object by object, whether it can be picked. The filter accepts the workshop's items: the objects linked to the workshop under `WorkshopItemKeyword`, which the engine keeps in a table (built by ID 121522). It also accepts some objects that aren't its items, such as crafting stations, and doors that don't lead elsewhere, but only to show or use them; for doors: for those, the workshop menu asks the same door test (ID 73767) and offers "open", which E sends before "move". The plugin replaces the filter call, the menu's two calls to that test and its two calls to the function that lists the actions (ID 90236). When the filter refuses an object that qualifies, or accepts one that isn't the workshop's item (ID 121749), the plugin links it to the workshop the way the game links the items you build (`SetLinkedRef`, ID 64299), rebuilds the table and asks again. For a door linked to the workshop, the menu then gets "move" (action 1, what E sends for the other objects the plugin links) in place of "open". With `bReleaseUnmoved`, once you look at something else, objects it linked and you didn't move get their previous link back (none, or the removed workshop they were built in).
- **Locked objects:** when the filter meets an object that isn't the workshop's item and is a crash risk, whether the game accepted it or the plugin would link it, the plugin refuses it, so the game clears its selection. (0.14.0 to 0.16.1 accepted it without linking it: the menu then built its actions from the locked object, but its label and its delete target stayed the object selected before.) Should a move action still reach the handler for a locked object, the plugin drops it and shows the notification the way Papyrus `Debug.Notification` does (the HUD message event source, ID 86800). The crash risks: a ship's module (blueprint snap data, extra type 0xF7, or the `SpaceshipFromShipModule` keyword); what a ship part spawned (`ExtraBlueprintPartOriginData`, 0xDD); an object a pack-in spawned (`ExtraSourcePackIn` 0xD4 or `ExtraGroupedPackin` 0xDA, on anything but the pack-in reference), unless that place's `bPackInPieces = 1`. Editing a hab's statics crashed the game each time, as the engine's workshop item code handled the pack-in the object came from; those objects carried all three of 0xD4, 0xDA and 0xDD, and furniture that moved fine in the same ship carried none.
- **Delete:** the menu's delete action (0x10) deletes the object whose handle the menu keeps at +0x630 of the object the action event points to (ID 96259 passes it to ID 121801), not the pick handle. The plugin drops a delete when that object isn't the one you aim at, or is locked.
- **Buttons added to menus:** once per frame, after the game advances its menus (the main loop's two calls to ID 130455, called through if another mod hooks them), the plugin reaches the loaded menus through Scaleform. Native code can only reach their public ActionScript members; the menus' own button data are private. So the plugin adds buttons of its own: once the menu has settled (half a second and 15 frames after it opens, with its own buttons on the bar; the door hint only the first time you aim at such a door), it creates a button of the bars' class (`BasicButton`) with button data (`ButtonBaseData`: a label, and one control with a native function) and adds it to the menu's bar (`ButtonBar_mc.AddButtonWithData`), then shows or hides it with new data. The menu files aren't changed, so this works with the game's menus and replacements such as StarUI.
- **Their text:** labels that start with `$` are the game's own menu text, translated by the game's translator (`BSScaleformManager`, ID 938002; its translate helper, ID 130701) from `interface/translate_<language>.txt`: `$DECORATE`, `$OPEN`, and `$MOVE`, `$UNDO`, `$REDO` in the history panel. Object names are the game's display names, so they're already in your language.
- **Their controls:** a button acts on its control even while hidden, so the plugin's buttons have controls of their own that no key sends, and the plugin watches their keys itself. A control with no key gets an empty key cap, so after the button draws, the plugin writes the key's name into it through the key cap's public `SetText` (`PCButton_mc.ButtonInstance_mc`), as the button does with a mapped key, and has the button lay itself out again.
- **The Decorate button:** on the scanner's bar. Its key (J) is watched while the scanner is open. It shows while the outpost button (the bar's second) is on screen and doesn't read Decorate, and is enabled when that button is; the plugin knows both from the scanner's lookup. The key or a click marks the next outpost request as decorating and presses the outpost button through the menu's public `ProcessUserEvent`.
- **Hold E to open a door:** while you aim at a door E moves, the plugin times how long E is held. Once the hold completes, it runs the menu's "open" action (action 0x1000, as for any door) and drops the move action the E button sends on release (the plugin calls through the menu's action handler, ID 96259, from its two callers). The hint button on the workshop menu's bar shows while you aim at such a door; clicking it opens the door too.

Before doing anything, the plugin checks that every Address Library ID it uses exists for the running game version, and that each of the calls and jumps it replaces is still the expected call. If not, it logs why and leaves that part out (or stays inactive), and lists it in OSF Settings' Mod Issues tab when that is installed. The parts that settings switch on and off (undo and redo, the Decorate button, hold to open) are put in place whatever the settings say, and check them as they run.

The log is at `Documents\My Games\Starfield\SFSE\Logs\WorkshopPlusSF.log`. It records each time the plugin places a workshop, whose workshop the game opened when the scanner closes, and each object it makes a workshop's item and keeps; `bDebugLog = 1` adds the objects it refuses (once each, with the reason), the ones it releases, for each object linked to the workshop that you aim at, whether the game lets you move it, with the parts of that check, each time that changes (`Menu:` lines), and each action the workshop menu sends, with the object you aim at (`Action:` lines). For each move (`Move attempt:`), each edit event (`Edit event:`) and each object locked in a workshop session (`Locked`), it describes the object in full, before the game acts on it, so the last line of a log that ends in a crash names what was moved: its form ID, name, base form, form type, position, cell and the ship test's data, whether it is in a ship (and the workshop a ship's), blueprint snap data, the ship module keyword, a quest alias, the workshop it is linked to and whether that workshop counts it as its item, what it stands on and how many things stand on it, its extra data types (named where known), and whether it is a crash risk or locked. Commits and cancels are logged too, so an edit that ended without a crash shows as one.

## Not yet

- A load door you move keeps sending you, from its other side, to where it used to be.
- Objects the plugin made a workshop's items and you moved stay that workshop's items (they can be stored or scrapped there like your own).
- If you leave workshop mode while still looking at an object you didn't move, it stays the workshop's item until you look elsewhere in workshop mode later in the same session; after loading a save, it stays the workshop's item.

## Build

Requires Visual Studio 2022 Build Tools (C++), XMake 3.0+ and Git. CommonLibSF (OSF's fork) is expected next to this project, and `xmake.lua` includes it as `../commonlibsf`:

```
...\Projects\commonlibsf
...\Projects\WorkshopPlus-SF   <- this folder
```

In this folder:

```powershell
xmake f -c -m releasedbg
xmake build -v
```

`WorkshopPlusSF.dll` and `.pdb` land in `build\windows\x64\releasedbg\`, and each build also copies them to `dist\Data\SFSE\Plugins\`, next to the INI, so `dist\Data` holds the complete mod (git ignores the copies). With `XSE_SF_MODS_PATH` (or `XSE_SF_GAME_PATH`) set, `xmake install` copies them, the INI and the OSF Settings schema into place. Otherwise, make a mod with:

```
Data/SFSE/Plugins/WorkshopPlusSF.dll
Data/SFSE/Plugins/WorkshopPlusSF.pdb
Data/SFSE/Plugins/WorkshopPlusSF.ini
Data/SFSE/Plugins/OSF/Settings/schemas/workshopplus-sf.json
```

`src/vendor/` holds the [OSF Settings](https://github.com/ozooma10/osf-settings) SDK headers (GPL-3.0 with a modding exception; see its README); the plugin builds and runs without OSF Settings installed.

## License

GPL-3.0.
