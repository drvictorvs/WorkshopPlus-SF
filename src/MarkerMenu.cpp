#include "MarkerMenu.h"

#include "Engine.h"
#include "Json.h"
#include "Markers.h"
#include "OSF.h"
#include "Scanner.h"

#include "vendor/OSFSettings.h"
#include "vendor/OSFUI.h"

#include <charconv>
#include <ctime>

namespace WSA::MarkerMenu
{
	namespace
	{
		using OSFUI::API::Request;

		// The view's folder is views/workshopplus-sf/markers: its mod is the plugin's OSF Settings mod,
		// so its launcher card goes with the plugin's page. The page's endpoint names ("markers",
		// "delete") resolve in that mod's namespace first.
		constexpr const char* kView = "workshopplus-sf/markers";
		constexpr const char* kListEndpoint = "workshopplus-sf.markers";
		constexpr const char* kDeleteEndpoint = "workshopplus-sf.delete";
		constexpr const char* kHotkeyID = "openMarkers";

		OSFUI::API::Client       g_ui;
		OSFSettings::API::Client g_settings;
		std::atomic<bool>        g_hotkey{ false };

		// Requests from the page, answered on the game thread. Request is a copyable reply token.
		enum class Kind
		{
			List,
			Delete
		};
		struct Pending
		{
			Kind        kind;
			Request     request;
			std::string id;  // Delete: the marker's form ID (hex)
		};
		std::mutex           g_lock;
		std::vector<Pending> g_pending;

		void Queue(Pending a_pending)
		{
			std::scoped_lock lock(g_lock);
			g_pending.push_back(std::move(a_pending));
		}

		// ---- OSF UI callbacks (any thread) ------------------------------------------------------

		void OnList(const Request& a_request, void*) noexcept
		{
			try {
				Queue({ Kind::List, a_request, {} });
			} catch (...) {
				a_request.Reject("internal", "Workshop Plus could not queue the request");
			}
		}

		void OnDelete(const Request& a_request, void*) noexcept
		{
			try {
				std::string id;
				if (const auto members = Json::StringMembers(a_request.payloadJson ? a_request.payloadJson : "")) {
					for (const auto& [key, value] : *members) {
						if (key == "id") {
							id = value;
						}
					}
				}
				if (id.empty()) {
					a_request.Reject("bad-request", "No marker given");
					return;
				}
				Queue({ Kind::Delete, a_request, std::move(id) });
			} catch (...) {
				a_request.Reject("internal", "Workshop Plus could not queue the request");
			}
		}

		// Each time OSF UI shows the menu: the page lists the markers again (it stays loaded while hidden).
		void OnLifecycle(const char* a_viewId, OSFUI::API::ViewLifecyclePhase a_phase, void*) noexcept
		{
			if (a_phase == OSFUI::API::ViewLifecyclePhase::kShown && a_viewId) {
				g_ui.EmitEvent(a_viewId, "opened", "{}");
			}
		}

		// Runs inline during input handling: only queue the menu to open.
		void OnHotkey(const char*, const char*, void*) noexcept
		{
			if (!g_ui || !g_ui.RequestMenu(kView, true)) {
				REX::WARN("Kept markers menu: hotkey pressed, but OSF UI couldn't open {}", kView);
			}
		}

		// ---- Answers (game thread) --------------------------------------------------------------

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
			return std::format("{:04}-{:02}-{:02} {:02}:{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
				local.tm_min);
		}

		std::string Text(std::string_view a_text) { return Json::Quote(Json::Clean(a_text, 512)); }
		const char* Bool(bool a_value) { return a_value ? "true" : "false"; }

		std::string Version()
		{
			const auto version = SFSE::GetPluginVersion();
			return std::format("{}.{}.{}", version.major(), version.minor(), version.patch());
		}

		struct Entry
		{
			Markers::Live        live;
			std::optional<float> distance;  // from the player, when in the same cell or worldspace
		};

