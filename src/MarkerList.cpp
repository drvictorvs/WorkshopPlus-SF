#include "MarkerList.h"

#include "Engine.h"
#include "Json.h"
#include "MarkerSchema.h"
#include "Markers.h"
#include "OSF.h"
#include "Scanner.h"
#include "Settings.h"

#include "vendor/OSFSettings_Providers.h"

#include <ctime>

namespace WSA::MarkerList
{
	namespace
	{
		using OSFSettings::API::Status;
		namespace Providers = OSFSettings::API::Providers;

		// The section's own mod ID: a runtime provider can't share the static schema's.
		constexpr const char* kListModID = "workshopplus-sf-markers";
		constexpr const char* kTitle = "Workshop Plus: kept markers";
		constexpr const char* kGroup = "Kept markers";
		constexpr const char* kDescription =
			"The markers Workshop Plus placed and kept, in the game you have loaded. Set one to Delete and it is removed when you "
			"go back to the game; what was built there stays.";

		Providers::Client       g_client;
		Providers::Registration g_registration{ 0 };
		bool                    g_connected{ false };
		bool                    g_extends{ true };  // false once OSF Settings refused the section on Workshop Plus's page

		// The rows shown: setting key -> the marker's form ID (game thread).
		std::unordered_map<std::string, std::uint32_t> g_keys;
		std::uint64_t                                  g_shownRevision{ 0 };
		bool                                           g_active{ false };  // bMarkerList and the plugin are on
		bool                                           g_menuOpen{ false };
		bool                                           g_refresh{ true };
		std::optional<std::chrono::steady_clock::time_point> g_retryAt;
		std::uint32_t                                        g_lastFailure{ 0 };  // the last refusal logged (0: none)

		// The markers workshop mode is on that the list set to be removed on leaving (form IDs).
		std::unordered_set<std::uint32_t> g_leaving;

		// The keys set to Delete in the menu, as OSF Settings last saved them. Written by the save
		// callback (whatever thread the menu edits on), read on the game thread.
		std::mutex               g_lock;
		std::vector<std::string> g_toDelete;
		bool                     g_edited{ false };

		bool OnSave(const char*, const char* a_values, void*) noexcept
		{
			try {
				const auto members = Json::StringMembers(a_values ? a_values : "");
				if (!members) {
					return false;
				}
				std::vector<std::string> keys;
				for (const auto& [key, value] : *members) {
					if (value == MarkerSchema::kDelete) {
						keys.push_back(key);
					}
				}
				std::scoped_lock lock(g_lock);
				g_toDelete = std::move(keys);
				g_edited = true;
				return true;
			} catch (...) {
				return false;
			}
		}

		bool Deleting(const std::string& a_key)
		{
			std::scoped_lock lock(g_lock);
			return std::ranges::find(g_toDelete, a_key) != g_toDelete.end();
		}

		std::string Key(std::uint32_t a_formID) { return std::format("marker{:08X}", a_formID); }

		bool MenuOpen(const char* a_name)
		{
			auto* const ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}
			const RE::BSFixedString name{ a_name };
			return ui->IsMenuOpen(name);
		}

		void Unregister()
		{
			if (g_registration) {
				if (const auto status = g_client.Unregister(g_registration); status != Status::Ok) {
					REX::WARN("Kept markers list: OSF Settings did not withdraw it (status {})", std::to_underlying(status));
				}
				g_registration = 0;
			}
			g_keys.clear();
		}

		std::string When(std::int64_t a_unix)
		{
			if (a_unix <= 0) {
				return {};
			}
			const auto time = static_cast<std::time_t>(a_unix);
			std::tm    local{};
			if (localtime_s(&local, &time) != 0) {
				return {};
			}
			return std::format("{:04}-{:02}-{:02} at {:02}:{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
				local.tm_min);
		}

		std::string Meters(float a_meters)
		{
			return a_meters < 1000.0F ? std::format("{:.0f} m", a_meters) : std::format("{:.1f} km", a_meters / 1000.0F);
		}

