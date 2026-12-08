#include "Scanner.h"

#include "Engine.h"
#include "GameIDs.h"
#include "Markers.h"
#include "Settings.h"

namespace WSA::Scanner
{
	namespace
	{
		using Lookup = bool (*)(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle);

		Lookup g_lookup{ nullptr };

		// The workshop the plugin placed last, with one reference count on it while it may be in use.
		Engine::RefPtr g_workshop;

		// Whether the decorate key was held when the button was pressed (the game acts on the press
		// when the scanner closes).
		bool g_decorate{ false };

		// When the scanner's Decorate button was used; the outpost request it sends (within a moment) is
		// for decorating.
		std::optional<std::chrono::steady_clock::time_point> g_decorateRequested;

		bool TakeRequest()
		{
			const auto at = std::exchange(g_decorateRequested, std::nullopt);
			return at && std::chrono::steady_clock::now() - *at < std::chrono::seconds(2);
		}

		using Marker = Markers::Marker;

		// Whether a marker stays when workshop mode ends on it: the player's choice (the marker button, or
		// Delete in the kept markers menu); else one kept before stays; else iRemoveMarkers (0 none removed,
		// 1 decoration markers, 2 all).
		bool Keeps(const Marker& a_marker)
		{
			if (a_marker.keep) {
				return *a_marker.keep;
			}
			if (a_marker.recorded) {
				return true;
			}
			const auto mode = std::min<std::uint32_t>(Settings::Get().removeMarkers, 2);
			return mode == 0 || (mode == 1 && a_marker.beacon);
		}
	}

	// The game's reason for a refusal status, in short (the scanner's own messages are longer).
	std::string_view RefusalReason(std::uint8_t a_status)
	{
		switch (a_status) {
		case 1:
			return "restricted area";
		case 2:
			return "skill required";
		case 3:
			return "outpost limit reached";
		case 4:
			return "location not allowed";
		case GameID::kStatusInVehicle:
			return "in a vehicle";
		default:
			return "unknown reason";
		}
	}

	namespace
	{
		// The warning for keeping a marker where the game refused an outpost: the reason, and for a
		// beacon refused for its place (restricted area, location), the landing zone.
		std::string RefusalWarning(const Marker& a_marker)
		{
			const auto& s = Settings::Get();
			auto        text = s.refusalWarningText;
			if (const auto at = text.find("{}"); at != std::string::npos) {
				text.replace(at, 2, RefusalReason(a_marker.refused));
			}
			if (a_marker.beacon && (a_marker.refused == 1 || a_marker.refused == 4) && !s.landingZoneWarning.empty()) {
				if (!text.empty()) {
					text += ' ';
				}
				text += s.landingZoneWarning;
			}
			return text;
		}

		void Show(const std::string& a_text)
		{
			if (!a_text.empty()) {
				Engine::Notify(a_text.c_str());
			}
		}

		bool IsPluginWorkshop(RE::TESObjectREFR* a_ref);

		// Autosave when workshop mode starts (iAutosaveOnWorkshop): the workshop of the last frame, and
		// until when to keep asking if the game doesn't allow a save right then.
		std::uint32_t                                        g_lastWorkshop{ 0 };
		std::optional<std::chrono::steady_clock::time_point> g_autosaveUntil;

		void Autosave(RE::TESObjectREFR* a_current, std::uint32_t a_currentID)
		{
			const auto mode = Settings::Get().autosaveOnWorkshop;
			if (a_currentID != g_lastWorkshop) {
				g_lastWorkshop = a_currentID;
				const bool wanted = a_current && (mode >= 2 || (mode == 1 && IsPluginWorkshop(a_current)));
				g_autosaveUntil.reset();
				if (wanted) {
					g_autosaveUntil = std::chrono::steady_clock::now() + std::chrono::seconds(5);
				}
			}
			if (!g_autosaveUntil) {
				return;
			}
			if (Engine::RequestAutosave()) {
				g_autosaveUntil.reset();
				REX::INFO("Autosave requested: workshop mode on {:08X}", a_currentID);
			} else if (std::chrono::steady_clock::now() > *g_autosaveUntil) {
				g_autosaveUntil.reset();
				REX::INFO("No autosave: the game didn't allow saving after workshop mode started on {:08X}", a_currentID);
			}
		}

		// The outpost button as the scanner last asked about it.
		Scanner::OutpostButtonState g_button;

