#include "DoorHold.h"

#include "Engine.h"
#include "Keys.h"
#include "MenuButton.h"
#include "Selection.h"
#include "Settings.h"

namespace WSA::DoorHold
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// The button has its own control, which no key sends: a button acts on its control even while
		// hidden, so sharing the E button's (Confirm) took E presses the E button didn't. The plugin
		// writes the key's name into its key cap.
		MenuButton::Button g_hint{ "WorkshopMenu", "root.Menu_mc.ButtonBar_mc", "WorkshopPlus_OpenDoor" };

		// The key was pressed with its modifier on a door (from the key hook); the tick acts on it.
		std::atomic<bool> g_pressed{ false };

		// Hold mode (modifier 0): the current press of the key, when it went down, whether it started
		// on a door, and whether it already acted.
		bool              g_down{ false };
		bool              g_onDoor{ false };
		bool              g_done{ false };
		Clock::time_point g_downAt;

		// Without the key hook: the key's state last frame, for presses.
		bool g_keyWasDown{ true };

		bool Debug() { return Settings::Get().debugLog; }

		bool On()
		{
			const auto& s = Settings::Get();
			return s.enabled && s.openDoors;
		}

		// How the key acts: with a modifier held, a plain press (kNoDoorModifier) or held (0).
		bool Hold() { return Settings::Get().openDoorModifier == 0; }
		bool Press() { return Settings::Get().openDoorModifier == Settings::kNoDoorModifier; }
		bool Combo() { return !Hold() && !Press(); }

		const char* ModifierName(std::uint32_t a_key)
		{
			switch (a_key) {
			case 0x10:
			case 0xA0:
			case 0xA1:
				return "Shift";
			case 0x11:
			case 0xA2:
			case 0xA3:
				return "Ctrl";
			case 0x12:
			case 0xA4:
			case 0xA5:
				return "Alt";
			default:
				return nullptr;
			}
		}

		// What the key cap says: "Shift+E", or the key alone when it is pressed or held.
		std::string KeyCap()
		{
			const auto& s = Settings::Get();
			const auto  key = Engine::KeyName(s.openDoorKey);
			if (!Combo()) {
				return key;
			}
			const char* const modifier = ModifierName(s.openDoorModifier);
			return std::format("{}+{}", modifier ? std::string(modifier) : Engine::KeyName(s.openDoorModifier), key);
		}

		// Clicked: open or close the door.
		class ToggleFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				if (On()) {
					Selection::ToggleAimedDoor();
				}
			}
		};

		ToggleFunction* Function()
		{
			// Never released: the menu keeps references to it.
			static auto* function = new ToggleFunction();
			return function;
		}

		// From the key hook: the key with its modifier held, or pressed alone (kNoDoorModifier), on a
		// door. The menu never sees that press, so it doesn't move the door too.
		bool DoorKey(std::uint32_t a_key)
		{
			const auto& s = Settings::Get();
			if (!On() || Hold() || a_key != s.openDoorKey || (Combo() && !Engine::KeyHeld(s.openDoorModifier)) || !Selection::AimedAtDoor()) {
				return false;
			}
			g_pressed.store(true);
			return true;
		}

		void TrackHold(bool a_aimed)
		{
			const auto& s = Settings::Get();
			const bool  down = Engine::KeyHeld(s.openDoorKey);
			if (down && !g_down) {
				g_downAt = Clock::now();
				g_onDoor = a_aimed;
				g_done = false;
			}
			g_down = down;
			if (!down || !g_onDoor || g_done || !a_aimed) {
				return;
			}
			// The game's own holds start after a 0.2 s delay; the same here, then the set duration.
			const auto needed = std::chrono::duration<float>(0.2f + s.openDoorHoldTime);
			if (Clock::now() - g_downAt < needed) {
				return;
			}
			g_done = true;
			if (Debug()) {
				REX::INFO("Door key: held on a door");
			}
			Selection::ToggleAimedDoor();
			Selection::DropNextMove();
		}

		// Without the key hook: presses read each frame. The menu sees the key too: its move is dropped.
		void PollCombo(bool a_aimed)
		{
			const auto& s = Settings::Get();
			const bool  down = Engine::KeyHeld(s.openDoorKey);
			const bool  pressed = down && !g_keyWasDown;
			g_keyWasDown = down;
			if (pressed && a_aimed && (Press() || Engine::KeyHeld(s.openDoorModifier))) {
				Selection::ToggleAimedDoor();
				Selection::DropNextMove();
			}
		}
	}

	void Install()
	{
		Keys::Add(&DoorKey);
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!On()) {
			// Switched off in play (OSF Settings): hide the button already on the bar.
			if (g_hint.Made()) {
				if (auto* const root = g_hint.Movie()) {
					g_hint.Set(root, false, false);
				}
			}
			g_down = false;
			g_pressed.store(false);
			return;
		}
		auto* const root = g_hint.Movie();
		if (!root) {
			g_down = false;
			g_pressed.store(false);
			return;
		}
		const auto state = Selection::AimedDoorState();
		const bool aimed = state != 0;
		if (g_pressed.exchange(false) && aimed) {
			Selection::ToggleAimedDoor();
		}
		if (Hold()) {
			TrackHold(aimed);
		} else if (!Keys::Installed()) {
			PollCombo(aimed);
		}
		// Open or Close, by the door's state (1 open, 2 opening).
		const auto label = Engine::Translate(state == 1 || state == 2 ? s.closeDoorLabel : s.openDoorLabel);
		// Made the first time you aim at a door in this menu, not when the menu opens.
		if ((aimed || g_hint.Made()) && g_hint.Ensure(root, label, Function())) {
			g_hint.SetLabel(label);
			g_hint.Set(root, aimed, aimed);
			g_hint.SetKey(root, KeyCap(), Hold());
		}
	}
}
