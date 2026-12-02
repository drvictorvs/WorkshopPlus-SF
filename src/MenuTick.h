#pragma once

// A per-frame call after the game advances its menus, where the plugin edits loaded menus through
// Scaleform: the workshop menu's hold-to-open (DoorHold) and the scanner's Decorate button
// (ScannerButton).
namespace WSA::MenuTick
{
	// Patches the main loop's two calls that advance the menus. Checks both first. Each part runs only
	// if asked for here.
	bool Install(bool a_doorHold, bool a_scannerButton);
}
