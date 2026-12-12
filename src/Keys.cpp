#include "Keys.h"

namespace WSA::Keys
{
	namespace
	{
		// MenuControls::PerformInputProcessing, slot 1 of its vtable.
		const REL::ID& kMenuControlsInput = RE::ID::MenuControls::PerformInputProcessing;

		using ProcessInputFn = void (*)(void* a_controls, RE::InputEvent* a_head);
		ProcessInputFn    g_processInput{ nullptr };
		bool              g_installed{ false };
		std::atomic<bool> g_inWorkshop{ false };

		// Handlers, added at startup before the hook can run.
		std::array<Handler, 4> g_handlers{};
		std::size_t            g_count{ 0 };

		// Keys whose events are stopped until they are released (virtual-key codes below 256).
		std::bitset<256> g_stopping;

		void ProcessInput(void* a_controls, RE::InputEvent* a_head)
		{
			if (g_inWorkshop.load()) {
				for (auto* event = a_head; event; event = event->next) {
					if (event->deviceType != RE::InputEvent::DeviceType::kKeyboard || event->eventType != RE::InputEvent::EventType::kButton) {
						continue;
					}
					auto* const         button = static_cast<RE::ButtonEvent*>(event);
					const std::uint32_t key = button->idCode;
					if (key >= g_stopping.size()) {
						continue;
					}
					const bool pressed = button->value > 0.0F && button->heldDownSecs == 0.0F;
					if (pressed && !g_stopping.test(key)) {
						for (std::size_t i = 0; i < g_count; ++i) {
							if (g_handlers[i](key)) {
								g_stopping.set(key);
								break;
							}
						}
					}
					if (g_stopping.test(key)) {
						event->status = RE::InputEvent::Status::kStop;
						if (button->value == 0.0F) {
							g_stopping.reset(key);  // released
						}
					}
				}
			} else {
				g_stopping.reset();
			}
			g_processInput(a_controls, a_head);
		}
	}

	bool Install()
	{
		if (g_installed) {
			return true;
		}
		REL::Relocation<std::uintptr_t> controls{ RE::VTABLE::MenuControls[0] };
		const auto                       current = *reinterpret_cast<const std::uintptr_t*>(controls.address() + sizeof(void*));
		if (current != kMenuControlsInput.address()) {
			REX::INFO("The menu controls' input slot goes to {:#X}, not the game's function (ID {}): another mod hooks it; the plugin calls through it",
				current, kMenuControlsInput.id());
		}
		g_processInput = reinterpret_cast<ProcessInputFn>(controls.write_vfunc(1, &ProcessInput));
		g_installed = true;
		REX::INFO("Key hook installed (Ctrl+Z, Ctrl+Y and the door key no longer reach the workshop menu)");
		return true;
	}

	bool Installed() { return g_installed; }

	void Add(Handler a_handler)
	{
		if (g_count < g_handlers.size()) {
			g_handlers[g_count++] = a_handler;
		}
	}

	void SetInWorkshop(bool a_in) { g_inWorkshop.store(a_in); }
}
