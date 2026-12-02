#include "ScannerButton.h"

#include "Scanner.h"
#include "Settings.h"

namespace WSA::ScannerButton
{
	namespace
	{
		using Value = RE::Scaleform::GFx::Value;
		using Root = RE::Scaleform::GFx::ASMovieRootBase;

		// Paths in the scanner menu movie (MonocleMenu is the root timeline's Menu_mc). The outpost
		// button is the bar's XButton_mc, showing PlaceBeaconButtonData.
		constexpr auto kMenuName = "MonocleMenu";
		constexpr auto kMenu = "root.Menu_mc";
		constexpr auto kBar = "root.Menu_mc.ButtonBar_mc";
		constexpr auto kOutpostButton = "root.Menu_mc.ButtonBar_mc.XButton_mc";
		constexpr auto kOutpostData = "root.Menu_mc.PlaceBeaconButtonData";
		// Where the plugin keeps its button and data on the menu object, to find them again each frame.
		constexpr auto kOurButtonName = "WorkshopPlus_DecorateButton";
		constexpr auto kOurDataName = "WorkshopPlus_DecorateButtonData";
		constexpr auto kOurButton = "root.Menu_mc.WorkshopPlus_DecorateButton";
		constexpr auto kOurData = "root.Menu_mc.WorkshopPlus_DecorateButtonData";

		// The control whose key the button shows: the outpost button's own. Buttons take a key event in
		// bar order and skip it once one has handled it, so the outpost button (first) keeps it whenever
		// it is enabled.
		constexpr auto kKeyEvent = "PlaceBeacon";
		constexpr auto kDecorateModeText = "$DECORATE";

		// The scanner menu movie the button was added to (or failed for), and its last shown state.
		const void* g_movie{ nullptr };
		bool        g_added{ false };
		bool        g_synced{ false };
		bool        g_shown{ false };
		bool        g_enabled{ false };
		bool        g_loggedFailure{ false };

		bool Debug() { return Settings::Get().debugLog; }

		std::string Label()
		{
			const auto& s = Settings::Get();
			const char* key = nullptr;
			switch (s.decorateKey) {
			case 0x10:
			case 0xA0:
			case 0xA1:
				key = "Shift";
				break;
			case 0x11:
			case 0xA2:
			case 0xA3:
				key = "Ctrl";
				break;
			case 0x12:
			case 0xA4:
			case 0xA5:
				key = "Alt";
				break;
			default:
				break;
			}
			return key ? std::format("{} ({})", s.decorateLabel, key) : s.decorateLabel;
		}

		// The native function the button calls: mark the request as decorating, then send the outpost
		// request the way the outpost button does.
		class DecorateFunction : public RE::Scaleform::GFx::FunctionHandler
		{
		public:
			void Call(const Params&) override
			{
				static const RE::BSFixedString name{ kMenuName };
				auto* const ui = RE::UI::GetSingleton();
				const auto  movie = ui ? ui->GetMenuMovie(name) : nullptr;
				if (!movie || !movie->asMovieRoot) {
					return;
				}
				Scanner::RequestDecorate();
				if (Debug()) {
					REX::INFO("Scanner Decorate button");
				}
				Value menu;
				if (!movie->asMovieRoot->GetVariable(&menu, kMenu) || !menu.IsObject() || !menu.Invoke("onPlaceBeacon")) {
					Scanner::CancelRequest();
					REX::WARN("The scanner menu has no onPlaceBeacon; the Decorate button did nothing");
				}
			}
		};

		DecorateFunction& Function()
		{
			// Never released: the menu keeps a reference to it.
			static auto* function = new DecorateFunction();
			return *function;
		}

		void LogFailure(std::string_view a_what)
		{
			if (!g_loggedFailure) {
				g_loggedFailure = true;
				REX::WARN("Scanner Decorate button: {}; the scanner keeps its own buttons only", a_what);
			}
		}

