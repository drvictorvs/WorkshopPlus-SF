#include "Selection.h"

#include "Scanner.h"

#include "Engine.h"
#include "GameIDs.h"
#include "Settings.h"

namespace WSA::Selection
{
	namespace
	{
		using Filter = bool (*)(void* a_unused, void* a_engine, RE::TESObjectREFR* a_ref, void* a_unused2);
		using RefTest = bool (*)(RE::TESObjectREFR* a_ref);
		using ActionHandler = std::uint64_t (*)(void* a_event);

		Filter        g_filter{ nullptr };
		RefTest       g_openableDoor{ nullptr };
		using MenuFlags = std::uint32_t (*)(const std::uint32_t* a_handleA, const std::uint32_t* a_handleB);
		MenuFlags     g_menuFlags{ nullptr };
		ActionHandler g_actionHandler{ nullptr };

		// Objects the plugin made a workshop's items, not moved yet: released when you look away.
		struct Adopted
		{
			std::uint32_t formID;
			std::uint32_t workshopID;
			std::uint32_t previousID;  // the workshop it was linked to before (a removed one), or 0
			Engine::Vec3  position;
			Engine::Vec3  angle;
		};
		std::vector<Adopted> g_adopted;
		std::uint32_t        g_hovered{ 0 };  // form ID of the object the filter last accepted
		std::uint32_t        g_calls{ 0 };

		std::unordered_set<std::uint32_t> g_loggedRefusals;
		std::unordered_map<std::uint32_t, std::uint32_t> g_menuStates;  // last logged state per object

		std::uintptr_t Address(const GameID::CallSite& a_site)
		{
			return a_site.function.address() + a_site.offset;
		}

		// Whether the site is still a direct call (E8) or jump (E9) to a_target (checked before patching it).
		bool IsBranchTo(const GameID::CallSite& a_site, const REL::ID& a_target, std::uint8_t a_opcode)
		{
			const auto  address = Address(a_site);
			const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
			std::int32_t rel = 0;
			std::memcpy(&rel, bytes + 1, sizeof(rel));
			if (bytes[0] != a_opcode || address + 5 + rel != a_target.address()) {
				REX::ERROR("The {} {} (ID {} + {:#X}) is not the expected one (to ID {})", a_site.name, a_opcode == 0xE8 ? "call" : "jump",
					a_site.function.id(), a_site.offset, a_target.id());
				return false;
			}
			return true;
		}

		bool IsCallTo(const GameID::CallSite& a_site, const REL::ID& a_target) { return IsBranchTo(a_site, a_target, 0xE8); }
		bool IsJumpTo(const GameID::CallSite& a_site, const REL::ID& a_target) { return IsBranchTo(a_site, a_target, 0xE9); }

		bool Debug() { return Settings::Get().debugLog; }

		RE::TESObjectREFR* EngineWorkshop(void* a_engine)
		{
			return *reinterpret_cast<RE::TESObjectREFR**>(reinterpret_cast<std::uintptr_t>(a_engine) + GameID::Offset::EngineWorkshop);
		}

		bool AllowedType(std::uint8_t a_type)
		{
			namespace T = GameID::FormType;
			const auto& s = Settings::Get();
			switch (a_type) {
			case T::Furniture:
			case T::Container:
			case T::Light:
			case T::MovableStatic:
			case T::GenericBaseForm:
				return true;
			case T::Misc:
			case T::Book:
			case T::Armor:
			case T::Weapon:
			case T::Ammo:
			case T::Ingestible:
				return s.selectLooseItems;
			case T::Static:
				return s.selectStatics;
			case T::PackIn:
				return s.selectPackIns;
			case T::Door:
				return s.selectDoors;
			default:
				return false;
			}
		}

