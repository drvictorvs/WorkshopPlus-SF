#include "MenuTick.h"

#include "DoorHold.h"
#include "GameIDs.h"
#include "ScannerButton.h"

namespace WSA::MenuTick
{
	namespace
	{
		using Advance = void (*)(void* a_ui, void* a_arg2, void* a_arg3);

		Advance g_advance{ nullptr };
		bool    g_doorHold{ false };
		bool    g_scannerButton{ false };

		void AdvanceMenus(void* a_ui, void* a_arg2, void* a_arg3)
		{
			g_advance(a_ui, a_arg2, a_arg3);
			if (g_doorHold) {
				DoorHold::Update();
			}
			if (g_scannerButton) {
				ScannerButton::Update();
			}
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

	bool Install(bool a_doorHold, bool a_scannerButton)
	{
		if (!a_doorHold && !a_scannerButton) {
			return false;
		}
		if (!IsCallTo(GameID::kAdvanceMenusA) || !IsCallTo(GameID::kAdvanceMenusB)) {
			return false;
		}
		g_doorHold = a_doorHold;
		g_scannerButton = a_scannerButton;
		g_advance = reinterpret_cast<Advance>(GameID::AdvanceMenus.address());
		for (const auto* site : { &GameID::kAdvanceMenusA, &GameID::kAdvanceMenusB }) {
			REL::GetTrampoline().write_call<5>(site->function.address() + site->offset, &AdvanceMenus);
		}
		REX::INFO("Menu hooks installed (hold to open {}, scanner Decorate button {})", a_doorHold, a_scannerButton);
		return true;
	}
}
