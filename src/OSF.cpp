#include "OSF.h"

#include "Settings.h"

#include "vendor/OSFSettings.h"
#include "vendor/OSFSettings_Diagnostics.h"

namespace WSA::OSF
{
	namespace
	{
		using OSFSettings::API::Status;

		struct Issue
		{
			std::string id;
			std::string title;
			std::string impact;
			std::string nextSteps;
			bool        error{ true };
		};

		OSFSettings::API::Client              g_settings;
		OSFSettings::API::Diagnostics::Client g_diagnostics;
		std::vector<Issue>                    g_pendingIssues;  // before Connect; load thread only
		std::atomic<bool>                     g_dirty{ false };
		bool                                  g_connected{ false };

		// The workshop template applies from the start only (the plugin's workshops are recognised by
		// it, so changing it in play would leave the ones placed before as strangers). Read once; the
		// "ini" option keeps the INI's form ID, noted before the first read.
		bool          g_templateRead{ false };
		std::uint32_t g_iniTemplate{ 0 };

		void Send(const Issue& a_issue)
		{
			const auto status = g_diagnostics.Report({
				.modId = kModID,
				.id = a_issue.id.c_str(),
				.severity = a_issue.error ? OSFSettings::API::Diagnostics::Severity::Error : OSFSettings::API::Diagnostics::Severity::Warning,
				.title = a_issue.title.c_str(),
				.impact = a_issue.impact.empty() ? nullptr : a_issue.impact.c_str(),
				.nextSteps = a_issue.nextSteps.empty() ? nullptr : a_issue.nextSteps.c_str(),
			});
			if (status != Status::Ok) {
				REX::WARN("OSF Settings did not accept issue {} (status {})", a_issue.id, std::to_underlying(status));
			}
		}

		void Warn(const char* a_key, Status a_status)
		{
			REX::WARN("OSF Settings: could not read {} (status {}); keeping the current value", a_key, std::to_underlying(a_status));
		}

		void ReadBool(const char* a_key, bool& a_value)
		{
			bool value = a_value;
			if (const auto status = g_settings.GetBool(kModID, a_key, &value); status == Status::Ok) {
				a_value = value;
			} else {
				Warn(a_key, status);
			}
		}

		void ReadInt(const char* a_key, std::uint32_t& a_value)
		{
			std::int64_t value = a_value;
			if (const auto status = g_settings.GetInt(kModID, a_key, &value); status == Status::Ok) {
				a_value = static_cast<std::uint32_t>(std::clamp<std::int64_t>(value, 0, std::numeric_limits<std::uint32_t>::max()));
			} else {
				Warn(a_key, status);
			}
		}

		void ReadFloat(const char* a_key, float& a_value)
		{
			double value = a_value;
			if (const auto status = g_settings.GetFloat(kModID, a_key, &value); status == Status::Ok) {
				a_value = static_cast<float>(value);
			} else {
				Warn(a_key, status);
			}
		}

		void ReadString(const char* a_key, std::string& a_value)
		{
			std::string value;
			if (const auto status = g_settings.GetString(kModID, a_key, value); status == Status::Ok) {
				if (value != a_value) {
					a_value = std::move(value);
				}
			} else {
				Warn(a_key, status);
			}
		}

		std::optional<std::string> ReadEnum(const char* a_key)
		{
			std::string value;
			if (const auto status = g_settings.GetEnum(kModID, a_key, value); status != Status::Ok) {
				Warn(a_key, status);
				return std::nullopt;
			}
			return value;
		}

		// The plugin's key code: 0 when unbound (no key).
		void ReadKey(const char* a_key, std::uint32_t& a_value)
		{
			std::uint32_t value = a_value;
			if (const auto status = g_settings.GetKey(kModID, a_key, &value); status == Status::Ok) {
				a_value = value == OSFSettings::API::kUnboundKey ? 0 : value;
			} else {
				Warn(a_key, status);
			}
		}

		// OSF Settings stores the key you press, and Shift, Ctrl and Alt come as their left or right
		// code (L Shift = 0xA0). As a modifier, either side counts: the generic code (0x10).
		std::uint32_t EitherSide(std::uint32_t a_key)
		{
			switch (a_key) {
			case 0xA0:
			case 0xA1:
				return 0x10;
			case 0xA2:
			case 0xA3:
				return 0x11;
			case 0xA4:
			case 0xA5:
				return 0x12;
			default:
				return a_key;
			}
		}

		void ReadTemplate(Settings& a_settings)
		{
			const auto option = ReadEnum("workshopTemplate");
			if (!option) {
				return;
			}
			g_templateRead = true;
			if (*option == "shipDecoration") {
				a_settings.workshopTemplate = 0x002EF273;
			} else if (*option == "playerHome") {
				a_settings.workshopTemplate = 0x00024DC7;
			} else if (*option == "outpostBeacon") {
				a_settings.workshopTemplate = 0x002C60E9;
			} else if (*option == "ini") {
				a_settings.workshopTemplate = g_iniTemplate;
			} else {
				REX::WARN("OSF Settings: unknown workshopTemplate option {}; keeping {:08X}", *option, a_settings.workshopTemplate);
			}
		}

		void ReadAutosave(Settings& a_settings)
		{
			const auto option = ReadEnum("autosaveOnWorkshop");
			if (!option) {
				return;
			}
			if (*option == "never") {
				a_settings.autosaveOnWorkshop = 0;
			} else if (*option == "decorating") {
				a_settings.autosaveOnWorkshop = 1;
			} else if (*option == "any") {
				a_settings.autosaveOnWorkshop = 2;
			} else {
				REX::WARN("OSF Settings: unknown autosaveOnWorkshop option {}; keeping {}", *option, a_settings.autosaveOnWorkshop);
			}
		}

