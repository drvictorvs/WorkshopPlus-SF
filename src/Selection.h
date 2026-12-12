#pragma once

// Workshop mode, extended: objects that aren't the workshop's (the game's own furniture, containers,
// lights, clutter) can be picked, highlighted and moved like the items you built. When you aim at
// one, the plugin makes it the workshop's item, the way the game links the items you build; when
// workshop mode ends, those you didn't move are released again. Another workshop's objects are
// borrowed (given back when workshop mode ends), refused or taken, as iOtherWorkshops says. Objects that moving could
// crash the game with can't be picked unless the player unlocks them.
namespace WSA::Selection
{
	// Patches the call workshop mode makes to its pick filter. Checks it first; returns false (and
	// patches nothing) if it isn't the expected call.
	bool Install();

	// Whether the object aimed at in workshop mode is a door (any door: its base form is a DOOR).
	// Cheap enough for the key hook.
	bool AimedAtDoor();

	// The open state of the door aimed at in workshop mode (1 open, 2 opening, 3 closed, 4 closing),
	// or 0 when you don't aim at a door or it has none (it doesn't open).
	std::uint8_t AimedDoorState();

	// Opens the door aimed at, or closes it when it is open or opening, as Papyrus SetOpen does: its
	// lock, an activation block (a terminal's or a script's) and its scripts don't count.
	void ToggleAimedDoor();

	// Drops the next move action the workshop menu sends (within a few seconds): the key's release
	// after a hold that opened a door, or without the key hook, the press the menu saw.
	void DropNextMove();

	// Once per frame: when workshop mode ends (or another workshop's starts), gives back what was
	// borrowed from other workshops and releases what you didn't move; in workshop mode, has the game
	// pick the object you aim at again once its item becomes active (see Repick).
	void Update();

	// Everything the log can say about an object, for the detailed log of each move: IDs, type, name,
	// position, the ship tests, the workshop links, what it stands on and what stands on it, its extra
	// data, and whether it is locked.
	std::string Describe(RE::TESObjectREFR* a_ref);
}
