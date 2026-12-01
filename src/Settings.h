#pragma once

namespace WSA
{
	// Values come from Data/SFSE/Plugins/WorkshopAnywhereSF.ini.
	struct Settings
	{
		// [General]
		bool enabled{ true };

		// Where the game would let you place an outpost beacon, use a workshop here instead.
		bool replaceOutpostPlacement{ false };

		// The workshop activator placed where you open the workshop. Its keywords decide which build
		// categories you get. Form IDs from Starfield.esm:
		//   0x002EF273  SFBGS006_SBShipDecorationMarker  (ship decoration: decorations, furniture, crafting...)
		//   0x00024DC7  OutpostPlayerHouseActivator      (player home decoration; a lever)
		//   0x002C60E9  OutpostBeaconActivator           (all outpost categories; the beacon model)
		std::uint32_t workshopTemplate{ 0x002EF273 };

		bool debugLog{ false };

		static Settings& Get()
		{
			static Settings settings;
			return settings;
		}

		void Load();
	};
}
