#pragma once

// A per-frame call after the game advances its menus: applying changes made in OSF Settings (OSF),
// removing the plugin's workshop when workshop mode ends (Scanner), and editing loaded menus through
// Scaleform: the workshop menu's hold-to-open (DoorHold), the scanner's Decorate button
// (ScannerButton) and the history (History).
namespace WSA::MenuTick
{
	// Patches the main loop's two calls that advance the menus, calling through whatever they called
	// (the game's function or another mod's hook). Checks both first. Each part runs only if asked for
	// here: a_scanner when the scanner hooks are in (removal, and the button if a_scannerButton).
	bool Install(bool a_scanner, bool a_doorHold, bool a_scannerButton, bool a_history);
}
