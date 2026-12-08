#pragma once

// The kept markers menu: an OSF UI view (Data/SFSE/Plugins/OSF/UI/views/workshopplus-sf/markers),
// opened from OSF Settings (its launcher card, Workshop Plus: Kept markers) or with the "Open kept
// markers" hotkey. It lists the markers the plugin kept in the loaded game (Markers), nearest first,
// and deletes the one you pick: removed at once, as leaving workshop mode removes one (what was built
// there stays); the one workshop mode is on, when workshop mode ends.
//
// The page asks through two request endpoints, answered on the game thread (Update):
//   "markers": {"version", "area", "markers":[{"id", "place", "kind", "beacon", "placed", "inside",
//               "distance" (meters, or null when not where you are), "refusal", "inUse", "leaving"}]}
//   "delete" {"id": "FF00ABCD"}: {"ok", "later" (removed when workshop mode ends), "message"}
namespace WSA::MarkerMenu
{
	// At SFSE kPostLoad, kPostPostLoad and kPostDataLoad (nothing once done): registers the hotkey's
	// callback with OSF Settings.
	void RegisterHotkey();

	// At SFSE kPostPostLoad: OSF UI's C++ interface (2.0); registers the page's endpoints. Only when
	// the per-frame update runs (the requests are answered there).
	void Connect();

	// Once per frame, on the game thread: answers the page's requests.
	void Update();
}
