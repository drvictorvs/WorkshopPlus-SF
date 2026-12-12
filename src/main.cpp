#include "AddressCheck.h"
#include "DoorHold.h"
#include "EditForm.h"
#include "History.h"
#include "Keys.h"
#include "MarkerMenu.h"
#include "Markers.h"
#include "MenuTick.h"
#include "OSF.h"
#include "Scanner.h"
#include "Selection.h"
#include "Settings.h"

namespace
{
	bool g_active = false;
	bool g_menuTick = false;  // the per-frame update runs (the kept markers menu is answered there)
	bool g_history = false;   // undo and redo are installed (they listen to the workshop's item events)

	void OnMessage(SFSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		switch (a_msg->type) {
		case SFSE::MessagingInterface::kPostLoad:
			// OSF Settings starts its services during its own plugin load; kPostLoad is the earliest
			// point that doesn't depend on load order. Also delivers any queued Mod Issues.
			WSA::OSF::Connect();
			if (g_active) {
				WSA::MarkerMenu::RegisterHotkey();
			}
			break;
		case SFSE::MessagingInterface::kPostPostLoad:
			// OSF UI's C++ interface is acquired after kPostPostLoad's start (its own docs).
			if (g_active) {
				if (g_menuTick) {
					WSA::MarkerMenu::Connect();
				} else {
					REX::WARN("No kept markers menu: the per-frame update isn't installed");
				}
				WSA::MarkerMenu::RegisterHotkey();  // nothing once registered
			}
			break;
		case SFSE::MessagingInterface::kPostDataLoad:
			if (!g_active) {
				break;
			}
			// Values OSF Settings had ready only after kPostLoad.
			WSA::OSF::ApplyChanges();
			WSA::MarkerMenu::RegisterHotkey();  // nothing once registered
			WSA::Scanner::CheckTemplate();
			if (g_history) {
				WSA::History::RegisterEvents();
			}
			REX::INFO("Ready");
			break;
		default:
			break;
		}
	}

	void ReportInactive(const std::string& a_why, const std::string& a_nextSteps)
	{
		WSA::OSF::ReportIssue("inactive", "Workshop Plus is inactive",
			"The scanner and workshop mode work as in the game. " + a_why, a_nextSteps);
	}

	constexpr const char* kUpdate = "Check for an update of Workshop Plus. WorkshopPlusSF.log (Documents\\My Games\\Starfield\\SFSE\\Logs) says which part failed.";
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	// Each patched call or jump takes 14 bytes of trampoline (18 of them), the pack-in group detour 19
	// more for its copied first bytes.
	SFSE::Init(a_sfse, { .trampoline = true, .trampolineSize = 512 });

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
	REX::INFO("Workshop template {:08X}; remove markers {} (0 none, 1 decoration, 2 all); autosave on workshop {}; decorate key {:#04X}; scanner Decorate button {} (\"{}\")",
		settings.workshopTemplate, settings.removeMarkers, settings.autosaveOnWorkshop, settings.decorateKey, settings.decorateButton, settings.decorateLabel);
	REX::INFO("Selection: any object {}, refusal message \"{}\", door key {} (key {:#04X}, modifier {:#04X}; hold {:.2f} s; \"{}\" / \"{}\"), release unmoved {}, "
			  "ship modules unlocked {}, other workshops' objects {} (0 never, 1 borrow, 2 take), quest objects {}, workshops {}, aim past key {:#04X}",
		settings.selectAnyObject, settings.lockedMessage, settings.openDoors, settings.openDoorKey, settings.openDoorModifier, settings.openDoorHoldTime,
		settings.openDoorLabel, settings.closeDoorLabel, settings.releaseUnmoved, settings.unlockShipModules, settings.otherWorkshops,
		settings.questObjects, settings.workshopObjects, settings.pickThroughKey);
	REX::INFO("  outposts {}; ships {}; homes {}", WSA::Settings::Describe(settings.outpost), WSA::Settings::Describe(settings.ship),
		WSA::Settings::Describe(settings.home));
	REX::INFO("Markers: button {} (key {:#04X}, \"{}\" / \"{}\"), refusal warning {}", settings.markerButton, settings.markerKey,
		settings.markerKeepLabel, settings.markerRemoveLabel, settings.refusalWarning);

	// Check every Address Library ID up front, so a missing one leaves the game untouched instead of
	// ending it; then check the calls before patching them.
	// Each part checks its calls before patching and patches nothing if they differ. The parts that
	// settings switch on and off (history, the Decorate button, the door key) go in whatever the
	// settings say, and check them as they run, so a change in OSF Settings applies in play.
	std::string missing;
	g_active = WSA::Address::AllPresent(&missing);
	if (!g_active) {
		ReportInactive("Missing from the Address Library: " + missing + ".",
			"Install the Address Library for SFSE Plugins that matches your game version, or update Workshop Plus.");
	} else {
		const bool scanner = WSA::Scanner::Install();
		const bool selection = WSA::Selection::Install();
		const bool editForm = WSA::EditForm::Install();
		WSA::Keys::Install();
		WSA::DoorHold::Install();
		const bool history = WSA::History::Install();
		const bool menus = WSA::MenuTick::Install(scanner, selection, true, history);
		g_menuTick = menus && scanner;
		g_history = history && menus;
		g_active = scanner || selection;
		if (!g_active) {
			ReportInactive("The game's code isn't what this version expects.", kUpdate);
		} else {
			if (!scanner) {
				WSA::OSF::ReportIssue("scanner", "Workshop Plus: no workshop from the scanner",
					"The scanner's outpost button works as in the game: no decorate workshop, no Decorate button. The game's code isn't what this version expects.",
					kUpdate, false);
			}
			if (!selection) {
				WSA::OSF::ReportIssue("selection", "Workshop Plus: only the workshop's own items can be moved",
					"Workshop mode picks what the game lets it pick. The game's code isn't what this version expects.", kUpdate, false);
			}
			if (!editForm) {
				WSA::OSF::ReportIssue("editform", "Workshop Plus: no fix for the edit crash",
					"Editing an object a pack-in placed (a hab's walls, screens and built-in furniture, pieces of prefabs) can crash the game; keep those locked. The game's code isn't what this version expects.",
					kUpdate, false);
			}
			if (!history) {
				WSA::OSF::ReportIssue("history", "Workshop Plus: no undo and redo",
					"Ctrl+Z and Ctrl+Y do nothing in workshop mode. The game's code isn't what this version expects.", kUpdate, false);
			}
			if (!menus) {
				WSA::OSF::ReportIssue("menus", "Workshop Plus: no menu buttons, and the workshop it places stays",
					"No Decorate button on the scanner, no door key, no undo and redo, and the workshop the plugin places isn't removed when you leave workshop mode; changes in OSF Settings apply at the next start. The game's code isn't what this version expects.",
					kUpdate, false);
			}
		}
	}
	if (!g_active) {
		REX::ERROR("The plugin stays inactive");
	} else {
		// The markers kept in earlier sessions (Markers.txt).
		WSA::Markers::Load();
	}

	const auto* messaging = SFSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnMessage)) {
		REX::ERROR("Could not register for SFSE messages");
	}
	return true;
}