		// Why an object can't be made the workshop's, or null if it can.
		const char* Refusal(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop)
		{
			if (a_ref == a_workshop || a_ref == Engine::GetPlayer()) {
				return "the workshop or the player";
			}
			if (Engine::IsDeleted(a_ref) || Engine::IsDisabled(a_ref)) {
				return "deleted or disabled";
			}
			auto* const base = Engine::BaseObject(a_ref);
			if (!base) {
				return "kind of object";
			}
			// What you built (a reference made in play) is selectable whatever its kind: once the
			// workshop it was built in is removed, only the plugin offers it. Not workshops themselves.
			const bool built = Engine::FormID(a_ref) >= 0xFF000000 && !Engine::HasExtra(a_ref, GameID::kExtraWorkshop) &&
			                   Engine::FormID(base) != Settings::Get().workshopTemplate;
			if (!built && !AllowedType(Engine::FormType(base))) {
				return "kind of object";
			}
			if (Engine::FormType(base) == GameID::FormType::Door && !Settings::Get().selectLoadDoors && Engine::IsLoadDoor(a_ref)) {
				return "load door";
			}
			if (Engine::HasExtra(a_ref, GameID::kExtraAliasInstanceArray)) {
				return "used by a quest";
			}
			// Ship parts: moving a ship's modules crashes the game. Modules carry blueprint snap data
			// and most module forms the SpaceshipFromShipModule keyword; inside a ship, everything that
			// isn't already a workshop item stays out unless bSelectInShips is on.
			if (Engine::HasExtra(a_ref, GameID::kExtraShipBlueprintSnapData) || Engine::HasKeyword(a_ref, GameID::kShipModuleKeyword)) {
				return "part of a ship";
			}
			// In a ship (or a ship's own workshop), a hab's walls, netting and built-in screens are
			// statics spawned with the hab, and moving them crashed the game. Until they can be told apart
			// from static clutter, statics and pack-ins there need bSelectShipStatics.
			const bool inShip = Engine::InShip(a_ref) || Scanner::IsShipWorkshop(a_workshop);
			if (inShip && !Settings::Get().selectInShips) {
				return "inside a ship";
			}
			if (inShip && !Settings::Get().selectShipStatics &&
				(Engine::FormType(base) == GameID::FormType::Static || Engine::FormType(base) == GameID::FormType::PackIn)) {
				return "a static in a ship";
			}
			if (Engine::LiveOwningWorkshop(a_ref)) {
				return "belongs to another workshop";
			}
			return nullptr;
		}

		void LogRefusal(RE::TESObjectREFR* a_ref, const char* a_why)
		{
			if (!Debug()) {
				return;
			}
			if (g_loggedRefusals.size() > 512) {
				g_loggedRefusals.clear();
			}
			if (g_loggedRefusals.insert(Engine::FormID(a_ref)).second) {
				auto* const base = Engine::BaseObject(a_ref);
				REX::INFO("Not selectable: {:08X} (base {:08X}, type {:#04X}): {}", Engine::FormID(a_ref),
					base ? Engine::FormID(base) : 0, base ? Engine::FormType(base) : 0, a_why);
			}
		}

		bool Moved(const Adopted& a_entry, const RE::TESObjectREFR* a_ref)
		{
			const auto p = Engine::Position(a_ref);
			const auto a = Engine::Angle(a_ref);
			const auto differs = [](float x, float y, float eps) { return std::fabs(x - y) > eps; };
			return differs(p.x, a_entry.position.x, 0.01F) || differs(p.y, a_entry.position.y, 0.01F) || differs(p.z, a_entry.position.z, 0.01F) ||
			       differs(a.x, a_entry.angle.x, 0.001F) || differs(a.y, a_entry.angle.y, 0.001F) || differs(a.z, a_entry.angle.z, 0.001F);
		}

		// Releases the adopted objects you're no longer looking at and haven't moved.
		void ReleaseUnmoved(RE::TESObjectREFR* a_workshop)
		{
			const auto current = Engine::FormID(a_workshop);
			bool       changed = false;
			std::erase_if(g_adopted, [&](const Adopted& a_entry) {
				if (a_entry.formID == g_hovered) {
					return false;
				}
				auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(Engine::LookupForm(a_entry.formID));
				if (!ref || Engine::IsDeleted(ref)) {
					return true;  // stored or gone
				}
				auto* const owner = Engine::OwningWorkshop(ref);
				if (!owner || Engine::FormID(owner) != a_entry.workshopID) {
					return true;  // no longer linked the way the plugin linked it
				}
				if (Moved(a_entry, ref)) {
					REX::INFO("Kept {:08X} in workshop {:08X}: moved", a_entry.formID, a_entry.workshopID);
					return true;
				}
				// Back to how it was: unlinked, or linked to the removed workshop it was built in.
				auto* const previous = a_entry.previousID ? reinterpret_cast<RE::TESObjectREFR*>(Engine::LookupForm(a_entry.previousID)) : nullptr;
				Engine::SetOwningWorkshop(ref, previous);
				changed = changed || a_entry.workshopID == current;
				if (Debug()) {
					REX::INFO("Released {:08X}: not moved", a_entry.formID);
				}
				return true;
			});
			if (changed) {
				Engine::RebuildItemTable(a_workshop);
			}
		}