		// The plugin's workshop in use in workshop mode, removed when workshop mode ends on it (unless
		// it stays), and its entry in Markers.
		std::uint32_t g_inUse{ 0 };
		Marker*       g_inUseMarker{ nullptr };

		bool Debug() { return Settings::Get().debugLog; }

		// The game would show a refusal (no workshop here, no outpost allowed). The plugin opens its
		// workshop instead when asked to (the decorate key), or always when no key is set; never in a
		// vehicle.
		bool TakeOverRefusal(bool a_result, const std::uint8_t* a_status, bool a_decorate)
		{
			const auto& s = Settings::Get();
			return !a_result && s.enabled && (a_decorate || s.decorateKey == 0) &&
			       (!a_status || *a_status != GameID::kStatusInVehicle);
		}

		RE::TESForm* Template();

		// One of the workshops the plugin placed: a created reference of the template, outside a ship
		// (ships' own decoration workshops use the same activator). Not recognised when the template is
		// the outpost beacon, whose created references are real outposts.
		// A created reference of the template (the ship decoration marker): the plugin's markers, but
		// also every ship's own decoration workshop.
		bool IsTemplateMarker(RE::TESObjectREFR* a_ref)
		{
			auto* const base = Template();
			return a_ref && base && Engine::FormID(base) != GameID::kOutpostBeaconActivator && Engine::FormID(a_ref) >= 0xFF000000 &&
			       Engine::BaseObject(a_ref) == base;
		}

		// A workshop the plugin placed: in this game session, or kept in an earlier one (Markers.txt), the
		// same form ID, base and place. Only these are ever removed: a ship's own decoration workshop has
		// the same base, and the game's ship test (119881) doesn't always see a ship's interior.
		bool IsPluginWorkshop(RE::TESObjectREFR* a_ref)
		{
			return Markers::Find(a_ref) != nullptr;
		}

		// Whether the game would let the player place an outpost here, leaving workshops aside.
		bool OutpostMayGoHere(bool a_flag)
		{
			static REL::Relocation<std::uint8_t (*)(bool)> outpostStatus{ GameID::OutpostStatus };
			return outpostStatus(a_flag) == 0;
		}

		// The game's lookup, except that a removed marker (deleted or disabled) counts as none: an outpost where
		// one may go, else the outpost test's refusal. (The game keeps the removed workshop in its list.)
		// A beacon the plugin placed and removed in this session counts too.
		bool LiveLookup(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle)
		{
			const bool result = g_lookup(a_workshop, a_flag, a_status, a_handle);
			if (!result || !a_workshop || !*a_workshop || !(IsTemplateMarker(*a_workshop) || IsPluginWorkshop(*a_workshop)) ||
				!(Engine::IsDeleted(*a_workshop) || Engine::IsDisabled(*a_workshop))) {
				return result;
			}
			*a_workshop = nullptr;
			static REL::Relocation<std::uint8_t (*)(bool)> outpostStatus{ GameID::OutpostStatus };
			const auto status = outpostStatus(a_flag);
			if (a_status) {
				*a_status = status;
			}
			return status == 0;
		}

		RE::TESForm* Template()
		{
			auto* form = Engine::LookupForm(Settings::Get().workshopTemplate);
			if (!form || Engine::FormType(form) != GameID::kFormTypeActivator) {
				return nullptr;
			}
			return form;
		}

		// A new workshop at the player, left there afterwards (the game finds it the next time you're in
		// its area). a_refused: the game's refusal status here (0 where it allowed an outpost). Null if it
		// can't be made.
		RE::TESObjectREFR* ProvideWorkshop(std::uint8_t a_refused)
		{
			auto* const player = Engine::GetPlayer();
			if (!player || !Engine::ParentCell(player)) {
				return nullptr;
			}
			auto* const base = Template();
			if (!base) {
				REX::ERROR("iWorkshopTemplate {:08X} is not an activator; can't open a workshop here", Settings::Get().workshopTemplate);
				return nullptr;
			}

			const auto handle = Engine::PlaceAt(base, player);
			auto       ref = Engine::FromHandle(handle);
			if (!ref) {
				REX::ERROR("Could not create a workshop from {:08X}", Engine::FormID(base));
				return nullptr;
			}
			if (!Engine::HasWorkshopKeyword(ref.get())) {
				REX::ERROR("The workshop {:08X} (from {:08X}) has no Workshop keyword; the game won't open it",
					Engine::FormID(ref.get()), Engine::FormID(base));
				return nullptr;
			}
			const auto p = Engine::Position(ref.get());
			const auto& marker = Markers::Add(ref.get(), Engine::FormID(base) == GameID::kOutpostBeaconActivator, a_refused,
				Engine::LocationName(player));
			REX::INFO("Placed a workshop {:08X} (from {:08X}) at the player ({:.1f}, {:.1f}, {:.1f}), {}, in {}; {}; {} on leaving",
				Engine::FormID(ref.get()), Engine::FormID(base), p.x, p.y, p.z,
				Engine::IsInterior(Engine::ParentCell(ref.get())) ? "interior" : "exterior",
				marker.place.empty() ? "an unnamed location" : marker.place,
				a_refused ? std::format("the game refused an outpost here (status {}, {})", a_refused, RefusalReason(a_refused)) :
							std::string("an outpost may go here"),
				Keeps(marker) ? "kept" : "removed");
			g_workshop = std::move(ref);
			return g_workshop.get();
		}

