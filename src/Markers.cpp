#include "Markers.h"

#include "GameIDs.h"
#include "MarkerFile.h"

namespace WSA::Markers
{
	namespace
	{
		// How far a reference may be from where a marker was noted and still be that marker. Markers
		// don't move (workshops aren't selectable), so this only allows for rounding; a reference
		// of the same form ID and base anywhere else is another game's (a ship's decoration workshop).
		constexpr float kNear = 2.0F;  // meters

		// The most markers Markers.txt keeps; past it, the ones seen longest ago go.
		constexpr std::size_t kMaxRecords = 500;

		// Never erased during the game, so pointers to them stay valid (Scanner keeps one).
		std::vector<std::unique_ptr<Marker>> g_markers;
		std::uint64_t                        g_revision{ 1 };

		std::int64_t Now()
		{
			return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
		}

		std::optional<std::filesystem::path> FilePath()
		{
			const auto logs = SFSE::log::log_directory();  // ...\My Games\Starfield\SFSE\Logs
			if (!logs) {
				return std::nullopt;
			}
			return logs->parent_path() / "WorkshopPlusSF" / "Markers.txt";
		}

		bool Near(const Engine::Vec3& a_a, const Engine::Vec3& a_b)
		{
			const float dx = a_a.x - a_b.x;
			const float dy = a_a.y - a_b.y;
			const float dz = a_a.z - a_b.z;
			return dx * dx + dy * dy + dz * dz <= kNear * kNear;
		}

		bool Matches(const Marker& a_marker, RE::TESObjectREFR* a_ref)
		{
			auto* const base = Engine::BaseObject(a_ref);
			return Engine::FormID(a_ref) == a_marker.formID && base && Engine::FormID(base) == a_marker.base &&
			       Near(a_marker.position, Engine::Position(a_ref));
		}

		MarkerFile::Record ToRecord(const Marker& a_marker)
		{
			return { a_marker.formID, a_marker.base, a_marker.position.x, a_marker.position.y, a_marker.position.z, a_marker.beacon,
				a_marker.refused, a_marker.placed, a_marker.lastSeen, a_marker.place };
		}

		void Save()
		{
			const auto path = FilePath();
			if (!path) {
				REX::WARN("Markers: can't find the Documents folder; kept markers aren't remembered");
				return;
			}
			std::vector<MarkerFile::Record> records;
			for (const auto& marker : g_markers) {
				if (marker->recorded) {
					records.push_back(ToRecord(*marker));
				}
			}
			std::error_code ec;
			std::filesystem::create_directories(path->parent_path(), ec);
			auto temp = *path;
			temp += ".tmp";
			{
				std::ofstream out(temp, std::ios::binary | std::ios::trunc);
				out << MarkerFile::Format(records);
				if (!out) {
					REX::ERROR("Markers: could not write {}", temp.string());
					return;
				}
			}
			std::filesystem::rename(temp, *path, ec);
			if (ec) {
				REX::ERROR("Markers: could not replace {}: {}", path->string(), ec.message());
			}
		}
	}

	void Load()
	{
		const auto path = FilePath();
		if (!path) {
			REX::WARN("Markers: can't find the Documents folder; kept markers aren't remembered");
			return;
		}
		std::ifstream in(*path, std::ios::binary);
		if (!in) {
			REX::INFO("Markers: none remembered yet ({})", path->string());
			return;
		}
		std::size_t skipped = 0;
		auto        records = MarkerFile::Parse(in, &skipped);
		const auto  read = records.size();
		MarkerFile::Trim(records, kMaxRecords);
		for (auto& record : records) {
			auto marker = std::make_unique<Marker>();
			marker->formID = record.formID;
			marker->base = record.base;
			marker->position = { record.x, record.y, record.z };
			marker->beacon = record.beacon;
			marker->refused = record.refused;
			marker->placed = record.placed;
			marker->lastSeen = record.lastSeen;
			marker->place = std::move(record.place);
			marker->recorded = true;
			marker->announced = true;
			g_markers.push_back(std::move(marker));
		}
		REX::INFO("Markers: {} remembered in {}{}{}", g_markers.size(), path->string(),
			skipped ? std::format(" ({} lines unreadable)", skipped) : std::string{},
			read > g_markers.size() ? std::format(" ({} oldest dropped)", read - g_markers.size()) : std::string{});
	}

