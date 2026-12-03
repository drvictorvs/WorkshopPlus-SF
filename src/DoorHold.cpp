#include "DoorHold.h"

#include "Engine.h"
#include "MenuButton.h"
#include "Selection.h"
#include "Settings.h"

namespace WSA::DoorHold
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// The hint button has its own control, which no key sends: a button acts on its control even
		// while hidden, so sharing the E button's (Confirm) took E presses the E button didn't. The
		// plugin writes the key's name into its key cap.
		MenuButton::Button g_hint{ "WorkshopMenu", "root.Menu_mc.ButtonBar_mc", "WorkshopPlus_OpenDoor" };

		// The current press of the hold key: when it went down, whether it started on a movable door,
		// and whether it already opened it.
		bool              g_down{ false };
		bool              g_onDoor{ false };
		bool              g_opened{ false };
		Clock::time_point g_downAt;

		bool Debug() { return Settings::Get().debugLog; }

		// Clicked: open the door.
		class OpenFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				if (Selection::AimedAtMovableDoor()) {
					Selection::OpenAimedDoor();
				}
			}
		};

		OpenFunction* Function()
		{
			// Never released: the menu keeps references to it.
			static auto* function = new OpenFunction();
			return function;
		}

		void TrackHold(bool a_aimed)
		{
			const auto& s = Settings::Get();
			const bool  down = Engine::KeyHeld(s.openDoorHoldKey);
			if (down && !g_down) {
				g_downAt = Clock::now();
				g_onDoor = a_aimed;
				g_opened = false;
			}
			g_down = down;
			if (!down || !g_onDoor || g_opened || !a_aimed) {
				return;
			}
			// The game's own holds start after a 0.2 s delay; the same here, then the set duration.
			const auto needed = std::chrono::duration<float>(0.2f + s.openDoorHoldTime);
			if (Clock::now() - g_downAt < needed) {
				return;
			}
			g_opened = true;
			if (Debug()) {
				REX::INFO("Hold: E held on a movable door");
			}
			Selection::OpenAimedDoor();
			Selection::DropNextMove();
		}
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled || !s.holdToOpenDoor || !s.selectDoors || !s.selectAnyObject) {
			// Switched off in play (OSF Settings): hide the hint already on the bar.
			if (g_hint.Made()) {
				if (auto* const root = g_hint.Movie()) {
					g_hint.Set(root, false, false);
				}
			}
			g_down = false;
			return;
		}
		auto* const root = g_hint.Movie();
		if (!root) {
			g_down = false;
			return;
		}
		const bool aimed = Selection::AimedAtMovableDoor();
		TrackHold(aimed);
		// Made the first time you aim at such a door in this menu, not when the menu opens.
		if ((aimed || g_hint.Made()) && g_hint.Ensure(root, Engine::Translate(s.openDoorLabel), Function())) {
			g_hint.Set(root, aimed, aimed);
			g_hint.SetKey(root, Engine::KeyName(s.openDoorHoldKey), true);
		}
	}
}
