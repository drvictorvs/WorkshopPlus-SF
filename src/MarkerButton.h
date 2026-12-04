#pragma once

// A button on the workshop menu's bar while workshop mode is on a marker the plugin placed in this
// session: its label says whether the marker stays or is removed when you leave, and pressing its key
// or clicking it switches that (bMarkerButton, iMarkerKey).
namespace WSA::MarkerButton
{
	// Once per frame, after Scanner::Update.
	void Update();
}
