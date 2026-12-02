#pragma once

// Hold E to open a door in workshop mode. While you aim at a door the plugin lets you move (E moves
// it), the plugin times how long the key is held; once the hold completes it runs the menu's "open"
// action and drops the move the E button sends on release. A hint button on the workshop menu's bar
// ("OPEN", translated, with the key and the game's hold underline on its key cap) shows while you aim at such a door; clicking it opens the door too.
// The menu's own E button data are private to its ActionScript, so the plugin adds its own button
// (see MenuButton) and leaves the menu file (vanilla or a replacement such as StarUI) unchanged.
namespace WSA::DoorHold
{
	// Once per frame, after the game advances its menus.
	void Update();
}
