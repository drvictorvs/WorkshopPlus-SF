#pragma once

// Workshop mode, extended: objects that aren't the workshop's (the game's own furniture, containers,
// lights, clutter) can be picked, highlighted and moved like the items you built. When you aim at
// one, the plugin makes it the workshop's item, the way the game links the items you build; if you
// look away without moving it, it is released again.
namespace WSA::Selection
{
	// Patches the call workshop mode makes to its pick filter. Checks it first; returns false (and
	// patches nothing) if it isn't the expected call.
	bool Install();
}
