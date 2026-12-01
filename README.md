# Workshop Anywhere SF

An SFSE plugin for Starfield that opens the workshop from the hand scanner wherever you are: the same build mode you get when decorating your ship, in a city, a station, a cave or open ground. Open the scanner and press its outpost button; where the game would say "Cannot place outpost", you get workshop mode instead.

Status: 0.1.0, untested in game.

Requires [SFSE](https://www.nexusmods.com/starfield/mods/106) and [Address Library for SFSE Plugins](https://www.nexusmods.com/starfield/mods/3256). Built for Starfield 1.16.244. No plugin (ESM/ESP) needed.

## Use

- **Anywhere the game has no workshop:** scanner, outpost button. The plugin places a workshop where you stand and the game opens workshop mode on it, with the ship decoration categories (decorations, furniture, displays, crafting, interior lights).
- **In your ship, your home or an outpost:** nothing changes; the game opens its own workshop.
- **On open ground where outposts are allowed:** the game still places an outpost beacon, unless `bReplaceOutpostPlacement = 1`.
- **In a vehicle:** nothing changes (the game asks you to get out).

## Settings

`Data\SFSE\Plugins\WorkshopAnywhereSF.ini`:

| Setting | Default | Does |
|---|---|---|
| `bEnabled` | 1 | 0 turns the plugin off |
| `bReplaceOutpostPlacement` | 0 | 1: a workshop instead of an outpost beacon where outposts are allowed |
| `iWorkshopTemplate` | `0x002EF273` | The workshop activator placed: `0x002EF273` ship decoration marker, `0x00024DC7` player home workshop, `0x002C60E9` outpost beacon (every outpost category) |
| `bDebugLog` | 0 | More detail in the log |

## How it works

- **The scanner's question:** before it shows its outpost button, when you press it, and when it closes, the scanner asks the game for the workshop to open where you are (Address Library ID 73738): your ship's or home's, an outpost's, or none where an outpost beacon may go. The plugin replaces the scanner's five calls to it. Where the answer is "nothing allowed here", the plugin answers "allowed"; when the scanner closes, it hands over its own workshop.
- **The workshop:** a reference to a workshop activator, created where you stand with the engine's create-reference function (ID 46570), the one Papyrus `PlaceAtMe` and the console's placement commands use. The game opens workshop mode on it as on any other: it requires an activator with the `WorkshopKeyword` keyword and you inside its buildable area, which in an interior is the whole cell and outside is a radius around the workshop.
- **One workshop per session:** the next time, the same reference is moved to you (`MoveTo`, ID 118176) instead of creating another.

Before doing anything, the plugin checks that every Address Library ID it uses exists for the running game version, and that each of the five calls it replaces is still a call to the scanner's lookup. If not, it logs why and stays inactive.

The log is at `Documents\My Games\Starfield\SFSE\Logs\WorkshopAnywhereSF.log`. It records each time the plugin places or moves its workshop, and when the scanner closes, whose workshop the game opened.

## Not yet

- What you build stays where you built it, but it still belongs to the plugin's workshop, wherever that is now.
- The workshop stays where you last used it. After loading a save, a new one is placed the first time; the old one remains where it was (and works as a workshop there).
- More objects to select and move in workshop mode (the game's own furniture and clutter).
- Settings in OSF Settings.

## Build

Requires Visual Studio 2022 Build Tools (C++), XMake 3.0+ and Git. CommonLibSF (OSF's fork) is expected next to this project, and `xmake.lua` includes it as `../commonlibsf`:

```
...\Projects\commonlibsf
...\Projects\WorkshopAnywhere-SF   <- this folder
```

In this folder:

```powershell
xmake f -c -m releasedbg
xmake build -v
```

`WorkshopAnywhereSF.dll` and `.pdb` land in `build\windows\x64\releasedbg\`, and each build also copies them to `dist\Data\SFSE\Plugins\`, next to the INI, so `dist\Data` holds the complete mod (git ignores the copies). With `XSE_SF_MODS_PATH` (or `XSE_SF_GAME_PATH`) set, `xmake install` copies them and the INI into place. Otherwise, make a mod with:

```
Data/SFSE/Plugins/WorkshopAnywhereSF.dll
Data/SFSE/Plugins/WorkshopAnywhereSF.pdb
Data/SFSE/Plugins/WorkshopAnywhereSF.ini
```

## License

GPL-3.0.
