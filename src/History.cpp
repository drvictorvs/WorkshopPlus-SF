#include "History.h"

#include "Engine.h"
#include "GameIDs.h"
#include "MenuButton.h"
#include "Settings.h"

namespace WSA::History
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using Value = RE::Scaleform::GFx::Value;

		// MenuControls::PerformInputProcessing, slot 1 of its vtable.
		const REL::ID& kMenuControlsInput = RE::ID::MenuControls::PerformInputProcessing;

		constexpr std::size_t kMaxEntries = 200;
		constexpr std::size_t kMaxStacked = 64;
		constexpr std::size_t kMaxEvents = 512;  // per frame; more are dropped (logged)

		bool Debug() { return Settings::Get().debugLog; }

		// Where an object is and what it stands on.
		struct Pose
		{
			Engine::Vec3  position;
			Engine::Vec3  angle;
			std::uint32_t parent{ 0 };  // form ID of what it stands on (stacked-item link), or 0
		};

		struct Object
		{
			std::uint32_t formID{ 0 };
			Pose          before;
			Pose          after;
		};

		enum class Kind
		{
			Move,     // undo and redo
			Build,    // undo (refunded removal); not redone yet
			Remove,   // listed only
			Replace,  // listed only: removed and built in the same frame (a variant change)
		};

		struct Entry
		{
			std::uint64_t       id{ 0 };
			Kind                kind{ Kind::Move };
			bool                done{ true };  // false: undone
			std::string         label;
			std::vector<Object> objects;
		};

		bool CanUndo(const Entry& a_entry) { return a_entry.kind == Kind::Move || a_entry.kind == Kind::Build; }
		bool CanRedo(const Entry& a_entry) { return a_entry.kind == Kind::Move; }

		// The edit in progress: the item and what was stacked on it, where they were.
		struct Pending
		{
			std::vector<Object> objects;
			Clock::time_point   startedAt;
			bool                busySeen{ false };  // the engine left its rest for this edit
		};

		// An undo of building, waiting for the game's removal (it may ask first).
		struct Awaiting
		{
			std::uint64_t     entry{ 0 };
			std::uint32_t     formID{ 0 };
			Clock::time_point since;
		};

		std::mutex               g_lock;
		std::vector<Entry>       g_entries;
		std::uint64_t            g_nextID{ 1 };
		std::optional<Pending>   g_pending;
		std::optional<Awaiting>  g_awaiting;
		std::unordered_set<std::uint32_t> g_undoRemovals;  // removals the plugin asked for (this session)
		void*                    g_service{ nullptr };  // the workshop engine (BSService), whose state says when it rests
		std::uint32_t            g_workshop{ 0 };  // the workshop the history is for

		RE::TESObjectREFR* Ref(std::uint32_t a_formID)
		{
			auto* const form = a_formID ? Engine::LookupForm(a_formID) : nullptr;
			if (!form || Engine::FormType(form) != GameID::FormType::Reference) {
				return nullptr;
			}
			auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(form);
			return !Engine::IsDeleted(ref) ? ref : nullptr;
		}

		// Still in the world: there, not deleted or disabled.
		bool Present(std::uint32_t a_formID)
		{
			auto* const ref = Ref(a_formID);
			return ref && !Engine::IsDisabled(ref);
		}

		bool AnyPresent(const Entry& a_entry)
		{
			return std::ranges::any_of(a_entry.objects, [](const Object& o) { return Present(o.formID); });
		}

		Pose PoseOf(const RE::TESObjectREFR* a_ref)
		{
			auto* const parent = Engine::LinkedRef(a_ref, GameID::kStackedItemParentKeyword);
			return { Engine::Position(a_ref), Engine::Angle(a_ref), parent ? Engine::FormID(parent) : 0 };
		}

		bool SamePose(const Pose& a_lhs, const Pose& a_rhs)
		{
			const auto near = [](const Engine::Vec3& a, const Engine::Vec3& b, float eps) {
				return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.z - b.z) <= eps;
			};
			return near(a_lhs.position, a_rhs.position, 0.01F) && near(a_lhs.angle, a_rhs.angle, 0.001F) && a_lhs.parent == a_rhs.parent;
		}

		// The item and everything stacked on it, recursively.
		std::vector<Object> Snapshot(RE::TESObjectREFR* a_item)
		{
			std::vector<Object>             objects;
			std::vector<std::uint32_t>      seen;
			std::vector<RE::TESObjectREFR*> queue{ a_item };
			std::vector<Engine::RefPtr>     held;
			while (!queue.empty() && objects.size() < kMaxStacked) {
				auto* const ref = queue.back();
				queue.pop_back();
				const auto id = Engine::FormID(ref);
				if (std::ranges::find(seen, id) != seen.end()) {
					continue;
				}
				seen.push_back(id);
				Object object;
				object.formID = id;
				object.before = PoseOf(ref);
				objects.push_back(object);
				for (const auto handle : Engine::LinkedChildren(ref, GameID::kStackedItemParentKeyword)) {
					auto child = Engine::FromHandle(handle);
					if (child) {
						queue.push_back(child.get());
						held.push_back(std::move(child));
					}
				}
			}
			return objects;
		}

		// "<verb> <name> [form ID]", with "(+n)" for the others. The name is the one noted when the
		// event came (an object removed since has none to read), else the display name, else the base.
		std::string Label(const char* a_verbKey, std::uint32_t a_formID, std::string a_name, std::uint32_t a_base, std::size_t a_others)
		{
			if (a_name.empty()) {
				if (auto* const ref = Ref(a_formID)) {
					a_name = Engine::DisplayName(ref);
					if (!a_base) {
						auto* const base = Engine::BaseObject(ref);
						a_base = base ? Engine::FormID(base) : 0;
					}
				}
			}
			if (a_name.empty()) {
				a_name = a_base ? std::format("object {:08X}", a_base) : "object";
			}
			auto label = std::format("{} {} [{:08X}]", Engine::Translate(a_verbKey), a_name, a_formID);
			if (a_others) {
				label += std::format(" (+{})", a_others);
			}
			return label;
		}

		// Whether the engine is at rest: StateIdle outside workshop mode, StateInspect in it (between
		// actions). Every other state is busy with an action (placing, snapping, waiting for 3D...).
		bool Resting()
		{
			if (!g_service) {
				return false;
			}
			static REL::Relocation<std::uintptr_t> idle{ GameID::StateIdleVtable };
			static REL::Relocation<std::uintptr_t> inspect{ GameID::StateInspectVtable };
			const auto* state = *reinterpret_cast<void* const*>(reinterpret_cast<std::uintptr_t>(g_service) + GameID::Offset::ServiceState);
			if (!state) {
				return false;
			}
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(state);
			return vtable == idle.address() || vtable == inspect.address();
		}

		std::uintptr_t StateVtable()
		{
			if (!g_service) {
				return 0;
			}
			const auto* state = *reinterpret_cast<void* const*>(reinterpret_cast<std::uintptr_t>(g_service) + GameID::Offset::ServiceState);
			return state ? *reinterpret_cast<const std::uintptr_t*>(state) : 0;
		}

		// --- The workshop's item events -------------------------------------------------------------

		// What an event said, noted when it came (the object may be gone by the next frame).
		struct ItemEvent
		{
			enum class Type
			{
				Placed,
				Moved,
				Removed
			};
			Type          type{ Type::Placed };
			std::uint32_t workshop{ 0 };
			std::uint32_t formID{ 0 };
			std::uint32_t base{ 0 };
			Pose          pose;
			std::string   name;
		};

		std::mutex             g_eventLock;  // only the events (the sinks never take g_lock)
		std::vector<ItemEvent> g_events;
		std::size_t            g_droppedEvents{ 0 };
		std::atomic<bool>      g_listening{ false };  // history on and in workshop mode

		void Note(ItemEvent::Type a_type, const RE::TESObjectREFR* a_workshop, RE::TESObjectREFR* a_item)
		{
			if (!g_listening.load() || !a_item) {
				return;
			}
			ItemEvent event;
			event.type = a_type;
			event.workshop = a_workshop ? Engine::FormID(a_workshop) : 0;
			event.formID = Engine::FormID(a_item);
			auto* const base = Engine::BaseObject(a_item);
			event.base = base ? Engine::FormID(base) : 0;
			event.pose = PoseOf(a_item);
			if (a_type != ItemEvent::Type::Moved) {
				event.name = Engine::DisplayName(a_item);
			}
			std::scoped_lock lock(g_eventLock);
			if (g_events.size() >= kMaxEvents) {
				++g_droppedEvents;
				return;
			}
			g_events.push_back(std::move(event));
		}

		class PlacedSink : public RE::BSTEventSink<RE::Workshop::ItemPlacedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::Workshop::ItemPlacedEvent& a_event, RE::BSTEventSource<RE::Workshop::ItemPlacedEvent>*) override
			{
				Note(ItemEvent::Type::Placed, a_event.workshop.get(), a_event.item.get());
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class MovedSink : public RE::BSTEventSink<RE::Workshop::ItemMovedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::Workshop::ItemMovedEvent& a_event, RE::BSTEventSource<RE::Workshop::ItemMovedEvent>*) override
			{
				Note(ItemEvent::Type::Moved, a_event.workshop.get(), a_event.item.get());
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class RemovedSink : public RE::BSTEventSink<RE::Workshop::ItemRemovedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::Workshop::ItemRemovedEvent& a_event, RE::BSTEventSource<RE::Workshop::ItemRemovedEvent>*) override
			{
				Note(ItemEvent::Type::Removed, a_event.workshop.get(), a_event.item.get());
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		template <class Event, class Sink>
		bool Listen(const RE::BSTEventSourceBinding<Event>& a_binding, const char* a_name)
		{
			auto* const source = a_binding.Get();
			if (!a_binding.Matches(source)) {
				REX::ERROR("History: the {} event source (ID {}) is not the expected one", a_name, a_binding.GetGetterID().id());
				return false;
			}
			static Sink sink;  // never unregistered: lives as long as the game
			source->RegisterSink(&sink);
			return true;
		}

		// --- Entries ---------------------------------------------------------------------------------

		Entry* FindEntry(std::uint64_t a_id)
		{
			const auto it = std::ranges::find(g_entries, a_id, &Entry::id);
			return it != g_entries.end() ? &*it : nullptr;
		}

		// A new action: what could be redone goes (undone entries), the action is added at the end.
		void Add(Entry a_entry)
		{
			std::erase_if(g_entries, [](const Entry& e) { return !e.done; });
			a_entry.id = g_nextID++;
			a_entry.done = true;
			REX::INFO("History: {}", a_entry.label);
			g_entries.push_back(std::move(a_entry));
			if (g_entries.size() > kMaxEntries) {
				g_entries.erase(g_entries.begin());
			}
		}

		// --- Edits (moves) ---------------------------------------------------------------------------

		void Record(const char* a_when);

		// An edit starts on a_ref: note where it and what stands on it are. Callers hold g_lock.
		void Begin(RE::TESObjectREFR* a_ref)
		{
			// A new edit means the last one is over, however it ended: keep it if it moved anything.
			Record("before the next edit");
			if (a_ref && !Engine::IsDeleted(a_ref)) {
				g_pending = Pending{ Snapshot(a_ref), Clock::now() };
				if (Debug()) {
					REX::INFO("History: edit started on {:08X} ({} object(s) with what stands on it)", Engine::FormID(a_ref), g_pending->objects.size());
				}
			}
		}

		// The edit in progress goes into the history if it moved anything (a cancelled edit puts the
		// object back, so it records nothing). Callers hold g_lock.
		void Record(const char* a_when)
		{
			if (!g_pending) {
				return;
			}
			Entry entry;
			entry.kind = Kind::Move;
			for (auto& object : g_pending->objects) {
				auto* const ref = Ref(object.formID);
				if (!ref) {
					continue;
				}
				object.after = PoseOf(ref);
				if (!SamePose(object.before, object.after)) {
					entry.objects.push_back(object);
				}
			}
			const auto main = g_pending->objects.empty() ? 0 : g_pending->objects.front().formID;
			g_pending.reset();
			if (entry.objects.empty()) {
				if (Debug()) {
					REX::INFO("History: edit of {:08X} ended ({}) without a move", main, a_when);
				}
				return;
			}
			const auto movedMain = std::ranges::any_of(entry.objects, [&](const Object& o) { return o.formID == main; });
			const auto first = movedMain ? main : entry.objects.front().formID;
			entry.label = Label("$MOVE", first, {}, 0, entry.objects.size() - 1);
			if (Debug()) {
				REX::INFO("History: edit of {:08X} ended ({})", main, a_when);
			}
			Add(std::move(entry));
		}

		// Once per frame: an edit is over when the engine is back at rest after leaving it for the
		// edit (placed or cancelled); the moved event usually ends it first. If the engine never left
		// its rest within 2 s, the move didn't start.
		void Finish()
		{
			if (!g_pending) {
				return;
			}
			if (!Resting()) {
				g_pending->busySeen = true;
			} else if (g_pending->busySeen) {
				Record("engine at rest");
			} else if (Clock::now() - g_pending->startedAt > std::chrono::seconds(2)) {
				if (Debug()) {
					REX::INFO("History: the edit of {:08X} never started", g_pending->objects.empty() ? 0 : g_pending->objects.front().formID);
				}
				g_pending.reset();
			}
		}

		// --- The frame's item events -----------------------------------------------------------------

		Object ObjectOf(const ItemEvent& a_event)
		{
			Object object;
			object.formID = a_event.formID;
			object.before = a_event.pose;
			object.after = a_event.pose;
			return object;
		}

		Entry Listed(Kind a_kind, const char* a_verbKey, const std::vector<ItemEvent>& a_events)
		{
			Entry entry;
			entry.kind = a_kind;
			for (const auto& event : a_events) {
				entry.objects.push_back(ObjectOf(event));
			}
			const auto& first = a_events.front();
			entry.label = Label(a_verbKey, first.formID, first.name, first.base, a_events.size() - 1);
			return entry;
		}

		void ContinueUndoBuild(Entry& a_entry);

		// What the workshop said since the last frame (only the workshop in use counts). Callers hold
		// g_lock.
		void Process(std::vector<ItemEvent>& a_events)
		{
			std::vector<ItemEvent> placed, moved, removed;
			for (auto& event : a_events) {
				// Built and removed items of the workshop in use (the removed event names the item's
				// own workshop, its WorkshopItemKeyword link); moves of anything (only the edit in
				// progress is looked for).
				if (event.type != ItemEvent::Type::Moved && event.workshop != g_workshop) {
					continue;
				}
				auto& list = event.type == ItemEvent::Type::Placed ? placed : event.type == ItemEvent::Type::Moved ? moved : removed;
				if (std::ranges::find(list, event.formID, &ItemEvent::formID) == list.end()) {
					list.push_back(std::move(event));
				}
			}
			if (placed.empty() && moved.empty() && removed.empty()) {
				return;
			}
			if (Debug()) {
				REX::INFO("History: item events: {} built, {} moved, {} removed", placed.size(), moved.size(), removed.size());
			}

			// Removals the plugin asked for (undo of building): not new actions.
			bool awaitedDone = false;
			std::erase_if(removed, [&](const ItemEvent& e) {
				const bool asked = g_undoRemovals.contains(e.formID) || g_awaiting.has_value();
				if (asked && g_awaiting && g_awaiting->formID == e.formID) {
					awaitedDone = true;
				}
				return asked;
			});
			if (awaitedDone) {
				const auto id = g_awaiting->entry;
				g_awaiting.reset();
				if (auto* const entry = FindEntry(id)) {
					ContinueUndoBuild(*entry);
				}
			} else {
				// A removal asked for earlier that came late (after the wait ended): its entry is undone
				// once nothing of it is left.
				for (auto& entry : g_entries) {
					if (entry.kind == Kind::Build && entry.done && !AnyPresent(entry) &&
						std::ranges::any_of(entry.objects, [](const Object& o) { return g_undoRemovals.contains(o.formID); })) {
						entry.done = false;
						REX::INFO("Undo: {} (removed late)", entry.label);
					}
				}
			}

			// The edit in progress: the workshop moved (or, for some items, built again) what is being
			// edited, or removed it.
			if (g_pending && !g_pending->objects.empty()) {
				const auto main = g_pending->objects.front().formID;
				const auto inEdit = [&](const ItemEvent& e) {
					return std::ranges::find(g_pending->objects, e.formID, &Object::formID) != g_pending->objects.end();
				};
				const bool mainRemoved = std::ranges::find(removed, main, &ItemEvent::formID) != removed.end();
				const bool ended = std::ranges::find(moved, main, &ItemEvent::formID) != moved.end() ||
				                   std::ranges::find(placed, main, &ItemEvent::formID) != placed.end();
				if (mainRemoved) {
					g_pending.reset();
				} else if (ended) {
					std::erase_if(placed, inEdit);
					Record("moved");
				}
			}

			// New actions (the moved events of edits the plugin didn't see start can't be undone: there
			// is no "before").
			if (!placed.empty() && !removed.empty()) {
				Add(Listed(Kind::Replace, "$REPLACE", placed));
			} else if (!placed.empty()) {
				Add(Listed(Kind::Build, "$BUILD", placed));
			} else if (!removed.empty()) {
				Add(Listed(Kind::Remove, "$REMOVE", removed));
			}
		}

		std::vector<ItemEvent> TakeEvents()
		{
			std::scoped_lock lock(g_eventLock);
			if (g_droppedEvents) {
				REX::WARN("History: {} workshop item event(s) dropped (more than {} in a frame)", g_droppedEvents, kMaxEvents);
				g_droppedEvents = 0;
			}
			return std::exchange(g_events, {});
		}

		// --- Undo and redo ---------------------------------------------------------------------------

		void ApplyMove(const Entry& a_entry, bool a_undo)
		{
			for (const auto& object : a_entry.objects) {
				auto* const ref = Ref(object.formID);
				if (!ref) {
					continue;
				}
				const auto& pose = a_undo ? object.before : object.after;
				auto* const parent = Engine::LinkedRef(ref, GameID::kStackedItemParentKeyword);
				if ((parent ? Engine::FormID(parent) : 0) != pose.parent) {
					Engine::SetLinkedRef(ref, Ref(pose.parent), GameID::kStackedItemParentKeyword);
				}
				Engine::MoveTo(ref, pose.position, pose.angle);
			}
			REX::INFO("{}: {}", a_undo ? "Undo" : "Redo", a_entry.label);
		}

		// The handle the workshop menu's Delete takes: the aimed-at object's, or the one the workshop
		// keeps among its items (WorkshopItemKeyword children). 0 if neither is a_ref.
		std::uint32_t HandleOf(RE::TESObjectREFR* a_ref)
		{
			static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
			const auto                             picked = *pickHandle;
			if (const auto aimed = Engine::FromHandle(picked); aimed && aimed.get() == a_ref) {
				return picked;
			}
			auto* const workshop = Engine::WorkshopInUse();
			if (!workshop) {
				return 0;
			}
			for (const auto handle : Engine::LinkedChildren(workshop, GameID::kWorkshopItemKeyword)) {
				if (const auto item = Engine::FromHandle(handle); item && item.get() == a_ref) {
					return handle;
				}
			}
			return 0;
		}

		// Undo of building: removes the next object of the entry still there, through the menu's own
		// Delete, and waits for the workshop's removed event; the entry is undone once none is left.
		void ContinueUndoBuild(Entry& a_entry)
		{
			for (const auto& object : a_entry.objects) {
				auto* const ref = Ref(object.formID);
				if (!ref || Engine::IsDisabled(ref)) {
					continue;
				}
				const auto handle = HandleOf(ref);
				if (!handle) {
					REX::WARN("History: can't remove {:08X} for the undo (not among the workshop's items)", object.formID);
					continue;
				}
				static REL::Relocation<void (*)(std::uint32_t)> removeItem{ GameID::RemoveItem };
				g_undoRemovals.insert(object.formID);
				g_awaiting = Awaiting{ a_entry.id, object.formID, Clock::now() };
				if (Debug()) {
					REX::INFO("History: removing {:08X} (handle {:#X}) for the undo of \"{}\"", object.formID, handle, a_entry.label);
				}
				removeItem(handle);
				return;
			}
			if (!AnyPresent(a_entry)) {
				a_entry.done = false;
				REX::INFO("Undo: {}", a_entry.label);
			} else {
				REX::WARN("History: undo of \"{}\" stopped: what is left can't be removed", a_entry.label);
			}
		}

		// The undo of building waits for the removal; the game may ask first (a message box). The wait
		// ends 2 s after the box is gone if the object is still there (you said no).
		void Await()
		{
			if (!g_awaiting) {
				return;
			}
			auto* const ui = RE::UI::GetSingleton();
			static const RE::BSFixedString box{ "MessageBoxMenu" };
			if (ui && ui->IsMenuOpen(box)) {
				g_awaiting->since = Clock::now();
				return;
			}
			if (Clock::now() - g_awaiting->since < std::chrono::seconds(2)) {
				return;
			}
			const auto awaited = *g_awaiting;
			g_awaiting.reset();
			if (Present(awaited.formID)) {
				REX::INFO("History: {:08X} wasn't removed; the undo stopped", awaited.formID);
			} else if (auto* const entry = FindEntry(awaited.entry)) {
				ContinueUndoBuild(*entry);  // gone without the event: go on
			}
		}

		// The latest entry that can be undone and still has something there; null if none.
		Entry* NextUndo()
		{
			for (auto it = g_entries.rbegin(); it != g_entries.rend(); ++it) {
				if (it->done && CanUndo(*it) && AnyPresent(*it)) {
					return &*it;
				}
			}
			return nullptr;
		}

		// The earliest undone entry (redo goes in order); null if none.
		Entry* NextRedo()
		{
			const auto it = std::ranges::find(g_entries, false, &Entry::done);
			return it != g_entries.end() ? &*it : nullptr;
		}

		void Undo()
		{
			auto* const entry = NextUndo();
			if (!entry) {
				REX::INFO("History: nothing to undo");
				return;
			}
			if (entry->kind == Kind::Move) {
				ApplyMove(*entry, true);
				entry->done = false;
			} else {
				ContinueUndoBuild(*entry);
			}
		}

		void Redo()
		{
			auto* const entry = NextRedo();
			if (!entry) {
				REX::INFO("History: nothing to redo");
				return;
			}
			if (!CanRedo(*entry)) {
				REX::INFO("History: can't redo \"{}\" yet (building again isn't supported)", entry->label);
				return;
			}
			ApplyMove(*entry, false);
			entry->done = true;
		}

		// --- Keys ------------------------------------------------------------------------------------

		// Ctrl+Z (undo), Ctrl+Y or Ctrl+Shift+Z (redo), or the bar's Undo and Redo buttons. The game's
		// menu controls see the keys first (ProcessInput, below), and Z without Ctrl is the workshop
		// menu's previous category: the plugin stops the event there, so the menu never sees it, and
		// asks for the undo or redo here.
		enum Request : int
		{
			kNone,
			kUndo,
			kRedo
		};
		std::atomic<int> g_request{ kNone };
		bool             g_inputHooked{ false };

		// Without the input hook: the keys are read each frame (the menu still sees them).
		bool g_zWasDown{ true };
		bool g_yWasDown{ true };

		int PolledRequest()
		{
			const bool z = Engine::KeyHeld('Z');
			const bool y = Engine::KeyHeld('Y');
			const bool zPressed = z && !g_zWasDown;
			const bool yPressed = y && !g_yWasDown;
			g_zWasDown = z;
			g_yWasDown = y;
			if (!Engine::KeyHeld(0x11) || (!zPressed && !yPressed)) {
				return kNone;
			}
			return zPressed && !Engine::KeyHeld(0x10) ? kUndo : kRedo;
		}

		void Keys()
		{
			int request = g_request.exchange(kNone);
			if (!g_inputHooked) {
				const int polled = PolledRequest();
				request = request != kNone ? request : polled;
			}
			if (request == kNone) {
				return;
			}
			const char* const what = request == kUndo ? "undo" : "redo";
			if (g_awaiting) {
				REX::INFO("History: {} ignored while the last undo waits for its removal", what);
				return;
			}
			if (!Resting()) {
				REX::INFO("History: {} ignored while the workshop is busy (something is being placed or moved)", what);
				if (Debug()) {
					static REL::Relocation<std::uintptr_t> idle{ GameID::StateIdleVtable };
					static REL::Relocation<std::uintptr_t> inspect{ GameID::StateInspectVtable };
					REX::INFO("  engine state vtable {:#X} (at rest: {:#X} or {:#X})", StateVtable(), idle.address(), inspect.address());
				}
				return;
			}
			if (g_pending) {
				Record("before undo or redo");
			}
			if (request == kUndo) {
				Undo();
			} else {
				Redo();
			}
		}

		// The game's menu controls, once per frame with the frame's input events (a list). In workshop
		// mode, a Z or Y key press with Ctrl held is stopped (status kStop: no menu handler sees it)
		// until that key is released, and becomes an undo or redo request.
		using ProcessInputFn = void (*)(void* a_controls, RE::InputEvent* a_head);
		ProcessInputFn    g_processInput{ nullptr };
		std::uint32_t     g_stopping{ 0 };  // keys (bit 1 Z, bit 2 Y) whose events are stopped until released
		std::atomic<bool> g_inWorkshop{ false };

		void ProcessInput(void* a_controls, RE::InputEvent* a_head)
		{
			const auto& s = Settings::Get();
			if (s.enabled && s.history && g_inWorkshop.load()) {
				for (auto* event = a_head; event; event = event->next) {
					if (event->deviceType != RE::InputEvent::DeviceType::kKeyboard || event->eventType != RE::InputEvent::EventType::kButton) {
						continue;
					}
					auto* const button = static_cast<RE::ButtonEvent*>(event);
					const std::uint32_t bit = button->idCode == 'Z' ? 1U : button->idCode == 'Y' ? 2U : 0U;
					if (!bit) {
						continue;
					}
					const bool pressed = button->value > 0.0F && button->heldDownSecs == 0.0F;
					if (pressed && Engine::KeyHeld(0x11)) {
						g_stopping |= bit;
						g_request.store(bit == 1U && !Engine::KeyHeld(0x10) ? kUndo : kRedo);
					}
					if (g_stopping & bit) {
						event->status = RE::InputEvent::Status::kStop;
						if (button->value == 0.0F) {
							g_stopping &= ~bit;  // released
						}
					}
				}
			} else {
				g_stopping = 0;
			}
			g_processInput(a_controls, a_head);
		}

		// --- The Ctrl bar ----------------------------------------------------------------------------

		// As in the ship builder: an Options (Ctrl) button on the workshop menu's bar; while Ctrl is
		// held, the bar shows only Undo (Z) and Redo (Y). The plugin's buttons have controls no key
		// sends (they act on their control even while hidden); the keys are the plugin's own, and their
		// names are written into the key caps. The menu's buttons are hidden with their public Visible
		// setter while Ctrl is held, and get their own data back (RefreshButtonData) when it's released.
		constexpr auto kMenu = "WorkshopMenu";
		constexpr auto kBar = "root.Menu_mc.ButtonBar_mc";
		MenuButton::Button g_optionsButton{ kMenu, kBar, "WorkshopPlus_Options" };
		MenuButton::Button g_undoButton{ kMenu, kBar, "WorkshopPlus_Undo" };
		MenuButton::Button g_redoButton{ kMenu, kBar, "WorkshopPlus_Redo" };

		class RequestFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			explicit RequestFunction(int a_request) :
				_request(a_request) {}

			void Call(const Params&) override
			{
				if (_request != kNone) {
					g_request.store(_request);
				}
			}

		private:
			int _request;
		};

		RequestFunction* Function(int a_request)
		{
			// Never released: the menu keeps references to them.
			static auto* none = new RequestFunction(kNone);
			static auto* undo = new RequestFunction(kUndo);
			static auto* redo = new RequestFunction(kRedo);
			return a_request == kUndo ? undo : a_request == kRedo ? redo : none;
		}

		const void*               g_barMovie{ nullptr };
		std::vector<std::int32_t> g_hidden;  // the bar's buttons the plugin hid while Ctrl is held

		bool Ours(std::int32_t a_index)
		{
			return a_index == g_optionsButton.Index() || a_index == g_undoButton.Index() || a_index == g_redoButton.Index();
		}

		// Hides the bar's other buttons (and keeps them hidden if the menu shows one again).
		void HideOthers(MenuButton::Root* a_root)
		{
			const auto count = g_optionsButton.Count(a_root);
			bool       changed = false;
			for (std::int32_t i = 0; i < count; ++i) {
				Value button, visible;
				if (Ours(i) || !g_optionsButton.Other(a_root, i, &button)) {
					continue;
				}
				if (button.GetMember("Visible", &visible) && visible.IsBoolean() && visible.GetBoolean()) {
					button.SetMember("Visible", Value(false));
					if (std::ranges::find(g_hidden, i) == g_hidden.end()) {
						g_hidden.push_back(i);
					}
					changed = true;
				}
			}
			if (changed) {
				g_optionsButton.Refresh(a_root);
			}
		}

		void RestoreOthers(MenuButton::Root* a_root)
		{
			if (g_hidden.empty()) {
				return;
			}
			for (const auto i : g_hidden) {
				Value button;
				if (g_optionsButton.Other(a_root, i, &button)) {
					button.Invoke("RefreshButtonData");
				}
			}
			g_hidden.clear();
			g_optionsButton.Refresh(a_root);
		}

		void HideBar(MenuButton::Root* a_root)
		{
			RestoreOthers(a_root);
			for (auto* button : { &g_optionsButton, &g_undoButton, &g_redoButton }) {
				if (button->Made()) {
					button->Set(a_root, false, false);
				}
			}
		}

		void Bar()
		{
			const auto& s = Settings::Get();
			auto* const root = g_optionsButton.Movie();
			g_undoButton.Movie();
			g_redoButton.Movie();
			if (!root) {
				g_barMovie = nullptr;
				g_hidden.clear();
				return;
			}
			if (root != g_barMovie) {
				g_barMovie = root;
				g_hidden.clear();  // a new movie: nothing of the old one is hidden
			}
			if (!s.historyBar) {
				HideBar(root);
				return;
			}
			if (!g_optionsButton.Ensure(root, Engine::Translate("$OPTIONS"), Function(kNone)) ||
				!g_undoButton.Ensure(root, Engine::Translate("$UNDO"), Function(kUndo)) ||
				!g_redoButton.Ensure(root, Engine::Translate("$REDO"), Function(kRedo))) {
				return;
			}
			auto* const ui = RE::UI::GetSingleton();
			static const RE::BSFixedString box{ "MessageBoxMenu" };
			const bool  ctrl = Engine::KeyHeld(0x11) && !(ui && ui->IsMenuOpen(box));
			if (ctrl) {
				const bool busy = g_awaiting.has_value() || !Resting();
				g_optionsButton.Set(root, false, true);
				g_undoButton.Set(root, true, !busy && NextUndo() != nullptr);
				g_redoButton.Set(root, true, !busy && NextRedo() != nullptr && CanRedo(*NextRedo()));
				HideOthers(root);
				g_undoButton.SetKey(root, "Z");
				g_redoButton.SetKey(root, "Y");
			} else {
				RestoreOthers(root);
				g_undoButton.Set(root, false, false);
				g_redoButton.Set(root, false, false);
				g_optionsButton.Set(root, true, true);
				g_optionsButton.SetKey(root, Engine::KeyName(0x11));
			}
		}

		// --- The panel -------------------------------------------------------------------------------

		constexpr auto kPanelName = "WorkshopPlus_History";
		constexpr auto kDone = "#D9D3C5";      // can be undone
		constexpr auto kUndone = "#8E897F";    // undone, can be redone
		constexpr auto kCantUndo = "#5C5850";  // can't be undone (or redone) yet
		constexpr auto kTitle = "#F2EDE0";

		const void* g_panelMovie{ nullptr };
		std::string g_panelText;
		bool        g_panelFailed{ false };
		bool        g_panelMade{ false };  // in the current movie
		float       g_panelX{ 0.0F };      // where the panel was put (fHistoryX, fHistoryY)
		float       g_panelY{ 0.0F };

		std::string Escape(std::string_view a_text)
		{
			std::string out;
			for (const char c : a_text) {
				switch (c) {
				case '<':
					out += "&lt;";
					break;
				case '>':
					out += "&gt;";
					break;
				case '&':
					out += "&amp;";
					break;
				default:
					out += c;
				}
			}
			return out;
		}

		const char* Color(const Entry& a_entry)
		{
			if (a_entry.done) {
				return CanUndo(a_entry) ? kDone : kCantUndo;
			}
			return CanRedo(a_entry) ? kUndone : kCantUndo;
		}

		std::string PanelText()
		{
			const auto& s = Settings::Get();
			const auto  lines = static_cast<std::size_t>(std::max<std::uint32_t>(s.historyLines, 1));
			const auto  font = [&](const char* a_color, std::string_view a_text) {
                return std::format("<font face='$MAIN_Font' size='{}' color='{}'>{}</font>", s.historyFontSize, a_color, a_text);
			};
			const auto  hint = std::format("   Ctrl+Z {}   Ctrl+Y {}", Engine::Translate("$UNDO"), Engine::Translate("$REDO"));
			std::string text = font(kTitle, Escape(Engine::Translate(s.historyTitle))) + font(kUndone, Escape(hint));
			// The last lines, keeping two undone entries in view.
			const auto firstUndone = static_cast<std::size_t>(std::ranges::find(g_entries, false, &Entry::done) - g_entries.begin());
			const auto end = std::min(g_entries.size(), std::max(firstUndone + 2, lines));
			const auto start = end > lines ? end - lines : 0;
			if (start > 0) {
				text += "<br>" + font(kUndone, "...");
			}
			for (auto i = start; i < end; ++i) {
				text += "<br>" + font(Color(g_entries[i]), Escape(g_entries[i].label));
			}
			return text;
		}

		void Panel()
		{
			const auto& s = Settings::Get();
			auto* const ui = RE::UI::GetSingleton();
			static const RE::BSFixedString name{ "WorkshopMenu" };
			if (!ui || !ui->IsMenuOpen(name)) {
				g_panelMovie = nullptr;
				g_panelMade = false;  // gone with the menu
				return;
			}
			const auto movie = ui->GetMenuMovie(name);
			if (!movie || !movie->asMovieRoot) {
				return;
			}
			if (g_panelMovie != movie.get()) {
				g_panelMovie = movie.get();
				g_panelText.clear();
				g_panelFailed = false;
				g_panelMade = false;
			}
			const bool wanted = s.historyWindow && !g_entries.empty();
			if (g_panelFailed || (!g_panelMade && !wanted)) {
				return;  // no calls into the menu until there is something to show
			}
			auto* const root = movie->asMovieRoot.get();
			Value       stage;
			if (!root->GetVariable(&stage, "root") || !stage.IsObject()) {
				return;
			}

			Value       panel;
			const Value panelName(kPanelName);
			stage.Invoke("getChildByName", &panel, &panelName, 1);
			if (!panel.IsObject()) {
				Value field;
				root->CreateObject(&panel, "flash.display.Sprite");
				root->CreateObject(&field, "flash.text.TextField");
				if (!panel.IsObject() || !field.IsObject()) {
					g_panelFailed = true;
					REX::WARN("History panel: could not create its display objects");
					return;
				}
				panel.SetMember("name", panelName);
				panel.SetMember("mouseEnabled", Value(false));
				panel.SetMember("mouseChildren", Value(false));
				panel.SetMember("x", Value(static_cast<double>(s.historyX)));
				panel.SetMember("y", Value(static_cast<double>(s.historyY)));
				g_panelX = s.historyX;
				g_panelY = s.historyY;
				field.SetMember("name", Value("Text_tf"));
				field.SetMember("embedFonts", Value(true));
				field.SetMember("multiline", Value(true));
				field.SetMember("wordWrap", Value(false));
				field.SetMember("selectable", Value(false));
				field.SetMember("autoSize", Value("left"));
				panel.Invoke("addChild", nullptr, &field, 1);
				stage.Invoke("addChild", nullptr, &panel, 1);
				g_panelText.clear();
				REX::INFO("History panel added to the workshop menu");
				g_panelMade = true;
			}

			// Moved in OSF Settings while the menu is open.
			if (g_panelX != s.historyX || g_panelY != s.historyY) {
				g_panelX = s.historyX;
				g_panelY = s.historyY;
				panel.SetMember("x", Value(static_cast<double>(g_panelX)));
				panel.SetMember("y", Value(static_cast<double>(g_panelY)));
			}

			const bool shown = wanted;
			Value      visible;
			if (!panel.GetMember("visible", &visible) || !visible.IsBoolean() || visible.GetBoolean() != shown) {
				panel.SetMember("visible", Value(shown));
			}
			if (!shown) {
				return;
			}
			const auto text = PanelText();
			if (text == g_panelText) {
				return;
			}
			g_panelText = text;
			Value       field;
			const Value fieldName("Text_tf");
			panel.Invoke("getChildByName", &field, &fieldName, 1);
			if (!field.IsObject()) {
				return;
			}
			field.SetMember("htmlText", Value(g_panelText.c_str()));

			// A dark backing behind the text.
			Value width, height, graphics;
			field.GetMember("width", &width);
			field.GetMember("height", &height);
			if (panel.GetMember("graphics", &graphics) && graphics.IsObject() && width.IsNumber() && height.IsNumber()) {
				constexpr double pad = 10.0;
				graphics.Invoke("clear");
				const Value fill[]{ Value(0x000000u), Value(0.55) };
				graphics.Invoke("beginFill", nullptr, fill, 2);
				const Value rect[]{ Value(-pad), Value(-pad), Value(width.GetNumber() + 2 * pad), Value(height.GetNumber() + 2 * pad) };
				graphics.Invoke("drawRect", nullptr, rect, 4);
				graphics.Invoke("endFill");
			}
		}

		void Clear()
		{
			g_entries.clear();
			g_pending.reset();
			g_awaiting.reset();
			g_undoRemovals.clear();
		}
	}

	bool Install()
	{
		static REL::Relocation<std::uintptr_t> service{ GameID::WorkshopService };
		g_service = reinterpret_cast<void*>(service.address());

		// The keys: stopped before the workshop menu sees them. Another mod may hook the same slot;
		// the plugin then calls through it.
		REL::Relocation<std::uintptr_t> controls{ RE::VTABLE::MenuControls[0] };
		const auto                       current = *reinterpret_cast<const std::uintptr_t*>(controls.address() + sizeof(void*));
		if (current != kMenuControlsInput.address()) {
			REX::INFO("The menu controls' input slot goes to {:#X}, not the game's function (ID {}): another mod hooks it; the plugin calls through it",
				current, kMenuControlsInput.id());
		}
		g_processInput = reinterpret_cast<ProcessInputFn>(controls.write_vfunc(1, &ProcessInput));
		g_inputHooked = true;
		REX::INFO("History key hook installed (Ctrl+Z and Ctrl+Y no longer reach the workshop menu)");
		return true;
	}

	void RegisterEvents()
	{
		static bool done = false;
		if (done) {
			return;
		}
		done = true;
		const RE::BSTEventSourceBinding<RE::Workshop::ItemPlacedEvent>  placed{ GameID::ItemPlacedSource, GameID::ItemPlacedSourceVtable };
		const RE::BSTEventSourceBinding<RE::Workshop::ItemMovedEvent>   moved{ GameID::ItemMovedSource, GameID::ItemMovedSourceVtable };
		const RE::BSTEventSourceBinding<RE::Workshop::ItemRemovedEvent> removed{ GameID::ItemRemovedSource, GameID::ItemRemovedSourceVtable };
		const bool a = Listen<RE::Workshop::ItemPlacedEvent, PlacedSink>(placed, "item placed");
		const bool b = Listen<RE::Workshop::ItemMovedEvent, MovedSink>(moved, "item moved");
		const bool c = Listen<RE::Workshop::ItemRemovedEvent, RemovedSink>(removed, "item removed");
		REX::INFO("History: workshop item events: placed {}, moved {}, removed {}", a, b, c);
	}

	void EditStarting(RE::TESObjectREFR* a_ref)
	{
		if (!Settings::Get().enabled || !Settings::Get().history) {
			return;
		}
		std::scoped_lock lock(g_lock);
		Begin(a_ref);
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled || !s.history) {
			g_inWorkshop.store(false);
			g_listening.store(false);
			TakeEvents();
			// Switched off in play (OSF Settings): the history goes, and with it the panel and the bar.
			std::scoped_lock lock(g_lock);
			if (!g_entries.empty() || g_pending || g_panelMade) {
				Clear();
				Panel();
			}
			if (auto* const root = g_optionsButton.Movie(); root && g_optionsButton.Made()) {
				HideBar(root);
			}
			return;
		}
		std::scoped_lock lock(g_lock);
		auto* const      workshop = Engine::WorkshopInUse();
		const auto       workshopID = workshop ? Engine::FormID(workshop) : 0;
		g_listening.store(workshop != nullptr);
		if (workshopID != g_workshop) {
			// A new session (or none): the history starts over.
			g_workshop = workshopID;
			Clear();
			TakeEvents();  // anything from before belongs to no session of ours
		}
		g_inWorkshop.store(workshop != nullptr);
		if (!workshop) {
			g_zWasDown = g_yWasDown = true;
			g_request.store(kNone);
			Bar();
			return;
		}
		auto events = TakeEvents();
		Process(events);
		Finish();
		Await();
		Keys();
		Panel();
		Bar();
	}
}
