#include "ScannerButton.h"

#include "MenuButton.h"
#include "Scanner.h"
#include "Settings.h"

namespace WSA::ScannerButton
{
	namespace
	{
		using Value = RE::Scaleform::GFx::Value;

		// The scanner menu (MonocleMenu, the root timeline's Menu_mc). Its bar is public; the outpost
		// button is the bar's second button (after the A button), shown with the PlaceBeacon control.
		constexpr auto         kMenuName = "MonocleMenu";
		constexpr auto         kMenu = "root.Menu_mc";
		constexpr std::int32_t kOutpostIndex = 1;

		// The button shows the outpost button's key. Buttons take a key release in bar order and skip
		// it once one has handled it, so the outpost button (earlier) keeps it whenever it is enabled.
		constexpr auto kKeyEvent = "PlaceBeacon";

		MenuButton::Button g_button{ kMenuName, "root.Menu_mc.ButtonBar_mc", kKeyEvent };

		// Set while the plugin sends the outpost button's control, so that the Decorate button (which
		// has the same control) does nothing if it gets it.
		bool g_sending{ false };

		bool Debug() { return Settings::Get().debugLog; }

		std::string Label()
		{
			const auto& s = Settings::Get();
			const char* key = nullptr;
			switch (s.decorateKey) {
			case 0x10:
			case 0xA0:
			case 0xA1:
				key = "Shift";
				break;
			case 0x11:
			case 0xA2:
			case 0xA3:
				key = "Ctrl";
				break;
			case 0x12:
			case 0xA4:
			case 0xA5:
				key = "Alt";
				break;
			default:
				break;
			}
			return key ? std::format("{} ({})", s.decorateLabel, key) : s.decorateLabel;
		}

		// Clicked (or the outpost key reached it): mark the request as decorating, then press the
		// outpost button through the menu's public ProcessUserEvent (a release, as buttons act on).
		class DecorateFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				if (g_sending) {
					return;
				}
				auto* const root = g_button.Movie();
				if (!root) {
					return;
				}
				Value menu;
				if (!root->GetVariable(&menu, kMenu) || !menu.IsObject()) {
					return;
				}
				if (Debug()) {
					REX::INFO("Scanner Decorate button");
				}
				Scanner::RequestDecorate();
				g_sending = true;
				const Value args[]{ Value(kKeyEvent), Value(false) };
				Value       handled;
				menu.Invoke("ProcessUserEvent", &handled, args, 2);
				g_sending = false;
				if (!handled.IsBoolean() || !handled.GetBoolean()) {
					Scanner::CancelRequest();
					if (Debug()) {
						REX::INFO("Scanner Decorate button: the outpost button didn't take the request");
					}
				}
			}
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
			return;
		}
		auto* const root = g_button.Movie();
		if (!root) {
			return;
		}
		if (!g_button.Ensure(root, Label(), Function())) {
			return;
		}
		Value outpost;
		const bool outpostShown = g_button.Other(root, kOutpostIndex, &outpost) && MenuButton::Button::Shown(outpost);
		const auto state = Scanner::OutpostButton();
		const bool shown = outpostShown && !state.decorates;
		g_button.Set(root, shown, state.enabled);
	}
}