		// Debug log for an object linked to a workshop that the menu shows, each time the result
		// changes: whether workshop mode lets you move it, and the parts of that test (see
		// GameID::IsWorkshopItem).
		void LogMenuObject(RE::TESObjectREFR* a_ref, bool a_openable)
		{
			if (!Debug() || !a_ref || !Engine::OwningWorkshop(a_ref)) {
				return;
			}
			struct SnapState
			{
				RE::TESObjectREFR* parent;
				std::uint8_t       state;
				std::uint8_t       pad[7];
			};
			struct SnapQuery
			{
				alignas(16) std::byte data[0x80];
			};
			static REL::Relocation<RefTest>                                                        isItem{ GameID::IsWorkshopItem };
			static REL::Relocation<RefTest>                                                        inTable{ GameID::InItemTable };
			static REL::Relocation<SnapState* (*)(SnapState*, RE::TESObjectREFR*)>                 snapState{ GameID::SnapState };
			static REL::Relocation<SnapQuery* (*)(SnapQuery*, RE::TESObjectREFR*, RE::TESObjectREFR*)> query{ GameID::SnapBehaviorQuery };
			static REL::Relocation<void* (*)(SnapQuery*)>                                           behavior{ GameID::SnapBehavior };
			static REL::Relocation<void* (*)(RE::TESObjectREFR*)>                                   snapTemplate{ GameID::SnapTemplate };

			SnapState state{};
			snapState(&state, a_ref);
			SnapQuery q{};
			query(&q, a_ref, nullptr);
			const bool movable = isItem(a_ref);
			const bool listed = inTable(a_ref);
			const bool hasTemplate = snapTemplate(a_ref) != nullptr;
			const bool hasBehavior = behavior(&q) != nullptr;
			const std::uint32_t packed = (movable ? 1U : 0U) | (a_openable ? 2U : 0U) | (listed ? 4U : 0U) | (hasTemplate ? 8U : 0U) |
			                             (hasBehavior ? 16U : 0U) | (static_cast<std::uint32_t>(state.state) << 8);

			if (g_menuStates.size() > 512) {
				g_menuStates.clear();
			}
			const auto id = Engine::FormID(a_ref);
			if (const auto it = g_menuStates.find(id); it != g_menuStates.end() && it->second == packed) {
				return;
			}
			g_menuStates[id] = packed;

			auto* const base = Engine::BaseObject(a_ref);
			REX::INFO("Menu: {:08X} (base {:08X}, type {:#04X}): movable {}, openable {}, in item table {}, snap state {} (parent {:08X}), snap template {}, snap behaviour {}",
				id, base ? Engine::FormID(base) : 0, base ? Engine::FormType(base) : 0, movable, a_openable, listed, state.state,
				state.parent ? Engine::FormID(state.parent) : 0, hasTemplate, hasBehavior);
		}

		// Debug log of each action the workshop menu sends (E and the other buttons), with the object
		// you aim at.
		void LogAction(void* a_event)
		{
			if (!Debug() || !a_event) {
				return;
			}
			static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
			static REL::Relocation<RefTest>        isItem{ GameID::IsWorkshopItem };
			const auto action = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(a_event) + GameID::Offset::MenuAction);
			const auto ref = Engine::FromHandle(*pickHandle);
			if (!ref) {
				REX::INFO("Action {:#x}: nothing aimed at", action);
				return;
			}
			auto* const base = Engine::BaseObject(ref.get());
			REX::INFO("Action {:#x} on {:08X} (base {:08X}, type {:#04X}): movable {}, openable door {}", action, Engine::FormID(ref.get()),
				base ? Engine::FormID(base) : 0, base ? Engine::FormType(base) : 0, isItem(ref.get()),
				g_openableDoor ? g_openableDoor(ref.get()) : false);
		}

		// Set when a hold opened a door: the move the E button sends when released is dropped.
		std::optional<std::chrono::steady_clock::time_point> g_dropMove;