		std::string Capitalized(std::string_view a_text)
		{
			std::string text(a_text);
			if (!text.empty() && text.front() >= 'a' && text.front() <= 'z') {
				text.front() = static_cast<char>(text.front() - 'a' + 'A');
			}
			return text;
		}

		struct Entry
		{
			Markers::Live        live;
			std::optional<float> distance;  // from the player, when in the same cell or worldspace
		};

		std::string Hint(const Entry& a_entry, bool a_inUse)
		{
			const auto& marker = *a_entry.live.marker;
			auto        hint = Capitalized(Markers::KindName(marker));
			hint += marker.place.empty() ? " placed" : " placed in " + marker.place;
			if (const auto when = When(marker.placed); !when.empty()) {
				hint += " on " + when;
			}
			hint += Engine::InInterior(a_entry.live.ref) ? ", inside" : ", outside";
			hint += a_entry.distance ? ", " + Meters(*a_entry.distance) + " from you." : ".";
			if (marker.beacon) {
				hint += " It is the outpost itself.";
			}
			if (marker.refused) {
				hint += std::format(" The game refuses outposts here ({}).", Scanner::RefusalReason(marker.refused));
			}
			hint += a_inUse ? " Workshop mode is on it: Delete removes it when you leave workshop mode." :
			                  " Delete removes it when you go back to the game, as leaving workshop mode does: what was built there stays. "
			                  "Until then, Keep cancels.";
			hint += std::format(" Form ID {:08X}.", marker.formID);
			return hint;
		}

		void Refresh()
		{
			g_refresh = false;
			g_shownRevision = Markers::Revision();

			std::vector<Entry> entries;
			{
				auto* const player = Engine::GetPlayer();
				const void* here = player ? Engine::Space(player) : nullptr;
				const auto  at = player ? Engine::Position(player) : Engine::Vec3{};
				for (const auto& live : Markers::Kept()) {
					Entry entry{ live, std::nullopt };
					if (here && Engine::Space(live.ref) == here) {
						entry.distance = Engine::Distance(at, Engine::Position(live.ref));
					}
					entries.push_back(entry);
				}
			}
			if (entries.empty()) {
				if (g_registration) {
					REX::INFO("Kept markers list: none in this game; section withdrawn");
				}
				Unregister();
				return;
			}
			// Where you are first, nearest first; then the rest, newest first.
			std::ranges::stable_sort(entries, [](const Entry& a, const Entry& b) {
				if (a.distance.has_value() != b.distance.has_value()) {
					return a.distance.has_value();
				}
				if (a.distance) {
					return *a.distance < *b.distance;
				}
				return a.live.marker->placed > b.live.marker->placed;
			});

			std::vector<MarkerSchema::Row>                 rows;
			std::unordered_map<std::string, std::uint32_t> keys;
			std::unordered_map<std::string, int>           labels;
			for (const auto& entry : entries) {
				const auto& marker = *entry.live.marker;
				auto        label = (marker.place.empty() ? std::string("Unnamed place") : marker.place) + " - " +
				             std::string(Markers::KindName(marker));
				if (entry.distance) {
					label += " (" + Meters(*entry.distance) + ")";
				}
				if (const auto n = ++labels[label]; n > 1) {
					label += std::format(" #{}", n);
				}
				MarkerSchema::Row row;
				row.key = Key(marker.formID);
				row.label = std::move(label);
				row.hint = Hint(entry, Scanner::InUse(marker));
				row.deleting = Deleting(row.key);
				keys.emplace(row.key, marker.formID);
				rows.push_back(std::move(row));
			}

			const auto values = MarkerSchema::Values(rows);
			auto       schema = MarkerSchema::Build(kTitle, kDescription, g_extends ? OSF::kModID : "", kGroup, rows);
			auto       status = g_client.Register(kListModID, schema.c_str(), values.c_str(), &OnSave, nullptr, &g_registration);
			if (status == Status::InvalidValue && g_extends) {
				// An OSF Settings that doesn't take "extends": a page of its own instead.
				REX::INFO("Kept markers list: OSF Settings refused it on Workshop Plus's page; using a page of its own");
				g_extends = false;
				schema = MarkerSchema::Build(kTitle, kDescription, "", kGroup, rows);
				status = g_client.Register(kListModID, schema.c_str(), values.c_str(), &OnSave, nullptr, &g_registration);
			}
			if (status != Status::Ok) {
				if (status == Status::NotReady) {
					// OSF Settings is still starting: again in a moment.
					g_retryAt = std::chrono::steady_clock::now() + std::chrono::seconds(5);
				} else if (std::exchange(g_lastFailure, std::to_underlying(status)) != std::to_underlying(status)) {
					// Logged once; tried again when the menu opens or the markers change.
					REX::WARN("Kept markers list: OSF Settings did not take it (status {})", std::to_underlying(status));
				}
				return;
			}
			g_lastFailure = 0;
			g_keys = std::move(keys);
			if (Settings::Get().debugLog) {
				REX::INFO("Kept markers list: {} marker(s) shown", rows.size());
			}
		}