		void Read()
		{
			auto& s = Settings::Get();

			// Without the page (its schema didn't load: OSF Settings lists why in Mod Issues), every read
			// would fail: say so once and keep the INI's values.
			bool enabled = s.enabled;
			if (const auto status = g_settings.GetBool(kModID, "enabled", &enabled); status == Status::UnknownMod) {
				REX::WARN("OSF Settings has no page for {} (schemas/{}.json missing or not loaded); using the INI", kModID, kModID);
				return;
			}

			// [General]
			ReadBool("enabled", s.enabled);
			std::uint32_t decorateKey = s.decorateKey;
			ReadKey("decorateKey", decorateKey);
			s.decorateKey = EitherSide(decorateKey);
			if (!g_templateRead) {
				ReadTemplate(s);
			}
			ReadBool("removeWorkshop", s.removeWorkshop);
			ReadAutosave(s);

			// [Scanner]
			ReadBool("decorateButton", s.decorateButton);
			ReadKey("decorateButtonKey", s.decorateButtonKey);
			ReadString("decorateLabel", s.decorateLabel);

			// [History]
			ReadBool("history", s.history);
			ReadBool("historyWindow", s.historyWindow);
			ReadString("historyTitle", s.historyTitle);
			ReadInt("historyLines", s.historyLines);
			ReadInt("historyFontSize", s.historyFontSize);
			ReadFloat("historyX", s.historyX);
			ReadFloat("historyY", s.historyY);

			// [Selection]
			ReadBool("selectAnyObject", s.selectAnyObject);
			ReadBool("selectLooseItems", s.selectLooseItems);
			ReadBool("selectStatics", s.selectStatics);
			ReadBool("selectPackIns", s.selectPackIns);
			ReadBool("selectDoors", s.selectDoors);
			ReadBool("holdToOpenDoor", s.holdToOpenDoor);
			ReadFloat("openDoorHoldTime", s.openDoorHoldTime);
			ReadString("openDoorLabel", s.openDoorLabel);
			ReadKey("openDoorHoldKey", s.openDoorHoldKey);
			ReadBool("selectLoadDoors", s.selectLoadDoors);
			ReadBool("selectInShips", s.selectInShips);
			ReadBool("selectShipStatics", s.selectShipStatics);
			ReadBool("showLocked", s.showLocked);
			ReadString("lockedMessage", s.lockedMessage);
			ReadBool("releaseUnmoved", s.releaseUnmoved);

			REX::INFO("Settings from OSF Settings: enabled {}; workshop template {:08X}; remove after use {}; autosave on workshop {}; decorate key {:#04X}; "
					  "scanner Decorate button {} (key {:#04X}, \"{}\"); history {} (panel {})",
				s.enabled, s.workshopTemplate, s.removeWorkshop, s.autosaveOnWorkshop, s.decorateKey, s.decorateButton, s.decorateButtonKey,
				s.decorateLabel, s.history, s.historyWindow);
			REX::INFO("Selection from OSF Settings: any object {}, loose items {}, statics {}, pack-ins {}, doors {}, load doors {}, in ships {} (statics {}), show locked {} (\"{}\"), "
					  "hold to open {} ({:.2f} s, key {:#04X}, \"{}\"), release unmoved {}",
				s.selectAnyObject, s.selectLooseItems, s.selectStatics, s.selectPackIns, s.selectDoors, s.selectLoadDoors, s.selectInShips,
				s.selectShipStatics, s.showLocked, s.lockedMessage, s.holdToOpenDoor, s.openDoorHoldTime, s.openDoorHoldKey, s.openDoorLabel, s.releaseUnmoved);
		}

		// Runs on an SFSE task, without a main-thread guarantee: only flag the change here.
		void OnChanged(const char*, const char*, void*) noexcept
		{
			g_dirty.store(true);
		}
	}

	void ReportIssue(const char* a_id, std::string a_title, std::string a_impact, std::string a_nextSteps, bool a_error)
	{
		Issue issue{ a_id, std::move(a_title), std::move(a_impact), std::move(a_nextSteps), a_error };
		if (g_diagnostics) {
			Send(issue);
		} else {
			g_pendingIssues.push_back(std::move(issue));
		}
	}

	void Connect()
	{
		if (g_diagnostics.Init()) {
			for (const auto& issue : g_pendingIssues) {
				Send(issue);
			}
			g_pendingIssues.clear();
		}

		if (!g_settings.Init()) {
			REX::INFO("OSF Settings not found; using the INI");
			return;
		}
		g_iniTemplate = Settings::Get().workshopTemplate;

		// Subscribe before the first read, so no change falls in between.
		OSFSettings::API::Subscription subscription{};
		if (const auto status = g_settings.Subscribe(kModID, OnChanged, nullptr, &subscription); status != Status::Ok) {
			REX::WARN("OSF Settings: could not subscribe to changes (status {}); values are read once", std::to_underlying(status));
		}
		g_connected = true;

		if (g_settings.IsReady()) {
			Read();
		} else {
			// Its first change notification arrives when it's ready.
			REX::INFO("OSF Settings found but not ready yet; reading values when it is");
		}
	}

	void ApplyChanges()
	{
		if (g_connected && g_dirty.exchange(false)) {
			Read();
		}
	}
}