		std::uint64_t ActionReceived(void* a_event)
		{
			LogAction(a_event);
			if (a_event && g_dropMove) {
				const auto action = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(a_event) + GameID::Offset::MenuAction);
				const bool move = action == GameID::kActionMove || action == GameID::kActionMoveItem || action == GameID::kActionMoveItemAlt;
				const bool recent = std::chrono::steady_clock::now() - *g_dropMove < std::chrono::seconds(3);
				if (move) {
					g_dropMove.reset();
					if (recent) {
						if (Debug()) {
							REX::INFO("Dropped action {:#x}: E was held to open the door", action);
						}
						return 0;
					}
				}
			}
			return g_actionHandler(a_event);
		}

		// A door linked to a workshop (one the plugin made selectable, or one you built), with doors
		// selectable.
		bool MovableDoor(RE::TESObjectREFR* a_ref)
		{
			const auto& s = Settings::Get();
			if (!a_ref || !s.enabled || !s.selectAnyObject || !s.selectDoors) {
				return false;
			}
			auto* const base = Engine::BaseObject(a_ref);
			return base && Engine::FormType(base) == GameID::FormType::Door && Engine::LiveOwningWorkshop(a_ref);
		}

		// The menu offers "open" for doors that open in place, and "open" takes E. A movable door is
		// not openable to the menu (its action list and its label).
		bool OpenableInMenu(RE::TESObjectREFR* a_ref)
		{
			const bool openable = g_openableDoor(a_ref);
			LogMenuObject(a_ref, openable);
			return openable && !MovableDoor(a_ref);
		}

		// The menu's action list for the object you aim at. A movable door gets "move" (1), the action
		// E sends for other objects the plugin made selectable, in place of "open".
		std::uint32_t MenuActions(const std::uint32_t* a_handleA, const std::uint32_t* a_handleB)
		{
			auto flags = g_menuFlags(a_handleA, a_handleB);
			if (!a_handleB) {
				return flags;
			}
			const auto ref = Engine::FromHandle(*a_handleB);
			if (!MovableDoor(ref.get())) {
				return flags;
			}
			flags &= ~GameID::kActionOpen;
			if ((flags & (GameID::kActionMove | GameID::kActionMoveItem | GameID::kActionMoveItemAlt)) == 0) {
				flags |= GameID::kActionMove;
			}
			return flags;
		}

		bool PickFilter(void* a_unused, void* a_engine, RE::TESObjectREFR* a_ref, void* a_unused2)
		{
			bool accepted = g_filter(a_unused, a_engine, a_ref, a_unused2);
			auto* const workshop = a_engine ? EngineWorkshop(a_engine) : nullptr;
			if (!workshop || !a_ref) {
				return accepted;
			}

			// Refused, or accepted without being the workshop's item (doors to open, crafting stations,
			// things built in a workshop since removed): only the workshop's items can be moved.
			static REL::Relocation<RefTest> isItem{ GameID::IsWorkshopItem };
			// Already linked to this workshop (the item test can still say no): nothing to do.
			const bool linkedHere = Engine::OwningWorkshop(a_ref) == workshop;
			if ((!accepted || !isItem(a_ref)) && !linkedHere && Settings::Get().enabled && Settings::Get().selectAnyObject) {
				if (const auto* why = Refusal(a_ref, workshop)) {
					LogRefusal(a_ref, why);
					// What tells a hab's structure from clutter isn't known yet: log what the game's ship
					// test saw (once per workshop) and the extra data of each static held back (once each).
					static std::uint32_t                     loggedFor = 0;
					static std::unordered_set<std::uint32_t> loggedRefs;
					if (Settings::Get().debugLog && std::string_view(why) == "a static in a ship") {
						if (loggedFor != Engine::FormID(workshop)) {
							loggedFor = Engine::FormID(workshop);
							REX::INFO("Ship workshop {:08X}: game ship test for the workshop: {} ({}); for {:08X}: {} ({})", loggedFor,
								Engine::InShip(workshop), Engine::ShipTestInfo(workshop), Engine::FormID(a_ref), Engine::InShip(a_ref),
								Engine::ShipTestInfo(a_ref));
						}
						if (loggedRefs.insert(Engine::FormID(a_ref)).second) {
							REX::INFO("Ship static {:08X} (base {:08X}): extra data {}", Engine::FormID(a_ref),
								Engine::FormID(Engine::BaseObject(a_ref)), Engine::ExtraTypes(a_ref));
						}
					}
				} else {
					auto* const previous = Engine::OwningWorkshop(a_ref);
					Engine::SetOwningWorkshop(a_ref, workshop);
					Engine::RebuildItemTable(workshop);
					accepted = g_filter(a_unused, a_engine, a_ref, a_unused2);
					auto* const base = Engine::BaseObject(a_ref);
					REX::INFO("Made {:08X} (base {:08X}, type {:#04X}) an item of workshop {:08X}: {}", Engine::FormID(a_ref),
						Engine::FormID(base), Engine::FormType(base), Engine::FormID(workshop),
						accepted ? "selectable" : "still not selectable");
					if (Settings::Get().debugLog && (Engine::InShip(a_ref) || Scanner::IsShipWorkshop(workshop))) {
						REX::INFO("  in a ship; extra data {}", Engine::ExtraTypes(a_ref));
					}
					if (Settings::Get().releaseUnmoved) {
						g_adopted.push_back({ Engine::FormID(a_ref), Engine::FormID(workshop), previous ? Engine::FormID(previous) : 0,
							Engine::Position(a_ref), Engine::Angle(a_ref) });
					}
				}
			}

			if (accepted) {
				g_hovered = Engine::FormID(a_ref);
			}
			if (!g_adopted.empty() && ++g_calls % 30 == 0) {
				ReleaseUnmoved(workshop);
			}
			return accepted;
		}
	}

	bool Install()
	{
		if (!IsCallTo(GameID::kPickFilter, GameID::PickFilter)) {
			return false;
		}
		g_filter = reinterpret_cast<Filter>(GameID::PickFilter.address());
		REL::GetTrampoline().write_call<5>(Address(GameID::kPickFilter), &PickFilter);
		REX::INFO("Selection hook installed");

		// Without these, doors can still be picked, but E opens them.
		if (IsCallTo(GameID::kMenuActions, GameID::OpenableDoor) && IsCallTo(GameID::kMenuLabel, GameID::OpenableDoor)) {
			g_openableDoor = reinterpret_cast<RefTest>(GameID::OpenableDoor.address());
			REL::GetTrampoline().write_call<5>(Address(GameID::kMenuActions), &OpenableInMenu);
			REL::GetTrampoline().write_call<5>(Address(GameID::kMenuLabel), &OpenableInMenu);
			REX::INFO("Door menu hooks installed");

			// Without these, a door has no "move" action unless the game gives it one.
			if (IsCallTo(GameID::kMenuFlagsA, GameID::MenuActionFlags) && IsCallTo(GameID::kMenuFlagsB, GameID::MenuActionFlags)) {
				g_menuFlags = reinterpret_cast<MenuFlags>(GameID::MenuActionFlags.address());
				REL::GetTrampoline().write_call<5>(Address(GameID::kMenuFlagsA), &MenuActions);
				REL::GetTrampoline().write_call<5>(Address(GameID::kMenuFlagsB), &MenuActions);
				REX::INFO("Door move action hooks installed");
			}

			g_actionHandler = reinterpret_cast<ActionHandler>(GameID::MenuActionHandler.address());

			// For hold to open (dropping the move sent on release) and the detailed log. In whatever the
			// settings say, as hold to open can be switched on in play (OSF Settings); otherwise it only
			// passes the action on.
			if (IsCallTo(GameID::kActionCall, GameID::MenuActionHandler) &&
				IsJumpTo(GameID::kActionSinkJump, GameID::MenuActionHandler)) {
				REL::GetTrampoline().write_call<5>(Address(GameID::kActionCall), &ActionReceived);
				REL::GetTrampoline().write_jmp<5>(Address(GameID::kActionSinkJump), &ActionReceived);
				REX::INFO("Action hooks installed");
			}
		}
		return true;
	}

	bool AimedAtMovableDoor()
	{
		static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
		const auto ref = Engine::FromHandle(*pickHandle);
		return ref && MovableDoor(ref.get());
	}

	void OpenAimedDoor()
	{
		static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
		const auto ref = Engine::FromHandle(*pickHandle);
		if (!ref || !g_openableDoor || !g_actionHandler || !g_openableDoor(ref.get())) {
			return;
		}
		// The menu's action event: the handler reads only the action (at Offset::MenuAction).
		struct ActionEvent
		{
			std::uint64_t pad0{ 0 };
			std::uint32_t action{ 0 };
			std::uint32_t pad1{ 0 };
			std::uint64_t pad2[6]{};
		} event;
		event.action = GameID::kActionOpen;
		if (Debug()) {
			REX::INFO("Hold: opening {:08X}", Engine::FormID(ref.get()));
		}
		g_actionHandler(&event);
	}

	void DropNextMove() { g_dropMove = std::chrono::steady_clock::now(); }
}
