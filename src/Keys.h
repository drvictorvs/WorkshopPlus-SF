#pragma once

// Keys the plugin takes in workshop mode before any menu sees them: Ctrl+Z and Ctrl+Y (undo and
// redo; Z alone is the workshop menu's previous category) and the door key (Shift+E: E alone is the
// menu's move). The game's menu controls get each frame's input events first; the plugin hooks that
// slot (MenuControls::PerformInputProcessing) and stops a key it takes (status kStop: no menu handler
// sees it) until the key is released.
namespace WSA::Keys
{
	// Called for each key press in workshop mode (not for repeats or releases), on the thread that
	// runs the menu controls, with the key's Windows virtual-key code. True takes the press.
	using Handler = bool (*)(std::uint32_t a_key);

	// Hooks the menu controls' input slot. Another mod may hook the same slot; the plugin then calls
	// through it. False if it isn't hooked: each part then reads its keys every frame, and the menu
	// sees them too.
	bool Install();
	bool Installed();

	// Adds a handler; handlers are asked in the order they were added, and the first that takes a
	// press has it.
	void Add(Handler a_handler);

	// From the menu tick: whether workshop mode is on (keys are only taken then).
	void SetInWorkshop(bool a_in);
}
