#pragma once

// Undo and redo for workshop mode (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z), with a history panel and an
// Options (Ctrl) button on the workshop menu's bar.
//
// What goes in the history, from the workshop's own item events (Workshop::ItemPlacedEvent,
// ItemMovedEvent, ItemRemovedEvent) and the menu's move action:
// - Moves: when the menu's move action (E) goes through for an object, the plugin notes where that
//   object and everything stacked on it are; when the workshop says the object was moved (or the
//   engine is back at rest after the edit, or the next edit starts, or you undo) it notes where they
//   ended up; an edit that moved nothing (cancelled) records nothing. Undo moves them back with the
//   engine's MoveTo and restores what each stood on (WorkshopStackedItemParentKEYWORD); redo moves
//   them again.
// - Building: undo removes what you built through the workshop menu's own Delete (ID 121801), which
//   refunds it the way the game does (and asks first where the game asks). It can't be redone yet:
//   building again would have to go through the game's build path to be charged.
// - Removing, and replacing (removed and built in the same frame, as a variant change does): listed,
//   grayed out, and skipped by undo and redo; they can't be undone yet (the game deletes what it
//   removes).
// Undo takes the latest entry that can be undone; redo the earliest undone one. A new action drops
// what could be redone. The keys are taken from the game's menu controls before the workshop menu
// sees them (Z alone is its previous category). The history lasts for one workshop session.
namespace WSA::History
{
	// Finds the workshop engine and hooks the menu controls' input slot (the keys).
	bool Install();

	// Registers for the workshop's item events (their sources exist once the game's data is loaded).
	// Without them, moves are still recorded (when the engine is back at rest), and building and
	// removing aren't.
	void RegisterEvents();

	// The menu's move action is about to start an edit of a_ref (the object you aim at).
	void EditStarting(RE::TESObjectREFR* a_ref);

	// Once per frame, after the game advances its menus.
	void Update();
}