		// Creates the button with its data and adds it to the bar (after the others).
		bool Add(Root* a_root)
		{
			Value existing;
			if (a_root->GetVariable(&existing, kOurButton) && existing.IsObject()) {
				return true;  // the menu kept its movie since the scanner was last open
			}
			Value menu, bar;
			if (!a_root->GetVariable(&menu, kMenu) || !menu.IsObject() || !a_root->GetVariable(&bar, kBar) || !bar.IsObject()) {
				LogFailure("the scanner menu has no ButtonBar_mc");
				return false;
			}

			static std::string label;
			label = Label();

			Value function;
			a_root->CreateFunction(&function, &Function(), nullptr);
			const Value eventArgs[]{ Value(kKeyEvent), function };
			Value       event;
			a_root->CreateObject(&event, "Shared.Components.ButtonControls.ButtonData.UserEventData", eventArgs, 2);
			const Value dataArgs[]{ Value(label.c_str()), event };
			Value       data;
			a_root->CreateObject(&data, "Shared.Components.ButtonControls.ButtonData.ButtonBaseData", dataArgs, 2);
			Value button;
			a_root->CreateObject(&button, "BasicButton");
			if (!event.IsObject() || !data.IsObject() || !button.IsObject()) {
				LogFailure(std::format("could not create its objects (event {}, data {}, button {})", event.IsObject(), data.IsObject(),
					button.IsObject()));
				return false;
			}

			data.SetMember("bVisible", Value(false));
			menu.SetMember(kOurButtonName, button);
			menu.SetMember(kOurDataName, data);
			const Value addArgs[]{ button, data };
			if (!bar.Invoke("AddButtonWithData", nullptr, addArgs, 2)) {
				LogFailure("the button bar has no AddButtonWithData");
				return false;
			}
			REX::INFO("Scanner Decorate button added (\"{}\")", label);
			return true;
		}

		// Whether the outpost button is shown with its own data, and enabled; and whether it reads
		// Decorate already.
		struct OutpostState
		{
			bool shown{ false };
			bool enabled{ false };
			bool decorates{ false };
		};

		OutpostState ReadOutpost(Root* a_root)
		{
			OutpostState state;
			Value        own, button, shownData;
			if (!a_root->GetVariable(&own, kOutpostData) || !own.IsObject() || !a_root->GetVariable(&button, kOutpostButton) ||
				!button.IsObject() || !button.GetMember("Data", &shownData) || !shownData.IsObject()) {
				return state;
			}
			Value ownText, shownText, visible, enabled;
			own.GetMember("sButtonText", &ownText);
			shownData.GetMember("sButtonText", &shownText);
			shownData.GetMember("bVisible", &visible);
			own.GetMember("bEnabled", &enabled);
			if (!ownText.IsString() || !shownText.IsString()) {
				return state;
			}
			const std::string_view text = ownText.GetString();
			state.shown = (!visible.IsBoolean() || visible.GetBoolean()) && text == shownText.GetString();
			state.enabled = !enabled.IsBoolean() || enabled.GetBoolean();
			state.decorates = text == kDecorateModeText;
			return state;
		}

		void Show(Root* a_root, bool a_shown, bool a_enabled)
		{
			Value button, data, bar;
			if (!a_root->GetVariable(&button, kOurButton) || !button.IsObject() || !a_root->GetVariable(&data, kOurData) ||
				!data.IsObject()) {
				return;
			}
			data.SetMember("bVisible", Value(a_shown));
			data.SetMember("bEnabled", Value(a_enabled));
			button.Invoke("SetButtonData", nullptr, &data, 1);
			if (a_root->GetVariable(&bar, kBar) && bar.IsObject()) {
				bar.Invoke("RefreshButtons");
			}
		}
	}

	void Update()
	{
		const auto& s = Settings::Get();
		if (!s.enabled || !s.decorateButton) {
			return;
		}
		auto* const ui = RE::UI::GetSingleton();
		if (!ui) {
			return;
		}
		static const RE::BSFixedString name{ kMenuName };
		if (!ui->IsMenuOpen(name)) {
			if (g_movie) {
				g_movie = nullptr;
				Scanner::CancelRequest();
			}
			return;
		}
		const auto movie = ui->GetMenuMovie(name);
		if (!movie || !movie->asMovieRoot) {
			return;
		}
		auto* const root = movie->asMovieRoot.get();
		if (g_movie != movie.get()) {
			g_movie = movie.get();
			g_added = Add(root);
			g_synced = false;
		}
		if (!g_added) {
			return;
		}

		const auto outpost = ReadOutpost(root);
		const bool shown = outpost.shown && !outpost.decorates;
		const bool enabled = outpost.enabled;
		if (!g_synced || shown != g_shown || enabled != g_enabled) {
			Show(root, shown, enabled);
			g_synced = true;
			g_shown = shown;
			g_enabled = enabled;
			if (Debug()) {
				REX::INFO("Scanner Decorate button {}{}", shown ? "shown" : "hidden", shown && !enabled ? " (disabled)" : "");
			}
		}
	}
}
