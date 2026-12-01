#pragma once

// The hand scanner's outpost/build button, extended: where the game finds no workshop to open (and
// would refuse, or with bReplaceOutpostPlacement would place an outpost beacon), the plugin puts a
// workshop where the player stands and the game opens workshop mode on it.
namespace WSA::Scanner
{
	// Patches the five calls the scanner makes to its workshop lookup. Checks all five first; if any
	// isn't the expected call, patches nothing and returns false.
	bool Install();

	// Checks the workshop template form once the game data is loaded (logs the result).
	void CheckTemplate();
}
