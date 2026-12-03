#include "History.h"

#include "Engine.h"
#include "GameIDs.h"
#include "Selection.h"
#include "Settings.h"

namespace WSA::History
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using Value = RE::Scaleform::GFx::Value;
		using RunCommand = void (*)(void* a_command);

		// The run functions the command vtables hold (checked at install).
		constexpr REL::ID kRunEdit{ 121457 };
		constexpr REL::ID kRunCommit{ 121448 };
		constexpr REL::ID kRunCancel{ 121447 };
		constexpr REL::ID kRunCycle{ 121444 };
		constexpr REL::ID kRunRevert{ 121445 };
		// MenuControls::PerformInputProcessing, slot 1 of its vtable.
		const REL::ID& kMenuControlsInput = RE::ID::MenuControls::PerformInputProcessing;

		constexpr std::size_t kMaxEntries = 200;
		constexpr std::size_t kMaxStacked = 64;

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

		struct Entry
		{
			std::string         label;
			std::vector<Object> objects;
		};

		// The edit in progress: the item and what was stacked on it, where they were.
		struct Pending
		{
			std::vector<Object> objects;
			bool                committed{ false };
			Clock::time_point   committedAt;
			bool                busySeen{ false };  // the engine left its idle state for this edit
		};

		std::mutex               g_lock;
		std::vector<Entry>       g_entries;
		std::size_t              g_done{ 0 };  // entries [0, g_done) are done; the rest can be redone
		std::optional<Pending>   g_pending;
		void*                    g_service{ nullptr };
		std::uint32_t            g_workshop{ 0 };  // the workshop the history is for

		RunCommand g_runEdit{ nullptr };
		RunCommand g_runCommit{ nullptr };
		RunCommand g_runCancel{ nullptr };
		RunCommand g_runCycle{ nullptr };
		RunCommand g_runRevert{ nullptr };

		RE::TESObjectREFR* Ref(std::uint32_t a_formID)
		{
			auto* const form = a_formID ? Engine::LookupForm(a_formID) : nullptr;
			auto* const ref = reinterpret_cast<RE::TESObjectREFR*>(form);
			return ref && !Engine::IsDeleted(ref) ? ref : nullptr;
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
			std::vector<Object>          objects;
			std::vector<std::uint32_t>   seen;
			std::vector<RE::TESObjectREFR*> queue{ a_item };
			std::vector<Engine::RefPtr>  held;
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

		std::string Label(const char* a_verb, std::uint32_t a_formID, std::size_t a_others)
		{
			auto*       ref = Ref(a_formID);
			std::string name = ref ? Engine::DisplayName(ref) : std::string{};
			if (name.empty()) {
				auto* const base = ref ? Engine::BaseObject(ref) : nullptr;
				name = base ? std::format("object {:08X}", Engine::FormID(base)) : "object";
			}
			auto label = std::format("{} {} [{:08X}]", a_verb, name, a_formID);
			if (a_others) {
				label += std::format(" (+{})", a_others);
			}
			return label;
		}

		bool Idle()
		{
			if (!g_service) {
				return false;
			}
			static REL::Relocation<std::uintptr_t> idle{ GameID::StateIdleVtable };
			const auto* state = *reinterpret_cast<void* const*>(reinterpret_cast<std::uintptr_t>(g_service) + GameID::Offset::ServiceState);
			return state && *reinterpret_cast<const std::uintptr_t*>(state) == idle.address();
		}

		// --- The engine's event commands ---------------------------------------------------------

		void Record(const char* a_when);

		// An edit starts on a_ref: note where it and what stands on it are.
		void Begin(void* a_command, RE::TESObjectREFR* a_ref)
		{
			std::scoped_lock lock(g_lock);
			g_service = *reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(a_command) + GameID::Offset::CommandService);
			// A new edit means the last one is over, however it ended: keep it if it moved anything.
			Record("before the next edit");
			if (a_ref && !Engine::IsDeleted(a_ref)) {
				g_pending = Pending{ Snapshot(a_ref) };
				if (Debug()) {
					REX::INFO("History: edit started on {:08X} ({} object(s) with what stands on it)", Engine::FormID(a_ref), g_pending->objects.size());
				}
			}
		}

		// E on anything that isn't the workshop's item (all the objects the plugin links): the
		// event names the object.
		void RunEdit(void* a_command)
		{
			auto* const ref = *reinterpret_cast<RE::TESObjectREFR**>(reinterpret_cast<std::uintptr_t>(a_command) + GameID::Offset::EditItemCommandRef);
			// A locked object (see Selection): the menu's move action is refused before this, but should
			// an edit event for one arrive another way, the engine never starts it (it crashed there).
			if (const auto* why = ref ? Selection::LockReason(ref) : nullptr) {
				Selection::RefuseLockedEdit(ref, why, "edit event");
				return;
			}
			// Logged before the engine starts: a crash log's last line names what was edited.
			if (Debug()) {
				REX::INFO("Edit event (EditItemEvent): {}", Selection::Describe(ref));
			}
			if (Settings::Get().history) {
				Begin(a_command, ref);
			}
			g_runEdit(a_command);
		}

		// E on the workshop's own items: the object is the pick.
		void BeginOnPick(void* a_command, const char* a_event)
		{
			static REL::Relocation<std::uint32_t*> pickHandle{ GameID::PickHandle };
			auto                                    item = Engine::FromHandle(*pickHandle);
			if (Debug()) {
				REX::INFO("Edit event ({}): {}", a_event, Selection::Describe(item.get()));
			}
			if (Settings::Get().history) {
				Begin(a_command, item.get());
			}
		}

		void RunCycle(void* a_command)
		{
			BeginOnPick(a_command, "CycleBehaviorEvent");
			g_runCycle(a_command);
		}

		void RunRevert(void* a_command)
		{
			BeginOnPick(a_command, "RevertBehaviorEvent");
			g_runRevert(a_command);
		}

		void RunCommit(void* a_command)
		{
			if (Debug()) {
				REX::INFO("Edit committed (CommitEvent)");
			}
			g_runCommit(a_command);
			std::scoped_lock lock(g_lock);
			if (g_pending && !g_pending->committed) {
				g_pending->committed = true;
				g_pending->committedAt = Clock::now();
			}
		}

		void RunCancel(void* a_command)
		{
			if (Debug()) {
				REX::INFO("Edit cancelled (CancelEvent)");
			}
			g_runCancel(a_command);
			std::scoped_lock lock(g_lock);
			g_pending.reset();
		}

		// --- Recording, undo, redo -----------------------------------------------------------------

		// The edit in progress goes into the history if it moved anything (a cancelled edit puts the
		// object back, so it records nothing). Callers hold g_lock.
		void Record(const char* a_when)
		{
			if (!g_pending) {
				return;
			}
			Entry entry;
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
			entry.label = Label(Engine::Translate("$MOVE").c_str(), movedMain ? main : entry.objects.front().formID, entry.objects.size() - 1);
			g_entries.resize(g_done);  // a new action drops what could be redone
			g_entries.push_back(std::move(entry));
			if (g_entries.size() > kMaxEntries) {
				g_entries.erase(g_entries.begin());
			}
			g_done = g_entries.size();
			REX::INFO("History: {} ({})", g_entries.back().label, a_when);
		}

		// Once per frame: an edit is over after its commit, once the engine is idle again (or 2 s on),
		// or, if no commit came, when the engine is back to idle after leaving it for the edit.
		void Finish()
		{
			if (!g_pending) {
				return;
			}
			const bool idle = Idle();
			if (!g_pending->committed) {
				if (!idle) {
					g_pending->busySeen = true;
				} else if (g_pending->busySeen) {
					Record("engine idle again");
				}
				return;
			}
			const auto waited = Clock::now() - g_pending->committedAt;
			if (!idle && waited < std::chrono::seconds(2)) {
				return;
			}
			if (waited < std::chrono::milliseconds(100)) {
				return;  // let the engine settle the item (snapping) first
			}
			Record("committed");
		}

		void Apply(const Entry& a_entry, bool a_undo)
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

		// --- Keys ------------------------------------------------------------------------------------

		// Ctrl+Z (undo), Ctrl+Y or Ctrl+Shift+Z (redo). The game's menu controls see the keys first
		// (ProcessInput, below), and Z without Ctrl is the workshop menu's previous category: the
		// plugin stops the event there, so the menu never sees it, and asks for the undo or redo here.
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
			const int request = g_inputHooked ? g_request.exchange(kNone) : PolledRequest();
			if (request == kNone) {
				return;
			}
			if (g_pending) {
				if (!g_pending->committed && !Idle()) {
					REX::INFO("History: {} ignored while something is being moved", request == kUndo ? "undo" : "redo");
					if (Debug() && g_service) {
						static REL::Relocation<std::uintptr_t> idle{ GameID::StateIdleVtable };
						const auto* state = *reinterpret_cast<void* const*>(reinterpret_cast<std::uintptr_t>(g_service) + GameID::Offset::ServiceState);
						REX::INFO("  engine state vtable {:#X} (idle is {:#X})", state ? *reinterpret_cast<const std::uintptr_t*>(state) : 0, idle.address());
					}
					return;
				}
				Record("before undo or redo");
			}
			if (request == kUndo) {
				if (g_done == 0) {
					REX::INFO("History: nothing to undo");
					return;
				}
				Apply(g_entries[g_done - 1], true);
				--g_done;
			} else {
				if (g_done >= g_entries.size()) {
					REX::INFO("History: nothing to redo");
					return;
				}
				Apply(g_entries[g_done], false);
				++g_done;
			}
		}

		// The game's menu controls, once per frame with the frame's input events (a list). In workshop
		// mode, a Z or Y key press with Ctrl held is stopped (status kStop: no menu handler sees it)
		// until that key is released, and becomes an undo or redo request.
		using ProcessInputFn = void (*)(void* a_controls, RE::InputEvent* a_head);
		ProcessInputFn     g_processInput{ nullptr };
		std::uint32_t      g_stopping{ 0 };  // keys (bit 1 Z, bit 2 Y) whose events are stopped until released
		std::atomic<bool>  g_inWorkshop{ false };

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

		// --- The panel -------------------------------------------------------------------------------

		constexpr auto kPanelName = "WorkshopPlus_History";
		constexpr auto kDone = "#D9D3C5";
		constexpr auto kUndone = "#6E6A62";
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

		std::string PanelText()
		{
			const auto& s = Settings::Get();
			const auto  lines = static_cast<std::size_t>(std::max<std::uint32_t>(s.historyLines, 1));
			const auto  font = [&](const char* a_color, std::string_view a_text) {
                return std::format("<font face='$MAIN_Font' size='{}' color='{}'>{}</font>", s.historyFontSize, a_color, a_text);
			};
			const auto  hint = std::format("   Ctrl+Z {}   Ctrl+Y {}", Engine::Translate("$UNDO"), Engine::Translate("$REDO"));
			std::string text = font(kTitle, Escape(Engine::Translate(s.historyTitle))) + font(kUndone, Escape(hint));
			const auto  end = std::min(g_entries.size(), std::max(g_done + 2, lines));
			const auto  start = end > lines ? end - lines : 0;
			if (start > 0) {
				text += "<br>" + font(kUndone, "...");
			}
			for (auto i = start; i < end; ++i) {
				text += "<br>" + font(i < g_done ? kDone : kUndone, Escape(g_entries[i].label));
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
				Value field, format;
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

		bool Patch(const REL::ID& a_vtable, const REL::ID& a_expected, RunCommand a_hook, RunCommand& a_original, const char* a_name)
		{
			REL::Relocation<std::uintptr_t> vtable{ a_vtable };
			const auto                       current = *reinterpret_cast<const std::uintptr_t*>(vtable.address() + sizeof(void*));
			if (current != a_expected.address()) {
				REX::ERROR("The {} command's run slot (vtable ID {}) is not ID {}", a_name, a_vtable.id(), a_expected.id());
				return false;
			}
			a_original = reinterpret_cast<RunCommand>(vtable.write_vfunc(1, a_hook));
			return true;
		}
	}

	bool Install()
	{
		REL::Relocation<std::uintptr_t> edit{ GameID::EditItemCommandVtable };
		REL::Relocation<std::uintptr_t> commit{ GameID::CommitCommandVtable };
		REL::Relocation<std::uintptr_t> cancel{ GameID::CancelCommandVtable };
		REL::Relocation<std::uintptr_t> cycle{ GameID::CycleCommandVtable };
		REL::Relocation<std::uintptr_t> revert{ GameID::RevertCommandVtable };
		const auto                       slot = [](const REL::Relocation<std::uintptr_t>& a_vtable) {
            return *reinterpret_cast<const std::uintptr_t*>(a_vtable.address() + sizeof(void*));
		};
		if (slot(edit) != kRunEdit.address() || slot(commit) != kRunCommit.address() || slot(cancel) != kRunCancel.address() ||
			slot(cycle) != kRunCycle.address() || slot(revert) != kRunRevert.address()) {
			REX::ERROR("The workshop's edit, commit and cancel commands are not as expected; no undo history");
			return false;
		}
		Patch(GameID::EditItemCommandVtable, kRunEdit, &RunEdit, g_runEdit, "edit");
		Patch(GameID::CommitCommandVtable, kRunCommit, &RunCommit, g_runCommit, "commit");
		Patch(GameID::CancelCommandVtable, kRunCancel, &RunCancel, g_runCancel, "cancel");
		Patch(GameID::CycleCommandVtable, kRunCycle, &RunCycle, g_runCycle, "cycle behaviour");
		Patch(GameID::RevertCommandVtable, kRunRevert, &RunRevert, g_runRevert, "revert behaviour");
		REX::INFO("History hooks installed");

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

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled || !s.history) {
			g_inWorkshop.store(false);
			// Switched off in play (OSF Settings): the history goes, and with it the panel.
			std::scoped_lock lock(g_lock);
			if (!g_entries.empty() || g_pending || g_panelMade) {
				g_entries.clear();
				g_done = 0;
				g_pending.reset();
				Panel();
			}
			return;
		}
		std::scoped_lock lock(g_lock);
		auto* const      workshop = Engine::WorkshopInUse();
		const auto       workshopID = workshop ? Engine::FormID(workshop) : 0;
		if (workshopID != g_workshop) {
			// A new session (or none): the history starts over.
			g_workshop = workshopID;
			g_entries.clear();
			g_done = 0;
			g_pending.reset();
		}
		g_inWorkshop.store(workshop != nullptr);
		if (!workshop) {
			g_zWasDown = g_yWasDown = true;
			g_request.store(kNone);
			return;
		}
		Finish();
		Keys();
		Panel();
	}
}