		// Back in the game after an edit in the list: removes the markers set to Delete (the one workshop
		// mode is on: when it ends).
		void ApplyDeletions()
		{
			std::vector<std::string> keys;
			{
				std::scoped_lock lock(g_lock);
				if (!std::exchange(g_edited, false)) {
					return;
				}
				keys = g_toDelete;
			}
			std::size_t removed = 0;
			for (const auto& live : Markers::Kept()) {
				auto&      marker = *live.marker;
				const auto key = Key(marker.formID);
				if (!g_keys.contains(key)) {
					continue;  // not shown (yet): not the player's choice
				}
				const bool wanted = std::ranges::find(keys, key) != keys.end();
				if (Scanner::InUse(marker)) {
					if (wanted) {
						Scanner::RemoveOnLeaving(marker);
						g_leaving.insert(marker.formID);
					} else if (g_leaving.erase(marker.formID)) {
						marker.keep.reset();  // set back to Keep: stays, as a kept marker does
						REX::INFO("Workshop {:08X}: kept on leaving again (OSF Settings' list)", marker.formID);
					}
					continue;
				}
				if (!wanted) {
					continue;
				}
				Engine::Remove(live.ref);
				REX::INFO("Removed workshop {:08X} ({}, {}): deleted in OSF Settings' list", marker.formID, Markers::KindName(marker),
					marker.place.empty() ? "unnamed place" : marker.place);
				Markers::Forget(marker);
				++removed;
				std::scoped_lock lock(g_lock);
				std::erase(g_toDelete, key);
			}
			if (removed) {
				g_refresh = true;
			}
		}
	}

	void Connect()
	{
		if (!g_client.Init()) {
			REX::INFO("OSF Settings' providers service not found; no list of kept markers");
			return;
		}
		g_connected = true;
		REX::INFO("OSF Settings' providers service found (ABI {:#010x}); kept markers are listed there", g_client.Version());
	}

	void Update()
	{
		if (!g_connected) {
			return;
		}
		const auto& s = Settings::Get();
		const bool  active = s.enabled && s.markerList;
		if (active != g_active) {
			g_active = active;
			if (!active) {
				Unregister();
				REX::INFO("Kept markers list: off");
				return;
			}
			g_refresh = true;
		}
		if (!active) {
			return;
		}
		const bool open = MenuOpen("OSFSettingsMenu");
		if (open != g_menuOpen) {
			g_menuOpen = open;
			// Opening: current distances.
			g_refresh = true;
			g_retryAt.reset();
		}
		// Removing references waits until the game runs again: the settings menu usually opens from the
		// pause menu. (Nothing to do unless the list was edited.)
		if (!open && !MenuOpen("PauseMenu")) {
			ApplyDeletions();
		}
		if (g_retryAt) {
			if (std::chrono::steady_clock::now() < *g_retryAt) {
				return;
			}
			g_retryAt.reset();
			g_refresh = true;
		}
		if (g_refresh || Markers::Revision() != g_shownRevision) {
			Refresh();
		}
	}
}
