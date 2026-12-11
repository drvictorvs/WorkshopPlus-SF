#pragma once

// Workshop mode, extended: objects that aren't the workshop's (the game's own furniture, containers,
// lights, clutter) can be picked, highlighted and moved like the items you built. When you aim at
// one, the plugin makes it the workshop's item, the way the game links the items you build; if you
// look away without moving it, it is released again. Another workshop's objects are borrowed (given
// back when workshop mode ends), refused or taken, as iOtherWorkshops says. Objects that moving could
// crash the game with can't be picked unless the player unlocks them.
namespace WSA::Selection
{
	// Patches the call workshop mode makes to its pick filter. Checks it first; returns false (and
	// patches nothing) if it isn't the expected call.
	bool Install();

	// Whether the object aimed at in workshop mode is a door the plugin lets you move (so E moves it).
	bool AimedAtMovableDoor();

	// Runs the workshop menu's "open" action on the door aimed at (if it opens in place).
	void OpenAimedDoor();

	// Drops the next move action the workshop menu sends (within a few seconds): the E release after
	// a hold that opened a door.
	void DropNextMove();

	// Once per frame: when workshop mode ends (or another workshop's starts), gives back what was
	// borrowed from other workshops and releases what you didn't move.
	void Update();

	// Everything the log can say about an object, for the detailed log of each move: IDs, type, name,
	// position, the ship tests, the workshop links, what it stands on and what stands on it, its extra
	// data, and whether it is locked.
	std::string Describe(RE::TESObjectREFR* a_ref);
}
