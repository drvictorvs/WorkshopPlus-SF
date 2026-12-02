#include "DoorHold.h"

#include "GameIDs.h"
#include "Selection.h"
#include "Settings.h"

namespace WSA::DoorHold
{
	namespace
	{
		using Value = RE::Scaleform::GFx::Value;
		using Advance = void (*)(void* a_ui, void* a_arg2, void* a_arg3);

		Advance g_advance{ nullptr };

		// The workshop menu movie the hold part was last set for, and whether it is on. A new movie
		// (the menu reopened) starts without it.
		const void* g_movie{ nullptr };
		bool        g_holdOn{ false };
		bool        g_loggedMissing{ false };

		// Paths in the workshop menu movie (WorkshopMenu is the root timeline's Menu_mc, in the
		// game's file and in StarUI's).
		constexpr auto kMenu = "root.Menu_mc";
		constexpr auto kEditButtonData = "root.Menu_mc.EditButtonData";
		constexpr auto kHoldScaler = "root.Menu_mc.EditButton.HoldAnimScaler";
		constexpr std::int32_t kHoldEventIndex = 1;  // ReleaseHoldComboButtonData.HOLD_EVENT_INDEX

		bool Debug() { return Settings::Get().debugLog; }

		// The native function the E button's hold event calls.
		class OpenDoorFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override { Selection::OpenAimedDoor(); }
		};

		OpenDoorFunction& Function()
		{
			// Never released: the menu may keep references to it.
			static auto* function = new OpenDoorFunction();
			return *function;
		}

		// Turns the E button's hold part on (label, enabled, our function) or off, and has the menu
		// redraw its buttons. False if the menu doesn't have the expected objects.
		bool SetHold(RE::Scaleform::GFx::ASMovieRootBase* a_root, bool a_on)
		{
			Value data;
			if (!a_root->GetVariable(&data, kEditButtonData) || !data.IsObject()) {
				return false;
			}
			Value events;
			if (!data.GetMember("UserEvents", &events) || !events.IsObject()) {
				return false;
			}
			Value       held;
			const Value index(kHoldEventIndex);
			if (!events.Invoke("GetUserEventByIndex", &held, &index, 1) || !held.IsObject()) {
				return false;
			}

			if (a_on) {
				Value function;
				a_root->CreateFunction(&function, &Function(), nullptr);
				held.SetMember("funcCallback", function);
				held.SetMember("bEnabled", Value(true));
				data.SetMember("sHoldText", Value(Settings::Get().openDoorLabel.c_str()));
			} else {
				held.SetMember("funcCallback", Value(nullptr));
				held.SetMember("bEnabled", Value(false));
				data.SetMember("sHoldText", Value(""));
			}

			Value menu;
			if (a_root->GetVariable(&menu, kMenu) && menu.IsObject()) {
				menu.Invoke("UpdateMainButtons");
			}
			return true;
		}

		// While the hold animation runs, give it the configured duration (the menu creates it with
		// 0.3 s when the hold starts).
		void SetHoldTime(RE::Scaleform::GFx::ASMovieRootBase* a_root)
		{
			Value scaler;
			if (!a_root->GetVariable(&scaler, kHoldScaler) || !scaler.IsObject()) {
				return;
			}
			const double wanted = Settings::Get().openDoorHoldTime;
			Value        current;
			if (scaler.GetMember("HoldTime", &current) && current.IsNumber() && current.GetNumber() == wanted) {
				return;
			}
			scaler.SetMember("HoldTime", Value(wanted));
		}

		void Update()
		{
			const auto& s = Settings::Get();
			if (!s.enabled || !s.holdToOpenDoor || !s.selectDoors || !s.selectAnyObject) {
				return;
			}
			auto* const ui = RE::UI::GetSingleton();
			if (!ui) {
				return;
			}
			static const RE::BSFixedString name{ "WorkshopMenu" };
			if (!ui->IsMenuOpen(name)) {
				g_movie = nullptr;
				g_holdOn = false;
				return;
			}
			const auto movie = ui->GetMenuMovie(name);
			if (!movie || !movie->asMovieRoot) {
				return;
			}
			auto* const root = movie->asMovieRoot.get();
			if (g_movie != movie.get()) {
				g_movie = movie.get();
				g_holdOn = false;
			}

			const bool want = Selection::AimedAtMovableDoor();
			if (want != g_holdOn) {
				if (!SetHold(root, want)) {
					if (!g_loggedMissing) {
						g_loggedMissing = true;
						REX::WARN("The workshop menu has no {} with a hold event; hold to open is off", kEditButtonData);
					}
					return;
				}
				g_holdOn = want;
				if (Debug()) {
					REX::INFO("Hold to open {}", want ? "on" : "off");
				}
			}
			if (g_holdOn) {
				SetHoldTime(root);
			}
		}

		void AdvanceMenus(void* a_ui, void* a_arg2, void* a_arg3)
		{
			g_advance(a_ui, a_arg2, a_arg3);
			Update();
		}

		bool IsCallTo(const GameID::CallSite& a_site)
		{
			const auto   address = a_site.function.address() + a_site.offset;
			const auto*  bytes = reinterpret_cast<const std::uint8_t*>(address);
			std::int32_t rel = 0;
			std::memcpy(&rel, bytes + 1, sizeof(rel));
			if (bytes[0] != 0xE8 || address + 5 + rel != GameID::AdvanceMenus.address()) {
				REX::ERROR("The {} call (ID {} + {:#X}) is not the expected call (ID {})", a_site.name, a_site.function.id(), a_site.offset,
					GameID::AdvanceMenus.id());
				return false;
			}
			return true;
		}
	}

	bool Install()
	{
		if (!IsCallTo(GameID::kAdvanceMenusA) || !IsCallTo(GameID::kAdvanceMenusB)) {
			return false;
		}
		g_advance = reinterpret_cast<Advance>(GameID::AdvanceMenus.address());
		for (const auto* site : { &GameID::kAdvanceMenusA, &GameID::kAdvanceMenusB }) {
			REL::GetTrampoline().write_call<5>(site->function.address() + site->offset, &AdvanceMenus);
		}
		REX::INFO("Door hold hooks installed");
		return true;
	}
}
