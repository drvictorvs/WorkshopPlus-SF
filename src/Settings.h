#pragma once

namespace WSA
{
	// Values come from Data/SFSE/Plugins/WorkshopPlusSF.ini, or from OSF Settings when it is installed
	// (OSF.cpp: all but enabled = false, which keeps the plugin from loading, and debugLog). The plugin
	// reads them as it uses them, so changes made there apply in play.
	struct Settings
	{
		// [General]
		bool enabled{ true };

		// Hold this key (a Windows virtual-key code; 0x10 = Shift) with the scanner's outpost button to
		// open a decorate workshop where you are instead of placing an outpost. 0: no key; the button
		// opens a decorate workshop wherever the game would refuse an outpost.
		std::uint32_t decorateKey{ 0x10 };

		// The workshop activator placed where you open the workshop. Its keywords decide which build
		// categories you get. Form IDs from Starfield.esm:
		//   0x002EF273  SFBGS006_SBShipDecorationMarker  (ship decoration: decorations, furniture, crafting...)
		//   0x00024DC7  OutpostPlayerHouseActivator      (player home decoration; a lever)
		//   0x002C60E9  OutpostBeaconActivator           (all outpost categories; the beacon model)
		std::uint32_t workshopTemplate{ 0x002EF273 };

		// Autosave when workshop mode starts: 0 never, 1 when it starts on the plugin's workshop
		// (decorating anywhere), 2 any workshop (ship, outpost, decorating).
		std::uint32_t autosaveOnWorkshop{ 1 };

		// Remove the plugin's workshop when workshop mode ends on it (what was built stays). 0 leaves
		// it in place, and the scanner opens it again in that area.
		bool removeWorkshop{ true };

		// [Scanner]
		// A Decorate button on the hand scanner, next to the outpost button, with this label.
		bool        decorateButton{ true };
		std::string decorateLabel{ "$DECORATE" };
		// The key for that button while the scanner is open (a Windows virtual-key code; 0x4A = J;
		// 0 = none). Its name is added to the label.
		std::uint32_t decorateButtonKey{ 0x4A };

		// [Selection] (cont.) Objects inside a ship (that aren't already workshop items), and among them
		// statics and pack-ins that can be moved (otherwise they are locked). Objects spawned by a ship
		// part or a pack-in are locked either way: editing them crashed the game.
		bool selectInShips{ true };
		bool selectShipStatics{ false };
		// Objects that moving could crash the game with (ship parts and what they spawn, members of a
		// pack-in, and statics and pack-ins in ships unless selectShipStatics) are
		// highlighted but locked: E on them shows this message (a $ key is the game's text). Off: they
		// can't be picked.
		bool        showLocked{ true };
		std::string lockedMessage{ "You can't edit this object." };

		// [History]
		// Undo and redo of moves in workshop mode (Ctrl+Z, Ctrl+Y), and the history panel: how many
		// lines, its font size, and its top-left corner on the 1920x1080 menu.
		bool          history{ true };
		bool          historyWindow{ true };
		std::string   historyTitle{ "HISTORY" };
		std::uint32_t historyLines{ 10 };
		std::uint32_t historyFontSize{ 16 };
		float         historyX{ 50.0F };
		float         historyY{ 300.0F };

		// [Selection]
		// In workshop mode, objects that aren't the workshop's can be picked and moved.
		bool selectAnyObject{ true };
		// Also loose items: misc objects, books, weapons, armor, ammo, food and drink.
		bool selectLooseItems{ true };
		// Also plain statics. Walls, floors and other architecture are statics too.
		bool selectStatics{ true };
		// Also pack-ins (PKIN: prefab groups of objects placed as one).
		bool selectPackIns{ true };
		// Also doors that open in place (not to another location). In workshop mode, E then moves them
		// instead of opening them.
		bool selectDoors{ true };
		// Also load doors (to another location). Moving one doesn't move where you arrive through
		// the door on the other side.
		bool selectLoadDoors{ false };
		// In workshop mode, holding E on a door that E moves opens it instead (a hold label on the E
		// button); the hold takes this many seconds after the button's own short start delay.
		bool        holdToOpenDoor{ true };
		float       openDoorHoldTime{ 0.15f };
		std::string openDoorLabel{ "$OPEN" };
		// The key held (a Windows virtual-key code; 0x45 = E, the game's default for the workshop's
		// confirm control).
		std::uint32_t openDoorHoldKey{ 0x45 };
		// Objects you only looked at stop being the workshop's when you look away.
		bool releaseUnmoved{ true };

		bool debugLog{ false };

		static Settings& Get()
		{
			static Settings settings;
			return settings;
		}

		void Load();
	};
}
