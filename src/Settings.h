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

		// Which markers the plugin placed are removed when workshop mode ends on them (what was built
		// stays): 0 none, 1 decoration markers (a beacon is the outpost, so it stays), 2 all. The
		// player can change it for the marker in use with the marker button below.
		std::uint32_t removeMarkers{ 1 };

		// [Markers] A button on the workshop menu while workshop mode is on a marker the plugin placed (in
		// this session, or kept in an earlier one): switches between keeping it and removing it when you
		// leave (its key: a Windows virtual-key code, 0x4B = K; 0 = click only). Each label says what
		// happens on leaving; each message is shown when you switch to it.
		bool          markerButton{ true };
		std::uint32_t markerKey{ 0x4B };
		std::string   markerKeepLabel{ "MARKER: KEEP" };
		std::string   markerRemoveLabel{ "MARKER: REMOVE" };
		std::string   markerKeptMessage{ "This marker stays when you leave workshop mode." };
		std::string   markerRemovedMessage{ "This marker is removed when you leave workshop mode. What you built stays." };

		// Where the game refused an outpost and the plugin placed its marker anyway: a warning when that
		// marker is to stay (as workshop mode starts on it, or when you switch to keeping it). {} is the
		// game's reason. For an outpost beacon refused for its place, the landing-zone warning follows.
		bool        refusalWarning{ true };
		std::string refusalWarningText{ "The game refuses an outpost here ({}). This marker stays when you leave workshop mode." };
		std::string landingZoneWarning{ "An outpost here can disturb this place's landing zone." };

		// [Scanner]
		// A Decorate button on the hand scanner, next to the outpost button, with this label.
		bool        decorateButton{ true };
		std::string decorateLabel{ "$DECORATE" };
		// The key for that button while the scanner is open (a Windows virtual-key code; 0x4A = J;
		// 0 = none). Its name is added to the label.
		std::uint32_t decorateButtonKey{ 0x4A };

		// Objects that moving crashed the game with before 0.24.0 (not since) can be locked: a ship's
		// modules and what a module places ([Ships] bModules; it applies wherever they are, a parked
		// ship's outside too), and the pieces of a pack-in (each place's packInPieces). Since 0.26.1
		// everything can be picked by default; what that breaks is the player's to mind.
		bool unlockShipModules{ true };

		// [Selection] (cont.) When the plugin refuses an action (delete of an object you don't aim at),
		// it shows this message (a $ key is the game's text; empty: none).
		std::string lockedMessage{ "You can't edit this object." };

		// [History]
		// Undo and redo in workshop mode (Ctrl+Z, Ctrl+Y): moves, and undo of building; the Options
		// (Ctrl) button on the workshop menu's bar, which shows Undo (Z) and Redo (Y) while Ctrl is held;
		// and the history panel: how many lines, its font size, and its top-left corner on the
		// 1920x1080 menu.
		bool          history{ true };
		bool          historyBar{ true };
		bool          historyWindow{ true };
		std::string   historyTitle{ "HISTORY" };
		std::uint32_t historyLines{ 10 };
		std::uint32_t historyFontSize{ 16 };
		float         historyX{ 50.0F };
		float         historyY{ 300.0F };

		// [Selection]
		// In workshop mode, objects that aren't the workshop's can be picked and moved.
		bool selectAnyObject{ true };
		// In workshop mode, a key opens or closes the door you aim at, whatever its lock, a terminal or a
		// script says (an Open or Close button on the menu's bar shows the key); E never opens doors, so
		// it moves the doors you can move. The key (a Windows virtual-key code; 0x45 = E) with a
		// modifier held (0x10 Shift, 0x11 Ctrl, 0x12 Alt); modifier 0xFF (kNoDoorModifier): a plain
		// press, for a key the workshop menu doesn't use; modifier 0: hold the key instead, for this
		// many seconds after the game's own short start delay.
		static constexpr std::uint32_t kNoDoorModifier{ 0xFF };
		bool          openDoors{ true };
		std::uint32_t openDoorKey{ 0x45 };
		std::uint32_t openDoorModifier{ 0x10 };
		float         openDoorHoldTime{ 0.15f };
		std::string   openDoorLabel{ "$OPEN" };
		std::string   closeDoorLabel{ "$CLOSE" };
		// Objects you only looked at stop being the workshop's when workshop mode ends.
		bool releaseUnmoved{ true };
		// Objects of another workshop in reach of the one in use (overlapping outposts, a decorate
		// marker at an outpost): 0 can't be picked; 1 borrowed (made the current workshop's while you
		// edit them, and given back to their own workshop when you leave workshop mode); 2 moved to the current workshop for good (WARNING: their own
		// workshop loses them; a decorate marker the plugin removes leaves them with none).
		std::uint32_t otherWorkshops{ 1 };
		// WARNING: objects a quest uses (quest aliases) can be picked; moving or removing one can break
		// that quest.
		bool questObjects{ true };
		// WARNING: other workshops themselves (outpost beacons, ship decoration markers, other
		// workshop references) can be picked, as objects of the workshop in use.
		bool workshopObjects{ true };
		// Held in workshop mode: the pick skips the first object it would take and takes the next one
		// behind it (a Windows virtual-key code; 0x12 = Alt; 0: off).
		std::uint32_t pickThroughKey{ 0x12 };

		// [Outposts], [Ships], [Homes]: which objects can be picked, by where the workshop in use is.
		// Ships: a ship's own workshop, or anything inside a ship. Outposts: an outpost's beacon.
		// Homes: everything else (player homes, and the plugin's decorate workshops).
		struct PlaceRules
		{
			bool objects{ true };         // any of the below
			bool statics{ true };         // STAT and SCOL (walls, floors and other architecture too)
			bool movableStatics{ true };  // MSTT
			bool packIns{ true };         // PKIN references (a prefab group placed as one)
			bool packInPieces{ true };    // the objects a pack-in spawned (locked otherwise)
			bool furniture{ true };       // FURN
			bool containers{ true };      // CONT
			bool lights{ true };          // LIGH
			bool doors{ true };           // DOOR that opens in place
			bool loadDoors{ true };       // DOOR to another location
			bool activators{ true };      // ACTI and TACT (switches, buttons, scripted objects)
			bool terminals{ true };       // TERM
			bool looseItems{ true };      // MISC, BOOK, WEAP, ARMO, AMMO, ALCH, KEYM, NOTE, INGR
			bool generic{ true };         // GBFM
			bool flora{ true };           // FLOR (plants, harvestable ones too)
		};
		enum class Place
		{
			Outpost,
			Ship,
			Home
		};
		PlaceRules outpost{};
		PlaceRules ship{};
		PlaceRules home{};

		PlaceRules&       Rules(Place a_place) { return const_cast<PlaceRules&>(std::as_const(*this).Rules(a_place)); }
		const PlaceRules& Rules(Place a_place) const
		{
			switch (a_place) {
			case Place::Outpost:
				return outpost;
			case Place::Ship:
				return ship;
			default:
				return home;
			}
		}
		static const char* Name(Place a_place)
		{
			switch (a_place) {
			case Place::Outpost:
				return "outpost";
			case Place::Ship:
				return "ship";
			default:
				return "home";
			}
		}
		// For the log: "objects on; STAT MSTT PKIN ..." (the types that are on).
		static std::string Describe(const PlaceRules& a_rules);

		bool debugLog{ false };

		static Settings& Get()
		{
			static Settings settings;
			return settings;
		}

		void Load();
	};

	// Each kind's INI key in [Outposts], [Ships] and [Homes]. The OSF Settings key is the place's
	// name and the INI key without its b: shipStatics.
	inline constexpr std::pair<const char*, bool Settings::PlaceRules::*> kPlaceKeys[]{
		{ "bObjects", &Settings::PlaceRules::objects },
		{ "bStatics", &Settings::PlaceRules::statics },
		{ "bMovableStatics", &Settings::PlaceRules::movableStatics },
		{ "bPackIns", &Settings::PlaceRules::packIns },
		{ "bPackInPieces", &Settings::PlaceRules::packInPieces },
		{ "bFurniture", &Settings::PlaceRules::furniture },
		{ "bContainers", &Settings::PlaceRules::containers },
		{ "bLights", &Settings::PlaceRules::lights },
		{ "bDoors", &Settings::PlaceRules::doors },
		{ "bLoadDoors", &Settings::PlaceRules::loadDoors },
		{ "bActivators", &Settings::PlaceRules::activators },
		{ "bTerminals", &Settings::PlaceRules::terminals },
		{ "bLooseItems", &Settings::PlaceRules::looseItems },
		{ "bGeneric", &Settings::PlaceRules::generic },
		{ "bFlora", &Settings::PlaceRules::flora },
	};
}
