#pragma once

// Workshop mode, extended: objects that aren't the workshop's (the game's own furniture, containers,
// lights, clutter) can be picked, highlighted and moved like the items you built. When you aim at
// one, the plugin makes it the workshop's item, the way the game links the items you build; if you
// look away without moving it, it is released again. Objects that moving could crash the game with
// are highlighted but locked instead.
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

	// Objects that moving could crash the game with (ship parts; statics and pack-ins in ships) are
	// highlighted but locked: never linked to the workshop, and E on them shows sLockedMessage. Why an
	// object is locked in the workshop in use, or null.
	const char* LockReason(const RE::TESObjectREFR* a_ref);

	// Logs a refused edit (a_what: "move", "edit event") and shows the notification, once per press.
	void RefuseLockedEdit(RE::TESObjectREFR* a_ref, const char* a_why, const char* a_what);

	// Everything the log can say about an object, for the detailed log of each move: IDs, type, name,
	// position, the ship tests, the workshop links, what it stands on and what stands on it, its extra
	// data, and whether it is locked.
	std::string Describe(RE::TESObjectREFR* a_ref);
}
