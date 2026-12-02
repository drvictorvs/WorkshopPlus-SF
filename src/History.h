#pragma once

// Undo and redo for workshop mode (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z), with a history panel.
//
// Stage 1 records moves: when the workshop engine starts editing an object (EditItemEvent for
// anything the plugin linked; CycleBehaviorEvent or RevertBehaviorEvent for the workshop's own
// items), the plugin notes where that item and everything stacked on it are; when
// the edit is committed (CommitEvent) it notes where they ended up, and a cancelled edit
// (CancelEvent) records nothing. Undo moves them back with the engine's MoveTo and restores what
// each stood on (WorkshopStackedItemParentKEYWORD); redo moves them again. The history lasts for one
// workshop session. The panel lists it on the workshop menu, added through Scaleform like the
// plugin's buttons.
namespace WSA::History
{
	// Patches the five event commands' run slots (vtables). Returns false if one isn't as expected.
	bool Install();

	// Once per frame, after the game advances its menus.
	void Update();
}
