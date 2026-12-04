#include "MarkerButton.h"

#include "Engine.h"
#include "MenuButton.h"
#include "Scanner.h"
#include "Settings.h"

namespace WSA::MarkerButton
{
	namespace
	{
		// Its own control, which no key sends (a button acts on its control even while hidden); the
		// plugin watches its key itself and writes the key's name into the key cap.
		MenuButton::Button g_button{ "WorkshopMenu", "root.Menu_mc.ButtonBar_mc", "WorkshopPlus_Marker" };

		// Whether the key went down since the last frame.
		bool g_keyWasDown{ true };

		bool KeyPressed()
		{
			const auto key = Settings::Get().markerKey;
			const bool down = key && Engine::KeyHeld(key);
			const bool pressed = down && !g_keyWasDown;
			g_keyWasDown = down;
			return pressed;
		}

		// Clicked.
		class ToggleFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				if (Scanner::MarkerKept()) {
					Scanner::ToggleKeep();
				}
			}
		};

		ToggleFunction* Function()
		{
			// Never released: the menu keeps references to it.
			static auto* function = new ToggleFunction();
			return function;
		}

		std::string Label(bool a_kept)
		{
			const auto& s = Settings::Get();
			return Engine::Translate(a_kept ? s.markerKeepLabel : s.markerRemoveLabel);
		}
	}

	void Update()
	{
		const auto& s = Settings::Get();
		const auto  kept = Scanner::MarkerKept();
		if (!s.enabled || !s.markerButton || !kept) {
			// Not on a marker of the plugin's, or switched off in play (OSF Settings): hide the button.
			if (g_button.Made()) {
				if (auto* const root = g_button.Movie()) {
					g_button.Set(root, false, false);
				}
			}
			g_keyWasDown = true;  // a key held before the button shows doesn't count
			return;
		}
		auto* const root = g_button.Movie();
		if (!root) {
			g_keyWasDown = true;
			return;
		}
		if (!g_button.Ensure(root, Label(*kept), Function())) {
			return;
		}
		if (KeyPressed()) {
			Scanner::ToggleKeep();
		}
		const auto now = Scanner::MarkerKept();
		g_button.SetLabel(Label(now.value_or(false)));
		g_button.Set(root, true, true);
		g_button.SetKey(root, s.markerKey ? Engine::KeyName(s.markerKey) : std::string{});
	}
}
