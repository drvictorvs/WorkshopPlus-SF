#pragma once

// Undo and redo for workshop mode (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z), with a history panel.
//
// Stage 1 records moves: when the workshop menu's move action (E) goes through for an object, the
// plugin notes where that object and everything stacked on it are; when the workshop engine is idle
// again after the edit (or the next edit starts, or you undo) it notes where they ended up; an edit
// that moved nothing (cancelled) records nothing. The keys are taken from the game's menu controls
// before the workshop menu sees them (Z alone is its previous category). Undo moves them back with
// the engine's MoveTo and restores what each stood on (WorkshopStackedItemParentKEYWORD); redo moves
// them again. The history lasts for one workshop session. The panel lists it on the workshop menu,
// added through Scaleform like the plugin's buttons.
namespace WSA::History
{
	// Finds the workshop engine and hooks the menu controls' input slot (the keys).
	bool Install();

	// The menu's move action is about to start an edit of a_ref (the object you aim at).
	void EditStarting(RE::TESObjectREFR* a_ref);

	// Once per frame, after the game advances its menus.
	void Update();
}