	Marker* Find(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return nullptr;
		}
		const auto formID = Engine::FormID(a_ref);
		// Newest first: a marker placed in this session wins over one remembered with the same ID.
		for (auto it = g_markers.rbegin(); it != g_markers.rend(); ++it) {
			if ((*it)->formID == formID && Matches(**it, a_ref)) {
				return it->get();
			}
		}
		return nullptr;
	}

	Marker& Add(RE::TESObjectREFR* a_ref, bool a_beacon, std::uint8_t a_refused, std::string a_place)
	{
		auto  marker = std::make_unique<Marker>();
		auto* base = Engine::BaseObject(a_ref);
		marker->formID = Engine::FormID(a_ref);
		marker->base = base ? Engine::FormID(base) : 0;
		marker->position = Engine::Position(a_ref);
		marker->beacon = a_beacon;
		marker->refused = a_refused;
		marker->placed = Now();
		marker->lastSeen = marker->placed;
		marker->place = std::move(a_place);
		g_markers.push_back(std::move(marker));
		return *g_markers.back();
	}

	void Keep(Marker& a_marker, RE::TESObjectREFR* a_ref)
	{
		if (a_ref) {
			a_marker.position = Engine::Position(a_ref);
		}
		a_marker.lastSeen = Now();
		a_marker.removed = false;
		// The same reference remembered twice (once from an earlier session): keep one line for it.
		for (const auto& other : g_markers) {
			if (other.get() != &a_marker && other->recorded && other->formID == a_marker.formID && a_ref && Matches(*other, a_ref)) {
				other->recorded = false;
			}
		}
		if (!std::exchange(a_marker.recorded, true)) {
			REX::INFO("Markers: remembering {:08X} ({}, {})", a_marker.formID, KindName(a_marker),
				a_marker.place.empty() ? "unnamed place" : a_marker.place);
		}
		++g_revision;
		Save();
	}

	void Forget(Marker& a_marker)
	{
		a_marker.removed = true;
		if (std::exchange(a_marker.recorded, false)) {
			REX::INFO("Markers: forgetting {:08X}", a_marker.formID);
			++g_revision;
			Save();
		}
	}

	std::vector<Live> Kept()
	{
		std::vector<Live> live;
		const auto        now = Now();
		for (const auto& marker : g_markers) {
			if (!marker->recorded || marker->removed) {
				continue;
			}
			auto* const form = Engine::LookupForm(marker->formID);
			if (!form || Engine::FormType(form) != GameID::FormType::Reference) {
				continue;
			}
			auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(form);
			if (!Matches(*marker, ref) || Engine::IsDeleted(ref) || Engine::IsDisabled(ref)) {
				continue;
			}
			// A newer entry with the same ID (placed in this session) is the one in use.
			if (Find(ref) != marker.get()) {
				continue;
			}
			marker->lastSeen = now;
			live.push_back({ marker.get(), ref });
		}
		return live;
	}

	std::optional<Live> InCell(const void* a_cell)
	{
		if (!a_cell) {
			return std::nullopt;
		}
		for (auto it = g_markers.rbegin(); it != g_markers.rend(); ++it) {
			auto& marker = **it;
			if (marker.removed) {
				continue;
			}
			auto* const form = Engine::LookupForm(marker.formID);
			if (!form || Engine::FormType(form) != GameID::FormType::Reference) {
				continue;
			}
			auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(form);
			if (Engine::ParentCell(ref) != a_cell || !Matches(marker, ref) || Engine::IsDeleted(ref) || Engine::IsDisabled(ref) ||
				Find(ref) != &marker) {
				continue;
			}
			return Live{ &marker, ref };
		}
		return std::nullopt;
	}

	std::uint64_t Revision() { return g_revision; }

	std::string_view KindName(const Marker& a_marker)
	{
		switch (a_marker.base) {
		case 0x002EF273:
			return "decoration marker";
		case GameID::kOutpostBeaconActivator:
			return "outpost beacon";
		case 0x00024DC7:
			return "home workshop";
		default:
			return a_marker.beacon ? "outpost beacon" : "workshop";
		}
	}
}
