#include "Selection.h"

#include "History.h"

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

		// Objects the plugin made a workshop's items, kept as items for the rest of the session: when
		// workshop mode ends, those you didn't move are released (bReleaseUnmoved), and those borrowed
		// from another workshop (iOtherWorkshops = 1) go back to it, moved or not. Before 0.25.0 an
		// object you looked away from was released at once, and each release and the next look rebuilt
		// the game's item table, every half second or so: an item is only highlighted, and only gets
		// its label and actions, once its entry is active again, so the pick lagged behind the
		// crosshair. The pick filter runs on job threads, the per-frame update on the game's: guarded.
		struct Adopted
		{
			std::uint32_t formID;
			std::uint32_t workshopID;
			std::uint32_t previousID;  // the workshop it was linked to before (another one, or a removed one), or 0
			Engine::Vec3  position;
			Engine::Vec3  angle;
			bool          borrowed{ false };  // from another workshop, to give back
		};
		std::mutex           g_adoptedLock;
		std::vector<Adopted> g_adopted;
		std::uint32_t        g_calls{ 0 };

		// Every object the plugin linked to the workshop in use this session, whatever happens to it
		// at the end (read on job threads by the pack-in group hook).
		std::shared_mutex                 g_linkedLock;
		std::unordered_set<std::uint32_t> g_linked;
		std::uint32_t                     g_linkedWorkshop{ 0 };

		void NoteLinked(std::uint32_t a_formID, std::uint32_t a_workshopID)
		{
			std::unique_lock lock(g_linkedLock);
			if (g_linkedWorkshop != a_workshopID) {
				g_linked.clear();
				g_linkedWorkshop = a_workshopID;
			}
			g_linked.insert(a_formID);
		}

		bool LinkedThisSession(std::uint32_t a_formID, std::uint32_t a_workshopID)
		{
			std::shared_lock lock(g_linkedLock);
			return g_linkedWorkshop == a_workshopID && g_linked.contains(a_formID);
		}

		void ForgetLinked()
		{
			std::unique_lock lock(g_linkedLock);
			g_linked.clear();
			g_linkedWorkshop = 0;
		}

		// A reference the workshop in use should hold on its own, outside any pack-in group: one the
		// plugin linked this session, or a ship part's piece (blueprint part origin data), which the game
		// never makes a workshop's item (so any linked to a workshop is the plugin's, from this session
		// or one before).
		bool Ungrouped(RE::TESObjectREFR* a_ref)
		{
			auto* const workshop = Engine::WorkshopInUse();
			if (!workshop || Engine::OwningWorkshop(a_ref) != workshop) {
				return false;
			}
			return LinkedThisSession(Engine::FormID(a_ref), Engine::FormID(workshop)) ||
			       Engine::HasExtra(a_ref, GameID::kExtraBlueprintPartOrigin);
		}

		// Aiming past the first object (iPickThroughKey held): the pick pass asks the filter hit by hit,
		// nearest first, and takes the first it accepts; with the key held the filter turns down the
		// first one it would accept in each pass, so the next one behind it is taken. A mod's invisible
		// helper over a visible object (a furniture marker over a toilet, an activator over a sink) or
		// a big structure in front can then be passed. The pass runs on one thread at a time; its end
		// (the call to update the pick) resets the flag.
		bool g_passSkipped{ false };
		using PickUpdateFn = std::uint64_t (*)(void*, void*, std::uint32_t, void*);
		PickUpdateFn g_pickUpdate{ nullptr };

		std::uint64_t PickPassEnd(void* a_1, void* a_engine, std::uint32_t a_handle, void* a_4)
		{
			g_passSkipped = false;
			return g_pickUpdate(a_1, a_engine, a_handle, a_4);
		}

		bool AimPastHeld()
		{
			const auto key = Settings::Get().pickThroughKey;
			return g_pickUpdate && key != 0 && Engine::KeyHeld(key);
		}

		// The pack-in group detour (GameID::PackInGroup): no group for those, so each is a single
		// object to the item table, the pick, the highlight, the menu, moving and removing.
		using GroupFn = bool (*)(RE::TESObjectREFR* a_ref, void* a_members, bool a_flag);
		GroupFn g_group{ nullptr };

		bool PackInGroup(RE::TESObjectREFR* a_ref, void* a_members, bool a_flag)
		{
			if (a_ref && Ungrouped(a_ref)) {
				return false;
			}
			return g_group(a_ref, a_members, a_flag);
		}

		bool InstallGroupHook()
		{
			// The function's first five bytes (mov [rsp+8], rbx) run from a copy, then the rest.
			static constexpr std::array<std::uint8_t, 5> kPrologue{ 0x48, 0x89, 0x5C, 0x24, 0x08 };
			const auto                                    target = GameID::PackInGroup.address();
			if (std::memcmp(reinterpret_cast<const void*>(target), kPrologue.data(), kPrologue.size()) != 0) {
				REX::ERROR("The workshop pack-in group function (ID {}) doesn't start as expected (another mod may hook it); pieces of one pack-in the "
						   "plugin links can become one item",
					GameID::PackInGroup.id());
				return false;
			}
			auto&       trampoline = REL::GetTrampoline();
			auto* const stub = static_cast<std::uint8_t*>(trampoline.allocate(kPrologue.size() + 14));
			std::memcpy(stub, kPrologue.data(), kPrologue.size());
			// jmp qword ptr [rip+0] to the instruction after the copied ones
			stub[5] = 0xFF;
			stub[6] = 0x25;
			std::memset(stub + 7, 0, 4);
			const std::uintptr_t back = target + kPrologue.size();
			std::memcpy(stub + 11, &back, sizeof(back));
			g_group = reinterpret_cast<GroupFn>(stub);
			trampoline.write_jmp<5>(target, &PackInGroup);
			REX::INFO("Pack-in group hook installed (objects the plugin links are single objects to the workshop)");
			return true;
		}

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

		using Place = Settings::Place;
		using PlaceRules = Settings::PlaceRules;

		// Where the workshop in use is, for its rules: a ship (its own workshop, or an object inside a
		// ship), an outpost (a beacon), or a home (player homes and the plugin's decorate workshops).
		Place PlaceOf(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop)
		{
			if (Scanner::IsShipWorkshop(a_workshop) || (a_ref && Engine::InShip(a_ref))) {
				return Place::Ship;
			}
			if (Scanner::IsPlacedWorkshop(a_workshop)) {
				return Place::Home;
			}
			auto* const base = a_workshop ? Engine::BaseObject(a_workshop) : nullptr;
			return base && Engine::FormID(base) == GameID::kOutpostBeaconActivator ? Place::Outpost : Place::Home;
		}

		const PlaceRules& RulesFor(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop)
		{
			return Settings::Get().Rules(PlaceOf(a_ref, a_workshop));
		}

		bool AllowedType(std::uint8_t a_type, const PlaceRules& a_rules)
		{
			namespace T = GameID::FormType;
			switch (a_type) {
			case T::Static:
			case T::StaticCollection:
				return a_rules.statics;
			case T::MovableStatic:
				return a_rules.movableStatics;
			case T::PackIn:
				return a_rules.packIns;
			case T::Furniture:
				return a_rules.furniture;
			case T::Container:
				return a_rules.containers;
			case T::Light:
				return a_rules.lights;
			case T::Door:
				return a_rules.doors || a_rules.loadDoors;  // which of the two: see Refusal
			case T::Activator:
			case T::TalkingActivator:
				return a_rules.activators;
			case T::Terminal:
				return a_rules.terminals;
			case T::Misc:
			case T::Book:
			case T::Armor:
			case T::Weapon:
			case T::Ammo:
			case T::Ingestible:
			case T::Key:
			case T::Note:
			case T::Ingredient:
				return a_rules.looseItems;
			case T::GenericBaseForm:
				return a_rules.generic;
			case T::Flora:
				return a_rules.flora;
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
			// Other workshops (outpost beacons, ship decoration markers) are activators: only with
			// bWorkshops, whatever kind they are.
			const bool otherWorkshop = Engine::HasExtra(a_ref, GameID::kExtraWorkshop);
			if (otherWorkshop && !Settings::Get().workshopObjects) {
				return "a workshop";
			}
			const auto& rules = RulesFor(a_ref, a_workshop);
			if (!rules.objects) {
				return "off in this place";
			}
			// What you built (a reference made in play) is selectable whatever its kind: once the
			// workshop it was built in is removed, only the plugin offers it. Not workshops themselves.
			const bool built = Engine::FormID(a_ref) >= 0xFF000000 && !Engine::HasExtra(a_ref, GameID::kExtraWorkshop) &&
			                   Engine::FormID(base) != Settings::Get().workshopTemplate;
			if (!built && !otherWorkshop && !AllowedType(Engine::FormType(base), rules)) {
				return "kind of object";
			}
			if (!built && Engine::FormType(base) == GameID::FormType::Door && !(Engine::IsLoadDoor(a_ref) ? rules.loadDoors : rules.doors)) {
				return Engine::IsLoadDoor(a_ref) ? "load door" : "door";
			}
			if (Engine::HasExtra(a_ref, GameID::kExtraAliasInstanceArray) && !Settings::Get().questObjects) {
				return "used by a quest";
			}
			if (Engine::LiveOwningWorkshop(a_ref) && Settings::Get().otherWorkshops == 0) {
				return "belongs to another workshop";
			}
			return nullptr;
		}

		// A ship's module or what a module placed, or null: moving these crashed the game. Locked unless
		// bUnlockShipModules (at the player's own risk).
		const char* ShipModuleRisk(RE::TESObjectREFR* a_ref)
		{
			// Ship parts: moving a ship's modules crashed the game (a parked ship's landing gear).
			// Modules carry blueprint snap data and most module forms the SpaceshipFromShipModule keyword.
			if (Engine::HasExtra(a_ref, GameID::kExtraShipBlueprintSnapData) || Engine::HasKeyword(a_ref, GameID::kShipModuleKeyword)) {
				return "part of a ship";
			}
			// What a ship part spawns (a hab's walls, netting, built-in screens and furniture): starting
			// an edit of one crashed the game each time, in the engine's workshop item code as it handled
			// the pack-in the object came from (fixed at its cause in 0.24.0: EditForm.h; the lock stays,
			// with its setting, until that is tested). Those objects carried blueprint part origin data,
			// and the pack-in extras below.
			if (Engine::HasExtra(a_ref, GameID::kExtraBlueprintPartOrigin)) {
				return "part of a ship's structure";
			}
			return nullptr;
		}

		// Why moving an object could crash the game, or null when it can't or the player unlocked it.
		// Such objects can't be picked: E on them shows sLockedMessage, and the workshop never starts
		// editing them. Every lock has a setting that lifts it.
		const char* CrashRisk(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop)
		{
			if (const char* const risk = ShipModuleRisk(a_ref); risk && !Settings::Get().unlockShipModules) {
				return risk;
			}
			// An object a pack-in spawned (one of its group), not the pack-in reference itself, unless
			// the place's rules allow those (bPackInPieces).
			auto* const        base = Engine::BaseObject(a_ref);
			const std::uint8_t type = base ? Engine::FormType(base) : std::uint8_t{ 0 };
			if (type != GameID::FormType::PackIn && !RulesFor(a_ref, a_workshop).packInPieces &&
				(Engine::HasExtra(a_ref, GameID::kExtraSourcePackIn) || Engine::HasExtra(a_ref, GameID::kExtraGroupedPackin))) {
				return "part of a pack-in";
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

		// Objects shown locked in the current workshop session (form ID -> why), and when the last
		// notification for one was shown. The pick filter runs on job threads, the menu's actions
		// elsewhere: guarded.
		std::mutex                                     g_lockedLock;
		std::unordered_map<std::uint32_t, const char*> g_locked;
		std::uint32_t                                  g_lockedFor{ 0 };  // the workshop

		std::optional<std::chrono::steady_clock::time_point> g_lastNotice;
		std::uint32_t                                        g_lastNoticeFor{ 0 };

		// The reason an object is locked in the workshop in use, or null.
		const char* LockedReason(const RE::TESObjectREFR* a_ref)
		{
			auto* const workshop = a_ref ? Engine::WorkshopInUse() : nullptr;
			if (!workshop) {
				return nullptr;
			}
			std::scoped_lock lock(g_lockedLock);
			if (g_lockedFor != Engine::FormID(workshop)) {
				return nullptr;  // locked in an earlier workshop session
			}
			const auto it = g_locked.find(Engine::FormID(a_ref));
			return it != g_locked.end() ? it->second : nullptr;
		}

		// A crash risk the pick filter met: never pickable. Accepting it without making it the
		// workshop's object only moved the aim: the menu kept the object selected before it (its
		// label, and the target of delete), while it offered the actions of the locked one. Noted for
		// the session (the menu's action list and the action guards below).
		void Lock(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_workshop, const char* a_why)
		{
			bool added = false;
			bool newWorkshop = false;
			{
				std::scoped_lock lock(g_lockedLock);
				const auto       workshopID = Engine::FormID(a_workshop);
				if (g_lockedFor != workshopID || g_locked.size() > 2048) {
					newWorkshop = g_lockedFor != workshopID;
					g_locked.clear();
					g_lockedFor = workshopID;
				}
				added = g_locked.emplace(Engine::FormID(a_ref), a_why).second;
			}
			if (added && Debug()) {
				if (newWorkshop) {
					REX::INFO("Workshop {:08X}: ship workshop {}; game ship test for it: {} ({})", Engine::FormID(a_workshop),
						Scanner::IsShipWorkshop(a_workshop), Engine::InShip(a_workshop), Engine::ShipTestInfo(a_workshop));
				}
				REX::INFO("Locked (not selectable: {}): {}", a_why, Describe(a_ref));
			}
		}

		// The notification for a refused action (sLockedMessage), once per press: repeats of the same
		// action on the same object within 1.5 s don't queue more.
		void Notice(std::uint32_t a_formID)
		{
			{
				std::scoped_lock lock(g_lockedLock);
				const auto       now = std::chrono::steady_clock::now();
				if (g_lastNotice && g_lastNoticeFor == a_formID && now - *g_lastNotice < std::chrono::milliseconds(1500)) {
					return;
				}
				g_lastNotice = now;
				g_lastNoticeFor = a_formID;
			}
			const auto text = Engine::Translate(Settings::Get().lockedMessage);
			if (!text.empty()) {
				Engine::Notify(text.c_str());
			}
		}

		// E on a locked object: nothing happens but the notification.
		void RefuseEdit(RE::TESObjectREFR* a_ref, const char* a_why, const char* a_what)
		{
			auto* const base = Engine::BaseObject(a_ref);
			REX::INFO("Refused {} on {:08X} (base {:08X}, type {:#04X}): {}", a_what, Engine::FormID(a_ref), base ? Engine::FormID(base) : 0,
				base ? Engine::FormType(base) : 0, a_why);
			if (Debug()) {
				REX::INFO("  {}", Describe(a_ref));
			}
			Notice(Engine::FormID(a_ref));
		}

		bool Moved(const Adopted& a_entry, const RE::TESObjectREFR* a_ref)
		{
			const auto p = Engine::Position(a_ref);
			const auto a = Engine::Angle(a_ref);
			const auto differs = [](float x, float y, float eps) { return std::fabs(x - y) > eps; };
			return differs(p.x, a_entry.position.x, 0.01F) || differs(p.y, a_entry.position.y, 0.01F) || differs(p.z, a_entry.position.z, 0.01F) ||
			       differs(a.x, a_entry.angle.x, 0.001F) || differs(a.y, a_entry.angle.y, 0.001F) || differs(a.z, a_entry.angle.z, 0.001F);
		}

		// Back to the workshop it was linked to before (another one, a removed one, or none). Callers
		// hold g_adoptedLock.
		void GiveBack(const Adopted& a_entry, RE::TESObjectREFR* a_ref, const char* a_why)
		{
			auto* const previous = a_entry.previousID ? reinterpret_cast<RE::TESObjectREFR*>(Engine::LookupForm(a_entry.previousID)) : nullptr;
			Engine::SetOwningWorkshop(a_ref, previous);
			if (a_entry.borrowed) {
				REX::INFO("Gave {:08X} back to workshop {:08X} ({})", a_entry.formID, a_entry.previousID, a_why);
			} else if (Debug()) {
				REX::INFO("Released {:08X}: {}", a_entry.formID, a_why);
			}
		}

		// The object as the plugin linked it, or null if it's gone or linked otherwise since.
		RE::TESObjectREFR* StillAdopted(const Adopted& a_entry)
		{
			auto* const form = Engine::LookupForm(a_entry.formID);
			if (!form || Engine::FormType(form) != GameID::FormType::Reference) {
				return nullptr;
			}
			auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(form);
			if (Engine::IsDeleted(ref)) {
				return nullptr;  // stored or gone
			}
			auto* const owner = Engine::OwningWorkshop(ref);
			return owner && Engine::FormID(owner) == a_entry.workshopID ? ref : nullptr;
		}

		// A workshop session ended (workshop mode left, or another workshop's started): what was
		// borrowed goes back, moved or not; what you didn't move is released (bReleaseUnmoved). Callers
		// hold g_adoptedLock.
		void EndSession(std::uint32_t a_workshopID)
		{
			std::erase_if(g_adopted, [&](const Adopted& a_entry) {
				if (a_entry.workshopID != a_workshopID) {
					return false;
				}
				if (auto* const ref = StillAdopted(a_entry)) {
					const bool moved = Moved(a_entry, ref);
					if (a_entry.borrowed) {
						GiveBack(a_entry, ref, moved ? "moved; workshop mode ended" : "workshop mode ended");
					} else if (!moved && Settings::Get().releaseUnmoved) {
						GiveBack(a_entry, ref, "not moved; workshop mode ended");
					}
				}
				return true;
			});
		}

		// Ends the sessions of workshops other than the one in use (if the per-frame update didn't run),
		// as EndSession does.
		void EndStaleSessions(RE::TESObjectREFR* a_workshop)
		{
			const auto                 current = Engine::FormID(a_workshop);
			std::scoped_lock           lock(g_adoptedLock);
			std::vector<std::uint32_t> ended;
			for (const auto& entry : g_adopted) {
				if (entry.workshopID != current && std::ranges::find(ended, entry.workshopID) == ended.end()) {
					ended.push_back(entry.workshopID);
				}
			}
			for (const auto id : ended) {
				EndSession(id);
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

		bool IsMove(std::uint32_t a_action)
		{
			return a_action == GameID::kActionMove || a_action == GameID::kActionMoveItem || a_action == GameID::kActionMoveItemAlt;
		}

		// The door key (bOpenDoors) opens and closes doors in workshop mode.
		bool DoorKeyOn()
		{
			const auto& s = Settings::Get();
			return s.enabled && s.openDoors;
		}

		bool IsDoor(RE::TESObjectREFR* a_ref)
		{
			auto* const base = a_ref ? Engine::BaseObject(a_ref) : nullptr;
			return base && Engine::FormType(base) == GameID::FormType::Door;
		}

		std::uint8_t OpenState(RE::TESObjectREFR* a_ref)
		{
			static REL::Relocation<std::uint8_t (*)(RE::TESObjectREFR*)> openState{ GameID::GetOpenState };
			return a_ref ? openState(a_ref) : std::uint8_t{ 0 };
		}

		// Debug log of each action the workshop menu sends (E and the other buttons), with the object
		// you aim at; for a move, everything known about the object (Describe), logged before the game
		// acts on it, so a crash log's last line names what was moved.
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
			if (IsMove(action)) {
				REX::INFO("Move attempt (action {:#x}): {}", action, Describe(ref.get()));
				return;
			}
			auto* const base = Engine::BaseObject(ref.get());
			REX::INFO("Action {:#x} on {:08X} (base {:08X}, type {:#04X}): movable {}, openable door {}", action, Engine::FormID(ref.get()),
				base ? Engine::FormID(base) : 0, base ? Engine::FormType(base) : 0, isItem(ref.get()),
				g_openableDoor ? g_openableDoor(ref.get()) : false);
		}

		// Whether a_handle is the item of the object you aim at: the engine's current item comes from
		// the aimed-at object when that object is a workshop item (the pick, ID 121611, sets it from its
		// item-table entry; for an object without one it keeps the previous item, which delete must not
		// remove).
		bool ItemOfAimed(RE::TESObjectREFR* a_aimed, std::uint32_t a_handle)
		{
			static REL::Relocation<RefTest> isItem{ GameID::IsWorkshopItem };
			if (!a_aimed || !isItem(a_aimed)) {
				return false;
			}
			static REL::Relocation<void**> current{ GameID::CurrentItem };
			auto* const item = *current;
			if (!item) {
				return false;
			}
			using GetHandle = std::uint32_t* (*)(void* a_item, std::uint32_t* a_out);
			const auto    getHandle = reinterpret_cast<GetHandle>((*reinterpret_cast<std::uintptr_t* const*>(item))[8]);
			std::uint32_t handle = 0;
			getHandle(item, &handle);
			return handle == a_handle;
		}

		// Set when the door key acted while the menu saw the key (a hold, or no key hook): the move the
		// key sends is dropped.
		std::optional<std::chrono::steady_clock::time_point> g_dropMove;

		std::uint64_t ActionReceived(void* a_event)
		{
			LogAction(a_event);
			if (a_event && g_dropMove) {
				const auto action = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(a_event) + GameID::Offset::MenuAction);
				const bool move = action == GameID::kActionMove || action == GameID::kActionMoveItem || action == GameID::kActionMoveItemAlt;
				const bool recent = std::chrono::steady_clock::now() - *g_dropMove < std::chrono::seconds(3);
				// Only a move of the door you aim at: on a door E doesn't move, no move follows, and the
				// next move of something else must go through.
				static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
				const auto                             aimed = Engine::FromHandle(*pickHandle);
				if (move || !aimed || !IsDoor(aimed.get())) {
					g_dropMove.reset();
				}
				if (move && aimed && IsDoor(aimed.get())) {
					if (recent) {
						if (Debug()) {
							REX::INFO("Dropped action {:#x}: the door key opened or closed the door", action);
						}
						return 0;
					}
				}
			}
			if (a_event) {
				const auto action = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(a_event) + GameID::Offset::MenuAction);
				static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
				const auto                             aimed = Engine::FromHandle(*pickHandle);
				// A move of a locked object: dropped before the menu starts editing it (ID 121800 would post
				// EditItemEvent), with the notification instead. Otherwise the edit of the object you aim at
				// starts: the history notes where it was.
				if (IsMove(action)) {
					if (const auto* why = LockedReason(aimed.get())) {
						RefuseEdit(aimed.get(), why, "move");
						return 0;
					}
					if (aimed) {
						History::EditStarting(aimed.get());
					}
				}
				// Delete acts on the menu's selected object, the engine's current item, which isn't always
				// the one you aim at (the actions you see are the aimed-at object's): dropped unless it is
				// the aimed-at object, or the item the aimed-at object is part of (a pack-in: most built
				// decorations, structures and storage, whose item is the pack-in's own reference).
				if (action == GameID::kActionDelete) {
					const auto* const owner = *reinterpret_cast<const std::uintptr_t* const*>(a_event);
					const auto        selectedHandle = owner ? *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(owner) + GameID::Offset::MenuSelectedHandle) : 0U;
					const auto        selected = Engine::FromHandle(selectedHandle);
					const bool        other = selected && (!aimed || selected.get() != aimed.get());
					const bool        partOf = other && ItemOfAimed(aimed.get(), selectedHandle);
					const char*       why = nullptr;
					if (other && !partOf) {
						why = "the menu's selected object is not the one you aim at";
					} else if (selected) {
						why = LockedReason(selected.get());
					}
					if (partOf && !why && Debug()) {
						REX::INFO("Delete of pack-in {:08X} \"{}\" (aiming at its piece {:08X})", Engine::FormID(selected.get()),
							Engine::DisplayName(selected.get()), Engine::FormID(aimed.get()));
					}
					if (why) {
						REX::INFO("Refused delete of {}: {}; aiming at {}", selected ? std::format("{:08X} \"{}\"", Engine::FormID(selected.get()), Engine::DisplayName(selected.get())) : "nothing",
							why, aimed ? std::format("{:08X}", Engine::FormID(aimed.get())) : "nothing");
						Notice(selected ? Engine::FormID(selected.get()) : 0);
						return 0;
					}
				}
			}
			return g_actionHandler(a_event);
		}

		// A door linked to a workshop (one the plugin made selectable, or one you built), with that
		// kind of door selectable where the workshop in use is.
		bool MovableDoor(RE::TESObjectREFR* a_ref)
		{
			const auto& s = Settings::Get();
			if (!a_ref || !s.enabled || !s.selectAnyObject) {
				return false;
			}
			auto* const base = Engine::BaseObject(a_ref);
			if (!base || Engine::FormType(base) != GameID::FormType::Door || !Engine::LiveOwningWorkshop(a_ref)) {
				return false;
			}
			const auto& rules = RulesFor(a_ref, Engine::WorkshopInUse());
			return rules.objects && (Engine::IsLoadDoor(a_ref) ? rules.loadDoors : rules.doors);
		}

		// The menu offers "open" for doors that open in place, and "open" takes E. With the door key no
		// door is openable to the menu (its action list and its label: E then moves the doors you can
		// move, and says nothing on the others); without it, a movable door isn't. Other objects the
		// game lets you activate in workshop mode keep it.
		bool OpenableInMenu(RE::TESObjectREFR* a_ref)
		{
			const bool openable = g_openableDoor(a_ref);
			LogMenuObject(a_ref, openable);
			if (openable && DoorKeyOn() && IsDoor(a_ref)) {
				return false;
			}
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
			// A locked object offers E (move), which the plugin refuses with the notification; a door
			// keeps opening.
			if (LockedReason(ref.get())) {
				if ((flags & (GameID::kActionMove | GameID::kActionMoveItem | GameID::kActionMoveItemAlt | GameID::kActionOpen)) == 0) {
					flags |= GameID::kActionMove;
				}
				return flags;
			}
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
			const auto&                     s = Settings::Get();
			if (!(accepted && isItem(a_ref)) && s.enabled && s.selectAnyObject) {
				// Already linked to this workshop (the item test can still say no): not linked again.
				const bool        linkedHere = Engine::OwningWorkshop(a_ref) == workshop;
				const char* const why = linkedHere ? nullptr : Refusal(a_ref, workshop);
				const char* const risk = CrashRisk(a_ref, workshop);
				if (risk && (accepted || !why)) {
					// Whether the game accepted it or the plugin would link it: not pickable.
					Lock(a_ref, workshop, risk);
					accepted = false;
				} else if (why) {
					LogRefusal(a_ref, why);
				} else if (!linkedHere) {
					auto* const previous = Engine::OwningWorkshop(a_ref);
					const bool  ofAnother = previous && !Engine::IsDeleted(previous);  // a live workshop's item (Refusal allowed it)
					const bool  borrowed = ofAnother && s.otherWorkshops == 1;
					// Noted before the rebuild, so the table holds it as a single object (PackInGroup).
					NoteLinked(Engine::FormID(a_ref), Engine::FormID(workshop));
					Engine::SetOwningWorkshop(a_ref, workshop);
					Engine::RebuildItemTable(workshop);
					accepted = g_filter(a_unused, a_engine, a_ref, a_unused2);
					auto* const base = Engine::BaseObject(a_ref);
					REX::INFO("Made {:08X} (base {:08X}, type {:#04X}) an item of workshop {:08X}: {}", Engine::FormID(a_ref),
						Engine::FormID(base), Engine::FormType(base), Engine::FormID(workshop),
						accepted ? "selectable" : "still not selectable");
					if (ofAnother) {
						REX::INFO("  {} workshop {:08X}", borrowed ? "borrowed from" : "taken from (iOtherWorkshops = 2)", Engine::FormID(previous));
					}
					if (Engine::HasExtra(a_ref, GameID::kExtraAliasInstanceArray)) {
						REX::INFO("  used by a quest (bQuestObjects)");
					}
					if (const char* const unlocked = ShipModuleRisk(a_ref)) {
						// Only reached with bUnlockShipModules: in the log for crash reports.
						REX::INFO("  unlocked by bUnlockShipModules ({}); extra data {}", unlocked, Engine::ExtraTypes(a_ref));
					} else if (Debug() && (Engine::InShip(a_ref) || Scanner::IsShipWorkshop(workshop))) {
						REX::INFO("  in a ship; extra data {}", Engine::ExtraTypes(a_ref));
					}
					if (s.releaseUnmoved || borrowed) {
						std::scoped_lock lock(g_adoptedLock);
						g_adopted.push_back({ Engine::FormID(a_ref), Engine::FormID(workshop), previous ? Engine::FormID(previous) : 0,
							Engine::Position(a_ref), Engine::Angle(a_ref), borrowed });
					}
				}
			}

			// A door the door key can open or close, refused here or by the game (a lock or crash risk,
			// a quest, the place's rules, or an activation block such as a terminal's): pickable all the
			// same, without making it the workshop's object, so the key reaches it. E stays a move only
			// where the door can be moved (a locked one gets the refusal message). As with any object
			// the game accepts without it being an item, the menu's delete target stays the object
			// selected before; the delete guard above refuses that.
			// Not load doors, which the game never picks (they don't open in place), and not the open
			// state: the filter runs on job threads, and that reads the door's animation graph (the menu
			// tick asks it, for the button).
			if (!accepted && DoorKeyOn() && IsDoor(a_ref) && !Engine::IsLoadDoor(a_ref) && a_ref != Engine::GetPlayer() &&
				!Engine::IsDeleted(a_ref) && !Engine::IsDisabled(a_ref)) {
				accepted = true;
			}

			if (accepted && !g_passSkipped && AimPastHeld()) {
				g_passSkipped = true;
				accepted = false;
				if (Debug()) {
					REX::INFO("Aimed past {:08X} (iPickThroughKey held)", Engine::FormID(a_ref));
				}
			}
			if (++g_calls % 30 == 0) {
				EndStaleSessions(workshop);
			}
			return accepted;
		}
	}

	namespace
	{
		// The game highlights the object you aim at, and takes its item as the current item (the
		// menu's label, its actions and the delete target), only when the pick changes (ID 121611),
		// and only if the object's item-table entry is active (ID 121749). A table rebuild (for each
		// object the plugin makes an item) leaves every entry inactive for a moment, so the object
		// picked right then kept no highlight and the previous object's label or actions until you
		// aimed elsewhere and back. Here, once the entry of an object picked while inactive becomes
		// active, the pick is cleared, so the game picks it again on the next frame, this time whole.
		void Repick(RE::TESObjectREFR* a_workshop)
		{
			static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
			static REL::Relocation<RefTest>        isItem{ GameID::IsWorkshopItem };
			static std::uint32_t                   seen{ 0 };
			static bool                            waiting{ false };
			static std::chrono::steady_clock::time_point since;

			const auto handle = *pickHandle;
			const auto now = std::chrono::steady_clock::now();
			if (handle != seen) {
				seen = handle;
				const auto ref = Engine::FromHandle(handle);
				if (ref && Debug()) {
					static REL::Relocation<RefTest> inTable{ GameID::InItemTable };
					auto* const                     base = Engine::BaseObject(ref.get());
					REX::INFO("Pick: {:08X} \"{}\" (base {:08X}, type {:#04X}): workshop's {}, item test {}, in item table {}, linked by the plugin {}, single {}",
						Engine::FormID(ref.get()), Engine::DisplayName(ref.get()), base ? Engine::FormID(base) : 0, base ? Engine::FormType(base) : 0,
						Engine::OwningWorkshop(ref.get()) == a_workshop, isItem(ref.get()), inTable(ref.get()),
						LinkedThisSession(Engine::FormID(ref.get()), Engine::FormID(a_workshop)), Ungrouped(ref.get()));
				}
				// Linked to the workshop in use (the game's own items too, after a rebuild), not active.
				waiting = ref && Engine::OwningWorkshop(ref.get()) == a_workshop && !isItem(ref.get());
				since = now;
				return;
			}
			if (!waiting) {
				return;
			}
			const auto ref = Engine::FromHandle(handle);
			if (!ref || now - since > std::chrono::seconds(3)) {
				waiting = false;  // gone, or never becomes an item (some linked objects don't)
				return;
			}
			if (!isItem(ref.get())) {
				return;
			}
			waiting = false;
			seen = Engine::InvalidHandle();
			*pickHandle = Engine::InvalidHandle();
			if (Debug()) {
				REX::INFO("Picked {:08X} again: its item became active {} ms after it was picked", Engine::FormID(ref.get()),
					std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count());
			}
		}
	}

	void Update()
	{
		static std::uint32_t session{ 0 };
		auto* const          workshop = Engine::WorkshopInUse();
		const auto           current = workshop ? Engine::FormID(workshop) : 0;
		if (workshop) {
			Repick(workshop);
		}
		if (current == session) {
			return;
		}
		if (session) {
			std::scoped_lock lock(g_adoptedLock);
			EndSession(session);
		}
		ForgetLinked();
		session = current;
	}

	bool Install()
	{
		if (!IsCallTo(GameID::kPickFilter, GameID::PickFilter)) {
			return false;
		}
		g_filter = reinterpret_cast<Filter>(GameID::PickFilter.address());
		REL::GetTrampoline().write_call<5>(Address(GameID::kPickFilter), &PickFilter);
		REX::INFO("Selection hook installed");
		InstallGroupHook();

		// Without these, the aim-past key does nothing.
		if (IsCallTo(GameID::kPickUpdateHit, GameID::PickUpdate) && IsCallTo(GameID::kPickUpdateNone, GameID::PickUpdate)) {
			g_pickUpdate = reinterpret_cast<PickUpdateFn>(GameID::PickUpdate.address());
			REL::GetTrampoline().write_call<5>(Address(GameID::kPickUpdateHit), &PickPassEnd);
			REL::GetTrampoline().write_call<5>(Address(GameID::kPickUpdateNone), &PickPassEnd);
			REX::INFO("Pick pass hooks installed (aim past the first object)");
		}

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

			// For the door key (dropping the move the key sends when the menu saw it) and the detailed log.
			// In whatever the settings say, as the door key can be switched on in play (OSF Settings); otherwise it only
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

	bool AimedAtDoor()
	{
		static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
		const auto ref = Engine::FromHandle(*pickHandle);
		return ref && IsDoor(ref.get());
	}

	std::uint8_t AimedDoorState()
	{
		static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
		const auto ref = Engine::FromHandle(*pickHandle);
		return ref && IsDoor(ref.get()) ? OpenState(ref.get()) : std::uint8_t{ 0 };
	}

	void ToggleAimedDoor()
	{
		static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
		const auto ref = Engine::FromHandle(*pickHandle);
		if (!ref || !IsDoor(ref.get())) {
			return;
		}
		const auto state = OpenState(ref.get());
		if (state == 0) {
			return;
		}
		// Papyrus ObjectReference.SetOpen: reads only the reference and the bool.
		using SetOpen = void (*)(void* a_vm, std::uint32_t a_stackID, RE::TESObjectREFR* a_ref, bool a_open);
		static REL::Relocation<SetOpen> setOpen{ GameID::SetOpen };
		const bool                      open = state != 1 && state != 2;
		REX::INFO("Door key: {} {:08X} (open state {}){}", open ? "opening" : "closing", Engine::FormID(ref.get()), state,
			g_openableDoor && !g_openableDoor(ref.get()) ? "; the game doesn't let it open here (an activation block)" : "");
		setOpen(nullptr, 0, ref.get(), open);
	}

	void DropNextMove() { g_dropMove = std::chrono::steady_clock::now(); }

	std::string Describe(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return "nothing";
		}
		static REL::Relocation<RefTest> isItem{ GameID::IsWorkshopItem };
		auto* const                     base = Engine::BaseObject(a_ref);
		const std::uint8_t              type = base ? Engine::FormType(base) : std::uint8_t{ 0 };
		const auto                      position = Engine::Position(a_ref);
		auto* const                     workshop = Engine::WorkshopInUse();
		auto* const                     owner = Engine::OwningWorkshop(a_ref);
		auto* const                     standsOn = Engine::LinkedRef(a_ref, GameID::kStackedItemParentKeyword);
		const auto                      stacked = Engine::LinkedChildren(a_ref, GameID::kStackedItemParentKeyword).size();
		const char* const               lockedRisk = workshop ? CrashRisk(a_ref, workshop) : nullptr;
		const char* const               unlockedRisk = lockedRisk ? nullptr : ShipModuleRisk(a_ref);
		const auto                      risk = lockedRisk ? std::string(lockedRisk) : unlockedRisk ? std::format("{} (unlocked)", unlockedRisk) : std::string("none");
		const char* const               locked = LockedReason(a_ref);
		return std::format(
			"{:08X} \"{}\" (base {:08X}, type {:#04x} {}); at ({:.0f}, {:.0f}, {:.0f}); {}; in a ship {}; workshop in use {:08X} (a ship's {}; {} rules); "
			"blueprint snap data {}, ship module keyword {}, quest alias {}; workshop item of {:08X} (the workshop's item {}); stands on {:08X}; "
			"{} stacked on it; extra data {}; crash risk: {}; locked: {}",
			Engine::FormID(a_ref), Engine::DisplayName(a_ref), base ? Engine::FormID(base) : 0, type, Engine::FormTypeName(type), position.x,
			position.y, position.z, Engine::ShipTestInfo(a_ref), Engine::InShip(a_ref), workshop ? Engine::FormID(workshop) : 0,
			workshop && Scanner::IsShipWorkshop(workshop), Settings::Name(PlaceOf(a_ref, workshop)), Engine::HasExtra(a_ref, GameID::kExtraShipBlueprintSnapData),
			Engine::HasKeyword(a_ref, GameID::kShipModuleKeyword), Engine::HasExtra(a_ref, GameID::kExtraAliasInstanceArray),
			owner ? Engine::FormID(owner) : 0, isItem(a_ref), standsOn ? Engine::FormID(standsOn) : 0, stacked, Engine::ExtraTypes(a_ref),
			risk, locked ? "yes" : "no");
	}
}