		// A workshop already in the interior cell the player is in, for when the game's lookup found none:
		// Decorate opens it rather than placing a marker of the plugin's next to it. Reported in the Lodge
		// (0.19.0), which has a decorator (one added by a mod) the game's lookup doesn't return. A whole
		// interior is a workshop's buildable area (unless the workshop has linked collision primitives), so
		// workshop mode opens on it from anywhere in the cell. In order:
		//   1. one placed by the game or a mod (form ID from a plugin file), nearest first: the place's own;
		//   2. the plugin's marker there (kept, or placed earlier in this session and still there);
		//   3. any other made in play (a created reference: a marker left by a version before 0.18.0).
		// Never one in a ship: there, the game's lookup gives the ship's workshop, or the plugin places its
		// own as before. Outside, a workshop's area is a radius, and the game's lookup finds those in range.
		struct Here
		{
			RE::TESObjectREFR* ref{ nullptr };
			const char*        what{ "" };
		};

		std::optional<Here> WorkshopHere()
		{
			auto* const player = Engine::GetPlayer();
			auto* const cell = player ? Engine::ParentCell(player) : nullptr;
			if (!cell || !Engine::IsInterior(cell)) {
				return std::nullopt;
			}
			const auto at = Engine::Position(player);
			RE::TESObjectREFR* placed = nullptr;
			RE::TESObjectREFR* created = nullptr;
			float              placedDistance = 0.0F;
			float              createdDistance = 0.0F;
			for (auto* const ref : Engine::WorkshopsInCell(cell)) {
				if (Markers::Find(ref) || Engine::InShip(ref)) {
					continue;
				}
				const float distance = Engine::Distance(at, Engine::Position(ref));
				if (Engine::FormID(ref) < 0xFF000000) {
					if (!placed || distance < placedDistance) {
						placed = ref;
						placedDistance = distance;
					}
				} else if (!created || distance < createdDistance) {
					created = ref;
					createdDistance = distance;
				}
			}
			if (placed) {
				return Here{ placed, "the place's own workshop" };
			}
			if (const auto kept = Markers::InCell(cell); kept && Engine::HasWorkshopKeyword(kept->ref)) {
				return Here{ kept->ref, "the plugin's marker" };
			}
			if (created) {
				return Here{ created, "a workshop made in play" };
			}
			return std::nullopt;
		}

		// ---- The five call sites ------------------------------------------------------------------

		// The scanner UI asking whether to offer the button: offered wherever the plugin could open its
		// workshop (pressed without the decorate key, it still shows the game's refusal).
		bool Availability(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle)
		{
			const bool result = LiveLookup(a_workshop, a_flag, a_status, a_handle);
			g_button.decorates = result && a_workshop && *a_workshop;
			g_button.enabled = result || TakeOverRefusal(result, a_status, true);
			if (!TakeOverRefusal(result, a_status, true)) {
				return result;
			}
			if (a_status) {
				*a_status = 0;
			}
			return true;
		}

		// The button was pressed: note the decorate key, and where the game refuses but the plugin takes
		// over, let the request through (the workshop is made when the scanner closes).
		bool ButtonPressed(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle)
		{
			const bool result = LiveLookup(a_workshop, a_flag, a_status, a_handle);
			const bool requested = TakeRequest();
			g_decorate = requested || Engine::KeyHeld(Settings::Get().decorateKey);
			if (Debug()) {
				REX::INFO("Outpost button{}: game {} (status {}, workshop {:08X})",
					requested ? " (Decorate button)" : g_decorate ? " with the decorate key" : "",
					result ? "allows" : "refuses", a_status ? *a_status : 0xFF, a_workshop && *a_workshop ? Engine::FormID(*a_workshop) : 0);
			}
			if (!TakeOverRefusal(result, a_status, g_decorate)) {
				return result;
			}
			if (a_status) {
				*a_status = 0;
			}
			if (a_workshop) {
				*a_workshop = nullptr;
			}
			return true;
		}

