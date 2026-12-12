#include "EditForm.h"

#include "Engine.h"
#include "GameIDs.h"
#include "Settings.h"

namespace WSA::EditForm
{
	namespace
	{
		// What ID 73774 writes: the form to edit, and the item's reference (with a reference count the
		// caller releases).
		struct Result
		{
			RE::TESForm*       form;
			RE::TESObjectREFR* ref;
		};
		using Lookup = Result* (*)(Result* a_out, void* a_item);
		Lookup g_lookup{ nullptr };

		std::uintptr_t Vtable(const void* a_item)
		{
			return a_item ? *static_cast<const std::uintptr_t*>(a_item) : 0;
		}

		// A pack-in item: PackinWorkshopItem or DecoratedHabWorkshopItem (the only class deriving from
		// it), the classes with the slot the pack-in edit calls.
		bool IsPackInItem(const void* a_item)
		{
			static REL::Relocation<std::uintptr_t> packIn{ GameID::PackinWorkshopItemVtable };
			static REL::Relocation<std::uintptr_t> hab{ GameID::DecoratedHabWorkshopItemVtable };
			const auto                              vtable = Vtable(a_item);
			return vtable == packIn.address() || vtable == hab.address();
		}

		const char* ItemClass(const void* a_item)
		{
			static REL::Relocation<std::uintptr_t> single{ GameID::SingleWorkshopItemVtable };
			if (!a_item) {
				return "none";
			}
			if (IsPackInItem(a_item)) {
				return "pack-in item";
			}
			return Vtable(a_item) == single.address() ? "SingleWorkshopItem" : "another single-object item class";
		}

		Result* EditFormFor(Result* a_out, void* a_item)
		{
			auto* const result = g_lookup(a_out, a_item);
			if (result && result->ref && Settings::Get().debugLog) {
				REX::INFO("Edit starts on {:08X} \"{}\" ({}), form {:08X} (type {:#04X})", Engine::FormID(result->ref), Engine::DisplayName(result->ref),
					ItemClass(a_item), result->form ? Engine::FormID(result->form) : 0, result->form ? Engine::FormType(result->form) : 0);
			}
			if (!result || !result->form || !result->ref || Engine::FormType(result->form) != GameID::FormType::PackIn) {
				return result;
			}
			// The pack-in edit runs on the engine's current item; the lookup's item is the edit's. Both
			// are pack-in items for the game's own pack-ins.
			static REL::Relocation<void**> current{ GameID::CurrentItem };
			auto* const                    currentItem = *current;
			if (IsPackInItem(a_item) && (!currentItem || IsPackInItem(currentItem))) {
				return result;
			}
			auto* const ref = result->ref;
			auto* const base = Engine::BaseObject(ref);
			auto* const packIn = result->form;
			if (!base || Engine::FormType(base) == GameID::FormType::PackIn) {
				REX::WARN("Edit of {:08X} \"{}\" not started: the workshop holds it as a single object ({}; current item: {}), and its own base {:08X} is a pack-in, "
						  "which the game can only edit as a pack-in item",
					Engine::FormID(ref), Engine::DisplayName(ref), ItemClass(a_item), ItemClass(currentItem), base ? Engine::FormID(base) : 0);
				result->form = nullptr;
				return result;
			}
			result->form = base;
			REX::INFO("Edit of {:08X} \"{}\": edited as its own base {:08X} (type {:#04X}), not as the pack-in {:08X} it came from; the workshop holds it as a "
					  "single object ({}; current item: {})",
				Engine::FormID(ref), Engine::DisplayName(ref), Engine::FormID(base), Engine::FormType(base), Engine::FormID(packIn), ItemClass(a_item),
				ItemClass(currentItem));
			if (Settings::Get().debugLog) {
				REX::INFO("  extra data {}", Engine::ExtraTypes(ref));
			}
			return result;
		}
	}

	bool Install()
	{
		const auto  address = GameID::kEditForm.function.address() + GameID::kEditForm.offset;
		const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
		if (bytes[0] != 0xE8) {
			REX::ERROR("The {} site (ID {} + {:#X}) is not a call; the edit crash fix is off", GameID::kEditForm.name, GameID::kEditForm.function.id(),
				GameID::kEditForm.offset);
			return false;
		}
		std::int32_t rel = 0;
		std::memcpy(&rel, bytes + 1, sizeof(rel));
		const auto target = address + 5 + rel;
		if (target != GameID::EditForm.address()) {
			REX::INFO("The {} call (ID {} + {:#X}) goes to {:#X}, not the game's function (ID {}): another mod hooks it; the plugin calls through it",
				GameID::kEditForm.name, GameID::kEditForm.function.id(), GameID::kEditForm.offset, target, GameID::EditForm.id());
		}
		g_lookup = reinterpret_cast<Lookup>(target);
		REL::GetTrampoline().write_call<5>(address, &EditFormFor);
		REX::INFO("Edit form hook installed (objects with pack-in data held as single objects are edited as their own base)");
		return true;
	}
}