		std::string List()
		{
			auto* const player = Engine::GetPlayer();
			const void* here = player ? Engine::Space(player) : nullptr;
			const auto  at = player ? Engine::Position(player) : Engine::Vec3{};

			std::vector<Entry> entries;
			for (const auto& live : Markers::Kept()) {
				Entry entry{ live, std::nullopt };
				if (here && Engine::Space(live.ref) == here) {
					entry.distance = Engine::Distance(at, Engine::Position(live.ref));
				}
				entries.push_back(entry);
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

			std::string json = "{\"version\":" + Json::Quote(Version()) + ",\"area\":" + Text(player ? Engine::LocationName(player) : "") +
			                   ",\"markers\":[";
			bool first = true;
			for (const auto& entry : entries) {
				const auto& marker = *entry.live.marker;
				const bool  inUse = Scanner::InUse(marker);
				if (!std::exchange(first, false)) {
					json += ',';
				}
				json += std::format(
					"{{\"id\":\"{:08X}\",\"place\":{},\"kind\":{},\"beacon\":{},\"placed\":{},\"inside\":{},\"distance\":{},"
					"\"refusal\":{},\"inUse\":{},\"leaving\":{}}}",
					marker.formID, Text(marker.place), Text(Markers::KindName(marker)), Bool(marker.beacon), Text(When(marker.placed)),
					Bool(Engine::InInterior(entry.live.ref)), entry.distance ? std::format("{:.1f}", *entry.distance) : std::string("null"),
					Text(marker.refused ? Scanner::RefusalReason(marker.refused) : std::string_view{}), Bool(inUse),
					Bool(inUse && marker.keep == false));
			}
			json += "]}";
			return json;
		}

		std::string Answer(bool a_ok, bool a_later, std::string_view a_message)
		{
			return std::format("{{\"ok\":{},\"later\":{},\"message\":{}}}", Bool(a_ok), Bool(a_later), Text(a_message));
		}

		std::string Delete(std::string_view a_id)
		{
			if (a_id.starts_with("0x") || a_id.starts_with("0X")) {
				a_id.remove_prefix(2);
			}
			std::uint32_t formID = 0;
			if (const auto [end, ec] = std::from_chars(a_id.data(), a_id.data() + a_id.size(), formID, 16);
				ec != std::errc{} || end != a_id.data() + a_id.size()) {
				return Answer(false, false, "That isn't a marker's form ID.");
			}
			for (const auto& live : Markers::Kept()) {
				auto& marker = *live.marker;
				if (marker.formID != formID) {
					continue;
				}
				const auto place = marker.place.empty() ? std::string("unnamed place") : marker.place;
				if (Scanner::InUse(marker)) {
					Scanner::RemoveOnLeaving(marker);
					return Answer(true, true, std::format("Workshop mode is on this {}: it is removed when you leave workshop mode.", Markers::KindName(marker)));
				}
				Engine::Remove(live.ref);
				REX::INFO("Removed workshop {:08X} ({}, {}): deleted in the kept markers menu", marker.formID, Markers::KindName(marker), place);
				const auto message = std::format("Deleted the {} in {}. What was built there stays.", Markers::KindName(marker), place);
				Markers::Forget(marker);
				return Answer(true, false, message);
			}
			return Answer(false, false, "That marker isn't in this game any more.");
		}
	}

	void RegisterHotkey()
	{
		if (g_hotkey.load()) {
			return;
		}
		if (!g_settings && !g_settings.Init()) {
			return;  // no OSF Settings: no hotkey (OSF UI needs it anyway)
		}
		const auto status = g_settings.RegisterHotkey(OSF::kModID, kHotkeyID, &OnHotkey, nullptr);
		if (status == OSFSettings::API::Status::Ok || status == OSFSettings::API::Status::AlreadyRegistered) {
			g_hotkey = true;
			REX::INFO("Kept markers menu: hotkey registered with OSF Settings");
		} else {
			REX::INFO("Kept markers menu: hotkey not registered yet (status {})", std::to_underlying(status));
		}
	}

	void Connect()
	{
		if (!g_ui.Init()) {
			REX::INFO("OSF UI 2.x not found; no kept markers menu");
			return;
		}
		const bool list = g_ui.RegisterRequest(kListEndpoint, &OnList, nullptr);
		const bool remove = g_ui.RegisterRequest(kDeleteEndpoint, &OnDelete, nullptr);
		const bool lifecycle = g_ui.RegisterViewLifecycle(kView, &OnLifecycle, nullptr);
		REX::INFO("Kept markers menu: OSF UI found (interface {:#x}); endpoints {} / {}, reopen events {}", g_ui.Version(), list, remove, lifecycle);
	}

	void Update()
	{
		std::vector<Pending> pending;
		{
			std::scoped_lock lock(g_lock);
			if (g_pending.empty()) {
				return;
			}
			pending.swap(g_pending);
		}
		for (const auto& item : pending) {
			try {
				const auto reply = item.kind == Kind::List ? List() : Delete(item.id);
				item.request.Reply(reply.c_str());
			} catch (const std::exception& e) {
				REX::ERROR("Kept markers menu: {}", e.what());
				item.request.Reject("internal", "Workshop Plus failed to answer; see WorkshopPlusSF.log");
			}
		}
	}
}
