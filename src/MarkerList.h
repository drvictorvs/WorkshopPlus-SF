#pragma once

// The markers the plugin kept, listed in OSF Settings: a "Kept markers" section on Workshop Plus's page
// (from OSF Settings 1.2.0; with older versions, a page of its own), one row per marker in the loaded
// game, nearest first. Each row is Keep or Delete; a marker set to Delete is removed once the settings
// menu and the pause menu are closed (the one workshop mode is on, when workshop mode ends), as leaving
// workshop mode removes one: what was built there stays.
//
// The section is a runtime provider (OSF Settings' providers API, 1.0): its rows change with the
// markers, so it can't be a static schema. It is rebuilt whenever the settings menu opens and whenever
// the markers change; with no kept marker it is withdrawn. bMarkerList = 0 turns it off.
namespace WSA::MarkerList
{
	// At SFSE kPostLoad: attaches to OSF Settings' providers service, if OSF Settings is loaded.
	void Connect();

	// Once per frame, on the game thread.
	void Update();
}
