#pragma once

// Hold E to open a door in workshop mode. While you aim at a door the plugin lets you move (E moves
// it), the workshop menu's E button gets a hold part: its label (sOpenDoorLabel) and a native
// function that runs the menu's "open" action when the hold completes. The plugin edits the loaded
// menu's ActionScript objects through Scaleform once per frame, after the game advances its menus;
// the menu file (vanilla or a replacement such as StarUI) is not changed.
namespace WSA::DoorHold
{
	// Patches the main loop's two calls that advance the menus. Checks both first.
	bool Install();
}