		// The scanner closed with the request: an outpost where one may go (unless decorating), the
		// workshop there, or a new workshop from the plugin.
		bool ScannerClosed(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle)
		{
			const bool result = LiveLookup(a_workshop, a_flag, a_status, a_handle);
			const bool decorate = std::exchange(g_decorate, false);
			const bool found = result && a_workshop && *a_workshop;
			if (found) {
				// A workshop the plugin placed doesn't take the place of a new outpost.
				// (Any marker of the template counts here: if it is a ship's, no outpost may go there anyway.)
				if (!decorate && Settings::Get().enabled && IsTemplateMarker(*a_workshop) && OutpostMayGoHere(a_flag)) {
					REX::INFO("Scanner: an outpost may go here; outpost placement instead of the plugin's workshop {:08X}",
						Engine::FormID(*a_workshop));
					*a_workshop = nullptr;
					if (a_status) {
						*a_status = 0;
					}
					return true;
				}
				REX::INFO("Scanner: the game opens its own workshop {:08X}", Engine::FormID(*a_workshop));
				return result;
			}
			if (result) {
				// No workshop, but an outpost beacon may be placed here.
				if (!decorate || !Settings::Get().enabled) {
					REX::INFO("Scanner: outpost placement (the game's)");
					return result;
				}
			} else if (!TakeOverRefusal(result, a_status, decorate)) {
				REX::INFO("Scanner: the game refuses (status {})", a_status ? *a_status : 0xFF);
				return result;
			}
			if (!a_workshop) {
				return result;
			}
			if (const auto here = WorkshopHere()) {
				// One workshop per place: the one already in this interior.
				auto* const base = Engine::BaseObject(here->ref);
				REX::INFO("Scanner: no workshop from the game's lookup ({}); opening {} already in this cell, {:08X} (base {:08X})",
					result ? "an outpost may go here" : std::format("the game refuses, status {}", a_status ? *a_status : 0xFF), here->what,
					Engine::FormID(here->ref), base ? Engine::FormID(base) : 0);
				*a_workshop = here->ref;
				if (a_status) {
					*a_status = 0;
				}
				return true;
			}
			auto* const workshop = ProvideWorkshop(result || !a_status ? 0 : *a_status);
			if (!workshop) {
				return result;
			}
			*a_workshop = workshop;
			if (a_status) {
				*a_status = 0;
			}
			return true;
		}

		bool Patch(const GameID::CallSite& a_site, std::uintptr_t a_target, bool a_write, Lookup a_hook)
		{
			const auto  address = a_site.function.address() + a_site.offset;
			const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
			std::int32_t rel = 0;
			std::memcpy(&rel, bytes + 1, sizeof(rel));
			if (bytes[0] != 0xE8 || address + 5 + rel != a_target) {
				REX::ERROR("The {} call (ID {} + {:#X}) is not the expected call to the scanner's workshop lookup",
					a_site.name, a_site.function.id(), a_site.offset);
				return false;
			}
			if (a_write) {
				REL::GetTrampoline().write_call<5>(address, a_hook);
			}
			return true;
		}
	}

