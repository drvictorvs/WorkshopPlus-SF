#pragma once

// The workshop edit crash, fixed where it starts. When an edit starts (ID 121556), the game asks
// ID 73774 which form it edits: for a reference with pack-in data (ExtraGroupedPackin: an object a
// pack-in placed, such as a hab's walls, screens and built-in furniture) that is the pack-in it came
// from, not its own base. A pack-in form makes the edit treat the item as a pack-in item (ID 121601
// calls its slot 0x200), but such a reference the plugin made the workshop's is held as a single
// object (SingleWorkshopItem, which has no slot 0x200): the game crashed there, every time. The
// plugin replaces that call: when the item being edited is a single object and the answer is a
// pack-in, it answers the reference's own base, so the edit goes the way the game edits any single
// object. Pack-in items (PackinWorkshopItem, DecoratedHabWorkshopItem) are left alone. A single
// item whose own base is a pack-in has no single-object form: its edit doesn't start (no form, as
// the game does for a reference it can't find).
namespace WSA::EditForm
{
	// Checks the call and replaces it; false (and nothing patched) if it isn't the expected call.
	bool Install();
}
