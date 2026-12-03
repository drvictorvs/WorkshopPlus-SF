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
				*static_cast<bool*>(a_opt.target) = *v != 0;
				break;
			case Kind::Number:
				*static_cast<std::uint32_t*>(a_opt.target) = static_cast<std::uint32_t>(*v);
				break;
			default:
				break;
			}
		}
	}

	void Settings::Load()
	{
		const Option options[]{
			{ "General", "bEnabled", Kind::Bool, &enabled },
			{ "General", "iDecorateKey", Kind::Number, &decorateKey },
			{ "General", "iWorkshopTemplate", Kind::Number, &workshopTemplate },
			{ "General", "bRemoveWorkshop", Kind::Bool, &removeWorkshop },
			{ "General", "iAutosaveOnWorkshop", Kind::Number, &autosaveOnWorkshop },
			{ "General", "bDebugLog", Kind::Bool, &debugLog },
			{ "Scanner", "bDecorateButton", Kind::Bool, &decorateButton },
			{ "Scanner", "sDecorateLabel", Kind::String, &decorateLabel },
			{ "Scanner", "iDecorateButtonKey", Kind::Number, &decorateButtonKey },
			{ "History", "bHistory", Kind::Bool, &history },
			{ "History", "bHistoryWindow", Kind::Bool, &historyWindow },
			{ "History", "sHistoryTitle", Kind::String, &historyTitle },
			{ "History", "iHistoryLines", Kind::Number, &historyLines },
			{ "History", "iHistoryFontSize", Kind::Number, &historyFontSize },
			{ "History", "fHistoryX", Kind::Float, &historyX },
			{ "History", "fHistoryY", Kind::Float, &historyY },
			{ "Selection", "bSelectInShips", Kind::Bool, &selectInShips },
			{ "Selection", "bSelectShipStatics", Kind::Bool, &selectShipStatics },
			{ "Selection", "bShowLocked", Kind::Bool, &showLocked },
			{ "Selection", "sLockedMessage", Kind::String, &lockedMessage },
			{ "Selection", "bSelectAnyObject", Kind::Bool, &selectAnyObject },
			{ "Selection", "bSelectLooseItems", Kind::Bool, &selectLooseItems },
			{ "Selection", "bSelectStatics", Kind::Bool, &selectStatics },
			{ "Selection", "bSelectPackIns", Kind::Bool, &selectPackIns },
			{ "Selection", "bSelectDoors", Kind::Bool, &selectDoors },
			{ "Selection", "bSelectLoadDoors", Kind::Bool, &selectLoadDoors },
			{ "Selection", "bHoldToOpenDoor", Kind::Bool, &holdToOpenDoor },
			{ "Selection", "fOpenDoorHoldTime", Kind::Float, &openDoorHoldTime },
			{ "Selection", "sOpenDoorLabel", Kind::String, &openDoorLabel },
			{ "Selection", "iOpenDoorHoldKey", Kind::Number, &openDoorHoldKey },
			{ "Selection", "bReleaseUnmoved", Kind::Bool, &releaseUnmoved },
		};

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
