#include "AddressCheck.h"
#include "History.h"
#include "MenuTick.h"
#include "Scanner.h"
#include "Selection.h"
#include "Settings.h"

namespace
{
	bool g_active = false;

	void OnMessage(SFSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg && a_msg->type == SFSE::MessagingInterface::kPostDataLoad && g_active) {
			WSA::Scanner::CheckTemplate();
			REX::INFO("Ready");
		}
	}
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	// Each patched call or jump takes 14 bytes of trampoline (up to 14 of them).
	SFSE::Init(a_sfse, { .trampoline = true, .trampolineSize = 256 });

	REX::INFO("{} {} loading", SFSE::GetPluginName(), SFSE::GetPluginVersion().string());
	auto& settings = WSA::Settings::Get();
	settings.Load();
	if (!settings.enabled) {
		REX::INFO("Disabled (bEnabled = 0)");
		return true;
	}
	if (settings.debugLog) {
		REX::INFO("Detailed log on (bDebugLog = 1)");
	}
	REX::INFO("Workshop template {:08X}; remove after use {}; autosave on workshop {}; decorate key {:#04X}; scanner Decorate button {} (\"{}\")",
		settings.workshopTemplate, settings.removeWorkshop, settings.autosaveOnWorkshop, settings.decorateKey, settings.decorateButton, settings.decorateLabel);
	REX::INFO("Selection: any object {}, loose items {}, statics {}, pack-ins {}, doors {}, load doors {}, hold to open {} ({:.2f} s, \"{}\"), release unmoved {}",
		settings.selectAnyObject, settings.selectLooseItems, settings.selectStatics, settings.selectPackIns, settings.selectDoors,
		settings.selectLoadDoors, settings.holdToOpenDoor, settings.openDoorHoldTime, settings.openDoorLabel, settings.releaseUnmoved);

	// Check every Address Library ID up front, so a missing one leaves the game untouched instead of
	// ending it; then check the calls before patching them.
	// Each part checks its calls before patching and patches nothing if they differ.
	g_active = WSA::Address::AllPresent();
	if (g_active) {
		const bool scanner = WSA::Scanner::Install();
		const bool selection = WSA::Selection::Install();
		const bool history = settings.history && WSA::History::Install();
		WSA::MenuTick::Install(scanner, selection && settings.holdToOpenDoor, settings.decorateButton, history);
		g_active = scanner || selection;
	}
	if (!g_active) {
		REX::ERROR("The plugin stays inactive");
	}

	const auto* messaging = SFSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnMessage)) {
		REX::ERROR("Could not register for SFSE messages");
	}
	return true;
}
