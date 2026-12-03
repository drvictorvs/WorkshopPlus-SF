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

		// [Selection] (cont.) Objects that moving could crash the game with (ship parts and what they
		// spawn, and pieces of a pack-in where those aren't allowed) can't be picked. When the plugin
		// refuses an action (delete of an object you don't aim at), it shows this message (a $ key is
		// the game's text; empty: none).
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

		// [Outposts], [Ships], [Homes]: which objects can be picked, by where the workshop in use is.
		// Ships: a ship's own workshop, or anything inside a ship. Outposts: an outpost's beacon.
		// Homes: everything else (player homes, and the plugin's decorate workshops).
		struct PlaceRules
		{
			bool objects{ true };         // any of the below
			bool statics{ true };         // STAT (walls, floors and other architecture too)
			bool movableStatics{ true };  // MSTT
			bool packIns{ true };         // PKIN references (a prefab group placed as one)
			bool packInPieces{ false };   // the objects a pack-in spawned (locked otherwise)
			bool furniture{ true };       // FURN
			bool containers{ true };      // CONT
			bool lights{ true };          // LIGH
			bool doors{ true };           // DOOR that opens in place
			bool loadDoors{ false };      // DOOR to another location
			bool activators{ false };     // ACTI (switches, buttons, scripted objects)
			bool terminals{ false };      // TERM
			bool looseItems{ true };      // MISC, BOOK, WEAP, ARMO, AMMO, ALCH
			bool generic{ true };         // GBFM
		};
		enum class Place
		{
			Outpost,
			Ship,
			Home
		};
		PlaceRules outpost{};
		PlaceRules ship{ .statics = false, .packIns = false };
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
	};
}
