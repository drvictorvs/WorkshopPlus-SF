#include "Settings.h"

namespace WSA
{
	namespace
	{
		enum class Kind
		{
			Bool,
			Number,
			Float,
			String
		};

		struct Option
		{
			const char* section;
			const char* key;
			Kind        kind;
			void*       target;
			// Keys from before 0.16.0 that now set the same thing in more than one place.
			void* also{ nullptr };
			void* alsoToo{ nullptr };
		};

		std::string Trim(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(" \t\r\n");
			if (first == std::string_view::npos) {
				return {};
			}
			const auto last = a_text.find_last_not_of(" \t\r\n");
			return std::string(a_text.substr(first, last - first + 1));
		}

		std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		std::optional<std::uint64_t> ParseNumber(const std::string& a_value)
		{
			try {
				std::size_t used = 0;
				const bool  hex = a_value.size() > 2 && a_value[0] == '0' && (a_value[1] == 'x' || a_value[1] == 'X');
				const auto  v = std::stoull(a_value, &used, hex ? 16 : 10);
				return used == a_value.size() ? std::optional(v) : std::nullopt;
			} catch (...) {
				return std::nullopt;
			}
		}

		void Set(const Option& a_opt, const std::string& a_value)
		{
			if (a_opt.kind == Kind::String) {
				auto text = a_value;
				if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
					text = text.substr(1, text.size() - 2);
				}
				*static_cast<std::string*>(a_opt.target) = text;
				return;
			}
			if (a_opt.kind == Kind::Float) {
				try {
					std::size_t used = 0;
					const auto  f = std::stof(a_value, &used);
					if (used == a_value.size() && f >= 0.0f) {
						*static_cast<float*>(a_opt.target) = f;
						return;
					}
				} catch (...) {
				}
				REX::WARN("Ignoring {} = {} in [{}]: not a number", a_opt.key, a_value, a_opt.section);
				return;
			}
			const auto v = ParseNumber(a_value);
			if (!v || *v > 0xFFFFFFFF) {
				REX::WARN("Ignoring {} = {} in [{}]: not a number", a_opt.key, a_value, a_opt.section);
				return;
			}
			switch (a_opt.kind) {
			case Kind::Bool:
				for (auto* target : { a_opt.target, a_opt.also, a_opt.alsoToo }) {
					if (target) {
						*static_cast<bool*>(target) = *v != 0;
					}
				}
				break;
			case Kind::Number:
				*static_cast<std::uint32_t*>(a_opt.target) = static_cast<std::uint32_t>(*v);
				break;
			default:
				break;
			}
		}
	}

	std::string Settings::Describe(const PlaceRules& a_rules)
	{
		if (!a_rules.objects) {
			return "off";
		}
		std::string text = "on:";
		const std::pair<bool, const char*> kinds[]{
			{ a_rules.statics, "STAT" }, { a_rules.movableStatics, "MSTT" }, { a_rules.packIns, "PKIN" },
			{ a_rules.packInPieces, "pack-in pieces" }, { a_rules.furniture, "FURN" }, { a_rules.containers, "CONT" },
			{ a_rules.lights, "LIGH" }, { a_rules.doors, "DOOR" }, { a_rules.loadDoors, "load doors" },
			{ a_rules.activators, "ACTI" }, { a_rules.terminals, "TERM" }, { a_rules.looseItems, "loose items" },
			{ a_rules.generic, "GBFM" }, { a_rules.flora, "FLOR" }
		};
		for (const auto& [on, name] : kinds) {
			if (on) {
				text += ' ';
				text += name;
			}
		}
		return text;
	}

	void Settings::Load()
	{
		std::vector<Option> options{
			{ "General", "bEnabled", Kind::Bool, &enabled },
			{ "General", "iDecorateKey", Kind::Number, &decorateKey },
			{ "General", "iWorkshopTemplate", Kind::Number, &workshopTemplate },
			{ "General", "iRemoveMarkers", Kind::Number, &removeMarkers },
			// Before 0.17.0: 1 removed every marker, 0 none. 1 now means decoration markers (beacons stay).
			{ "General", "bRemoveWorkshop", Kind::Number, &removeMarkers },
			{ "General", "iAutosaveOnWorkshop", Kind::Number, &autosaveOnWorkshop },
			{ "General", "bDebugLog", Kind::Bool, &debugLog },
			{ "Markers", "bMarkerButton", Kind::Bool, &markerButton },
			{ "Markers", "iMarkerKey", Kind::Number, &markerKey },
			{ "Markers", "sMarkerKeepLabel", Kind::String, &markerKeepLabel },
			{ "Markers", "sMarkerRemoveLabel", Kind::String, &markerRemoveLabel },
			{ "Markers", "sMarkerKeptMessage", Kind::String, &markerKeptMessage },
			{ "Markers", "sMarkerRemovedMessage", Kind::String, &markerRemovedMessage },
			{ "Markers", "bRefusalWarning", Kind::Bool, &refusalWarning },
			{ "Markers", "sRefusalWarningText", Kind::String, &refusalWarningText },
			{ "Markers", "sLandingZoneWarning", Kind::String, &landingZoneWarning },
			{ "Scanner", "bDecorateButton", Kind::Bool, &decorateButton },
			{ "Scanner", "sDecorateLabel", Kind::String, &decorateLabel },
			{ "Scanner", "iDecorateButtonKey", Kind::Number, &decorateButtonKey },
			{ "History", "bHistory", Kind::Bool, &history },
			{ "History", "bHistoryBar", Kind::Bool, &historyBar },
			{ "History", "bHistoryWindow", Kind::Bool, &historyWindow },
			{ "History", "sHistoryTitle", Kind::String, &historyTitle },
			{ "History", "iHistoryLines", Kind::Number, &historyLines },
			{ "History", "iHistoryFontSize", Kind::Number, &historyFontSize },
			{ "History", "fHistoryX", Kind::Float, &historyX },
			{ "History", "fHistoryY", Kind::Float, &historyY },
			{ "Selection", "sLockedMessage", Kind::String, &lockedMessage },
			{ "Selection", "bSelectAnyObject", Kind::Bool, &selectAnyObject },
			{ "Selection", "bOpenDoors", Kind::Bool, &openDoors },
			{ "Selection", "iOpenDoorKey", Kind::Number, &openDoorKey },
			{ "Selection", "iOpenDoorModifier", Kind::Number, &openDoorModifier },
			{ "Selection", "fOpenDoorHoldTime", Kind::Float, &openDoorHoldTime },
			{ "Selection", "sOpenDoorLabel", Kind::String, &openDoorLabel },
			{ "Selection", "sCloseDoorLabel", Kind::String, &closeDoorLabel },
			// Before 0.23.0: holding the key was the only way, on doors E moved.
			{ "Selection", "bHoldToOpenDoor", Kind::Bool, &openDoors },
			{ "Selection", "iOpenDoorHoldKey", Kind::Number, &openDoorKey },
			{ "Selection", "bReleaseUnmoved", Kind::Bool, &releaseUnmoved },
			{ "Ships", "bModules", Kind::Bool, &unlockShipModules },
			// Before 0.23.0 the ship-module unlock was in [Selection].
			{ "Selection", "bUnlockShipModules", Kind::Bool, &unlockShipModules },
			{ "Selection", "iOtherWorkshops", Kind::Number, &otherWorkshops },
			{ "Selection", "bQuestObjects", Kind::Bool, &questObjects },
			{ "Selection", "bWorkshops", Kind::Bool, &workshopObjects },
			{ "Selection", "iPickThroughKey", Kind::Number, &pickThroughKey },
			// Before 0.16.0, [Selection] had one switch per kind for every place (statics and pack-ins
			// in ships had their own); whichever line comes later in the file wins.
			{ "Selection", "bSelectLooseItems", Kind::Bool, &outpost.looseItems, &ship.looseItems, &home.looseItems },
			{ "Selection", "bSelectStatics", Kind::Bool, &outpost.statics, &home.statics },
			{ "Selection", "bSelectPackIns", Kind::Bool, &outpost.packIns, &home.packIns },
			{ "Selection", "bSelectDoors", Kind::Bool, &outpost.doors, &ship.doors, &home.doors },
			{ "Selection", "bSelectLoadDoors", Kind::Bool, &outpost.loadDoors, &ship.loadDoors, &home.loadDoors },
			{ "Selection", "bSelectInShips", Kind::Bool, &ship.objects },
			{ "Selection", "bSelectShipStatics", Kind::Bool, &ship.statics, &ship.packIns },
		};
		const std::pair<const char*, PlaceRules*> places[]{ { "Outposts", &outpost }, { "Ships", &ship }, { "Homes", &home } };
		for (const auto& [section, rules] : places) {
			for (const auto& [key, member] : kPlaceKeys) {
				options.push_back({ section, key, Kind::Bool, &(rules->*member) });
			}
		}

		const auto    path = std::filesystem::path("Data/SFSE/Plugins/WorkshopPlusSF.ini");
		std::ifstream file(path);
		if (!file) {
			REX::INFO("No {} found; using defaults", path.string());
			return;
		}

		std::string section;
		std::string line;
		while (std::getline(file, line)) {
			if (const auto comment = line.find_first_of(";#"); comment != std::string::npos) {
				line.erase(comment);
			}
			line = Trim(line);
			if (line.empty()) {
				continue;
			}
			if (line.front() == '[' && line.back() == ']') {
				section = Lower(Trim(std::string_view(line).substr(1, line.size() - 2)));
				continue;
			}
			const auto eq = line.find('=');
			if (eq == std::string::npos) {
				continue;
			}
			const auto key = Lower(Trim(std::string_view(line).substr(0, eq)));
			const auto value = Trim(std::string_view(line).substr(eq + 1));
			for (const auto& opt : options) {
				if (Lower(opt.section) == section && Lower(opt.key) == key) {
					Set(opt, value);
					break;
				}
			}
		}
	}
}
