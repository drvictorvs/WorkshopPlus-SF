#pragma once

// Optional OSF Settings integration (https://github.com/ozooma10/osf-settings).
//
// With OSFSettings.dll loaded:
// - the settings page from Data/SFSE/Plugins/OSF/Settings/schemas/workshopplus-sf.json supplies the
//   values (the INI is then only a fallback, except bEnabled = 0, which keeps the plugin from loading,
//   and bDebugLog), and changes apply while the game runs (the workshop template at the next start);
// - problems are listed in its Mod Issues tab.
// Without it, the INI is used.
namespace WSA::OSF
{
	inline constexpr const char* kModID = "workshopplus-sf";

	// Records a problem for the Mod Issues tab. Safe to call before Connect: reports are queued
	// and sent when OSF Settings is reached.
	void ReportIssue(const char* a_id, std::string a_title, std::string a_impact, std::string a_nextSteps, bool a_error = true);

	// At SFSE kPostLoad: attaches to OSF Settings if it's loaded, subscribes to value changes, reads
	// the values, and sends queued issues.
	void Connect();

	// On the game thread (once per frame, after the menus advance): applies values changed in OSF
	// Settings since last time.
	void ApplyChanges();
}
