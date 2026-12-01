#include "AddressCheck.h"
#include "Scanner.h"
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
	// Each patched call takes 14 bytes of trampoline (5 calls).
	SFSE::Init(a_sfse, { .trampoline = true, .trampolineSize = 128 });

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
	REX::INFO("Workshop template {:08X}; replace outpost placement: {}", settings.workshopTemplate,
		settings.replaceOutpostPlacement ? "yes" : "no");

	// Check every Address Library ID up front, so a missing one leaves the game untouched instead of
	// ending it; then check the calls before patching them.
	g_active = WSA::Address::AllPresent() && WSA::Scanner::Install();
	if (!g_active) {
		REX::ERROR("The plugin stays inactive");
	}

	const auto* messaging = SFSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnMessage)) {
		REX::ERROR("Could not register for SFSE messages");
	}
	return true;
}
