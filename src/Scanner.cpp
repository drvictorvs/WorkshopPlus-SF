#include "Scanner.h"

#include "Engine.h"
#include "GameIDs.h"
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

		// The workshops the plugin placed in this game session (form IDs).
		std::unordered_set<std::uint32_t> g_placed;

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

		// The plugin's workshop in use in workshop mode, removed when workshop mode ends on it.
		std::uint32_t g_inUse{ 0 };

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

		// A workshop the plugin placed in this game session. Only these are ever removed: a ship's own
		// decoration workshop has the same base, and the game's ship test (119881) doesn't always see a
		// ship's interior.
		bool IsPluginWorkshop(RE::TESObjectREFR* a_ref)
		{
			return a_ref && g_placed.contains(Engine::FormID(a_ref));
		}

		// Whether the game would let the player place an outpost here, leaving workshops aside.
		bool OutpostMayGoHere(bool a_flag)
		{
			static REL::Relocation<std::uint8_t (*)(bool)> outpostStatus{ GameID::OutpostStatus };
			return outpostStatus(a_flag) == 0;
		}

		// The game's lookup, except that a removed marker (deleted or disabled) counts as none: an outpost where
		// one may go, else the outpost test's refusal. (The game keeps the removed workshop in its list.)
		bool LiveLookup(RE::TESObjectREFR** a_workshop, bool a_flag, std::uint8_t* a_status, std::uint32_t a_handle)
		{
			const bool result = g_lookup(a_workshop, a_flag, a_status, a_handle);
			if (!result || !a_workshop || !*a_workshop || !IsTemplateMarker(*a_workshop) ||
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
		// its area). Null if it can't be made.
		RE::TESObjectREFR* ProvideWorkshop()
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
			REX::INFO("Placed a workshop {:08X} (from {:08X}) at the player ({:.1f}, {:.1f}, {:.1f}), {}",
				Engine::FormID(ref.get()), Engine::FormID(base), p.x, p.y, p.z,
				Engine::IsInterior(Engine::ParentCell(ref.get())) ? "interior" : "exterior");
			g_placed.insert(Engine::FormID(ref.get()));
			g_workshop = std::move(ref);
			return g_workshop.get();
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
			auto* const workshop = ProvideWorkshop();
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
		if (!s.removeWorkshop) {
			return;
		}
		if (g_inUse && g_inUse != currentID) {
			// Workshop mode ended (or moved to another workshop): the plugin's workshop goes.
			auto* const workshop = reinterpret_cast<RE::TESObjectREFR*>(Engine::LookupForm(g_inUse));
			if (workshop && !Engine::IsDeleted(workshop)) {
				Engine::Remove(workshop);
				REX::INFO("Removed workshop {:08X}: workshop mode ended", g_inUse);
			}
			if (g_workshop && Engine::FormID(g_workshop.get()) == g_inUse) {
				g_workshop = {};
			}
			g_inUse = 0;
		}
		if (!g_inUse && current && IsPluginWorkshop(current)) {
			g_inUse = currentID;
			if (Debug()) {
				REX::INFO("Workshop mode on the plugin's workshop {:08X}", currentID);
			}
		}
	}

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
