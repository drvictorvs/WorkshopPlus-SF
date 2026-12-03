#pragma once

// Undo and redo for workshop mode (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z), with a history panel.
//
// Stage 1 records moves: when the workshop engine starts editing an object (EditItemEvent for
// anything the plugin linked; CycleBehaviorEvent or RevertBehaviorEvent for the workshop's own
// items), the plugin notes where that item and everything stacked on it are; when
// the edit is over (committed, the engine idle again after it, or the next edit starting) it notes
// where they ended up; an edit that moved nothing (cancelled) records nothing. The keys are taken
// from the game's menu controls before the workshop menu sees them (Z alone is its previous
// category). Undo moves them back with the engine's MoveTo and restores what
// each stood on (WorkshopStackedItemParentKEYWORD); redo moves them again. The history lasts for one
// workshop session. The panel lists it on the workshop menu, added through Scaleform like the
// plugin's buttons.
namespace WSA::History
{
	// Patches the five event commands' run slots (vtables) and the menu controls' input slot. Returns
	// false if a command isn't as expected.
	bool Install();

	// Once per frame, after the game advances its menus.
	void Update();
}
