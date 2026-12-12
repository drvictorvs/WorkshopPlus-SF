#pragma once

// The door key in workshop mode: Shift+E (by default) opens or closes the door you aim at, any door
// with an open state, whatever its lock, a terminal or its script says (the plugin sets its open state
// as Papyrus SetOpen does, without activating it). E itself never opens doors, so it moves the doors
// you can move. An Open or Close button on the workshop menu's bar (translated, with the key on its key
// cap) shows while you aim at a door; clicking it does the same. With no modifier set, holding the key
// does it instead (the move the key sends on release is then dropped).
// The menu's own E button data are private to its ActionScript, so the plugin adds its own button
// (see MenuButton) and leaves the menu file (vanilla or a replacement such as StarUI) unchanged.
namespace WSA::DoorHold
{
	// Adds the door key to the key hook (Keys.h), when there is one.
	void Install();

	// Once per frame, after the game advances its menus.
	void Update();
}