	bool Install()
	{
		struct Site
		{
			const GameID::CallSite& site;
			Lookup                  hook;
		};
		const Site sites[]{
			{ GameID::kAvailabilityA, &Availability },
			{ GameID::kAvailabilityB, &Availability },
			{ GameID::kAvailabilityC, &Availability },
			{ GameID::kButtonPressed, &ButtonPressed },
			{ GameID::kScannerClosed, &ScannerClosed },
		};

		const auto target = GameID::ScannerWorkshopLookup.address();
		for (const auto& s : sites) {
			if (!Patch(s.site, target, false, s.hook)) {
				return false;
			}
		}
		g_lookup = reinterpret_cast<Lookup>(target);
		for (const auto& s : sites) {
			Patch(s.site, target, true, s.hook);
		}
		REX::INFO("Scanner hooks installed (5 calls)");
		return true;
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled) {
			return;
		}
		auto* const current = Engine::WorkshopInUse();
		const auto  currentID = current ? Engine::FormID(current) : 0;
		Autosave(current, currentID);
		if (g_inUse && g_inUse != currentID) {
			// Workshop mode ended (or moved to another workshop): the plugin's workshop goes, unless it
			// stays (iRemoveMarkers, or the player's choice). One that stays is remembered (Markers.txt).
			auto* const form = Engine::LookupForm(g_inUse);
			auto* const workshop = form && Engine::FormType(form) == GameID::FormType::Reference ? reinterpret_cast<RE::TESObjectREFR*>(form) : nullptr;
			if (g_inUseMarker && Keeps(*g_inUseMarker)) {
				REX::INFO("Kept workshop {:08X}: workshop mode ended", g_inUse);
				Markers::Keep(*g_inUseMarker, workshop && !Engine::IsDeleted(workshop) ? workshop : nullptr);
			} else {
				if (workshop && !Engine::IsDeleted(workshop)) {
					Engine::Remove(workshop);
					REX::INFO("Removed workshop {:08X}: workshop mode ended", g_inUse);
				}
				if (g_inUseMarker) {
					Markers::Forget(*g_inUseMarker);
				}
			}
			if (g_workshop && Engine::FormID(g_workshop.get()) == g_inUse) {
				g_workshop = {};
			}
			g_inUse = 0;
			g_inUseMarker = nullptr;
		}
		if (!g_inUse && current) {
			if (auto* const marker = Markers::Find(current)) {
				g_inUse = currentID;
				g_inUseMarker = marker;
				const bool keeps = Keeps(*marker);
				if (Debug()) {
					REX::INFO("Workshop mode on the plugin's workshop {:08X} ({}{} on leaving)", currentID,
						marker->recorded ? "kept in an earlier session; " : "", keeps ? "kept" : "removed");
				}
				// The first time on a marker that stays where the game refused an outpost: say why it did.
				if (!std::exchange(marker->announced, true) && keeps && marker->refused && s.refusalWarning) {
					Show(RefusalWarning(*marker));
				}
			}
		}
	}

	std::optional<bool> MarkerKept()
	{
		if (!g_inUse || !g_inUseMarker) {
			return std::nullopt;
		}
		return Keeps(*g_inUseMarker);
	}

	void ToggleKeep()
	{
		if (!g_inUse || !g_inUseMarker) {
			return;
		}
		auto&      marker = *g_inUseMarker;
		const bool keep = !Keeps(marker);
		marker.keep = keep;
		REX::INFO("Workshop {:08X}: {} on leaving (the player's choice)", g_inUse, keep ? "kept" : "removed");
		const auto& s = Settings::Get();
		if (!keep) {
			Show(s.markerRemovedMessage);
		} else if (marker.refused && s.refusalWarning) {
			Show(RefusalWarning(marker));
		} else {
			Show(s.markerKeptMessage);
		}
	}

	void RemoveOnLeaving(Markers::Marker& a_marker)
	{
		a_marker.keep = false;
		if (&a_marker == g_inUseMarker) {
			REX::INFO("Workshop {:08X}: removed on leaving (deleted in the kept markers menu)", g_inUse);
		}
	}

	bool InUse(const Markers::Marker& a_marker) { return g_inUse && &a_marker == g_inUseMarker; }

	bool IsShipWorkshop(RE::TESObjectREFR* a_workshop)
	{
		return a_workshop && (Engine::InShip(a_workshop) || (IsTemplateMarker(a_workshop) && !IsPluginWorkshop(a_workshop)));
	}

	bool IsPlacedWorkshop(RE::TESObjectREFR* a_workshop) { return IsPluginWorkshop(a_workshop); }

	void RequestDecorate() { g_decorateRequested = std::chrono::steady_clock::now(); }

	void CancelRequest() { g_decorateRequested.reset(); }

	OutpostButtonState OutpostButton() { return g_button; }

	void CheckTemplate()
	{
		const auto id = Settings::Get().workshopTemplate;
		auto* const form = Engine::LookupForm(id);
		if (!form) {
			REX::ERROR("iWorkshopTemplate {:08X}: no such form", id);
		} else if (Engine::FormType(form) != GameID::kFormTypeActivator) {
			REX::ERROR("iWorkshopTemplate {:08X}: form type {:#X}, not an activator", id, Engine::FormType(form));
		} else {
			REX::INFO("Workshop template: {:08X}", id);
		}
	}
}
