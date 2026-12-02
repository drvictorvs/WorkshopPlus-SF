#pragma once

// The hand scanner's outpost button, extended. Alone, it does what the game does (an outpost where one
// may go, else the workshop there, else the game's refusal), except that a workshop the plugin placed
// never stops a new outpost. With the decorate key held, where the game has no workshop to open, the
// plugin puts one where the player stands and the game opens workshop mode on it. With no decorate key
// set, that happens wherever the game would refuse an outpost.
namespace WSA::Scanner
{
	// Patches the five calls the scanner makes to its workshop lookup. Checks all five first; if any
	// isn't the expected call, patches nothing and returns false.
	bool Install();

	// Once per frame: when workshop mode ends on a workshop the plugin placed, removes that workshop
	// (bRemoveWorkshop). What was built there stays.
	void Update();

	// The next outpost request from the scanner is for decorating, as with the decorate key held (the
	// scanner's Decorate button). CancelRequest drops it if the scanner closed without one.
	void RequestDecorate();
	void CancelRequest();

	// Checks the workshop template form once the game data is loaded (logs the result).
	void CheckTemplate();
}
