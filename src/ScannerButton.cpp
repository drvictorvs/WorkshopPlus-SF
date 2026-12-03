#include "ScannerButton.h"

#include "Engine.h"
#include "MenuButton.h"
#include "Scanner.h"
#include "Settings.h"

namespace WSA::ScannerButton
{
	namespace
	{
		using Value = RE::Scaleform::GFx::Value;

		// The scanner menu (MonocleMenu, the root timeline's Menu_mc). Its bar is public; the outpost
		// button is the bar's second button (after the A button), with the PlaceBeacon control.
		constexpr auto         kMenuName = "MonocleMenu";
		constexpr auto         kMenu = "root.Menu_mc";
		constexpr std::int32_t kOutpostIndex = 1;
		constexpr auto         kOutpostEvent = "PlaceBeacon";

		// The button's own control, which no key sends: a button acts on its control even while hidden,
		// so it must not share one with the game's buttons. The plugin watches its key itself and writes
		// the key's name into the button's key cap.
		MenuButton::Button g_button{ kMenuName, "root.Menu_mc.ButtonBar_mc", "WorkshopPlus_Decorate" };

		bool Debug() { return Settings::Get().debugLog; }

		std::string KeyText()
		{
			const auto key = Settings::Get().decorateButtonKey;
			return key ? Engine::KeyName(key) : std::string{};
		}

		// Whether the Decorate key went down since the last frame.
		bool g_keyWasDown{ true };

		bool KeyPressed()
		{
			const auto key = Settings::Get().decorateButtonKey;
			const bool down = key && Engine::KeyHeld(key);
			const bool pressed = down && !g_keyWasDown;
			g_keyWasDown = down;
			return pressed;
		}

		// Marks the request as decorating, then presses the outpost button through the menu's public
		// ProcessUserEvent (a release, as buttons act on).
		void Decorate()
		{
			auto* const root = g_button.Movie();
			if (!root) {
				return;
			}
			{
				Value menu;
				if (!root->GetVariable(&menu, kMenu) || !menu.IsObject()) {
					return;
				}
				if (Debug()) {
					REX::INFO("Scanner Decorate button");
				}
				Scanner::RequestDecorate();
				const Value args[]{ Value(kOutpostEvent), Value(false) };
				Value       handled;
				menu.Invoke("ProcessUserEvent", &handled, args, 2);
				if (!handled.IsBoolean() || !handled.GetBoolean()) {
					Scanner::CancelRequest();
					if (Debug()) {
						REX::INFO("Scanner Decorate button: the outpost button didn't take the request");
					}
				}
			}
		}

		// Clicked.
		class DecorateFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override { Decorate(); }
		};

		DecorateFunction* Function()
		{
			// Never released: the menu keeps references to it.
			static auto* function = new DecorateFunction();
			return function;
		}
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled || !s.decorateButton) {
			// Switched off in play (OSF Settings): hide the button already on the bar.
			if (g_button.Made()) {
				if (auto* const root = g_button.Movie()) {
					g_button.Set(root, false, false);
				}
			}
			g_keyWasDown = true;  // a key held when it's switched on doesn't count
			return;
		}
		auto* const root = g_button.Movie();
		if (!root) {
			g_keyWasDown = true;  // a key held while the scanner opens doesn't count
			return;
		}
		if (!g_button.Ensure(root, Engine::Translate(s.decorateLabel), Function())) {
			return;
		}
		Value outpost;
		const bool outpostShown = g_button.Other(root, kOutpostIndex, &outpost) && MenuButton::Button::Shown(outpost);
		const auto state = Scanner::OutpostButton();
		const bool shown = outpostShown && !state.decorates;
		g_button.Set(root, shown, shown && state.enabled);
		g_button.SetKey(root, KeyText());
		if (KeyPressed() && shown && state.enabled) {
			Decorate();
		}
	}
}
