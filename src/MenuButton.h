#pragma once

// An extra button on a loaded menu's button bar, made at runtime through Scaleform with the bar's own
// classes: a BasicButton with ButtonBaseData (label, one UserEventData with a native function). Only
// public members of the menu's ActionScript are reachable from native code: the bar itself
// (ButtonBar_mc), its AddButtonWithData, GetButton and RefreshButtons, and each button's
// SetButtonData and visible. The menu's own button data, and members such as Data, are not.
namespace WSA::MenuButton
{
	using Value = RE::Scaleform::GFx::Value;
	using Root = RE::Scaleform::GFx::ASMovieRootBase;

	class Button
	{
	public:
		Button(const char* a_menu, const char* a_bar, const char* a_event) :
			_menu(a_menu), _bar(a_bar), _event(a_event) {}

		// The menu's movie root if the menu is open; tracks a new movie (the menu reopened). Null
		// when closed.
		Root* Movie();

		// Adds the button once per movie (hidden), but only once the menu has settled: at least half a
		// second and 15 frames after it opened, with its own buttons on the bar. Making a button
		// right after the menu opens crashed the game (inside the button's construction, second
		// workshop session in a row). False until then, or if it can't (logged once).
		bool Ensure(Root* a_root, const std::string& a_label, RE::Scaleform::GFx::FunctionHandler* a_function);

		// Whether the button is on the bar in the current movie.
		bool Made() const { return _index >= 0; }

		// Shows or hides it, enabled or not, when that changes.
		void Set(Root* a_root, bool a_shown, bool a_enabled);

		// Changes the label; the next Set sends it.
		void SetLabel(const std::string& a_label)
		{
			if (a_label != _label) {
				_label = a_label;
				_synced = false;
			}
		}

		// Writes the key cap's text (the key's name, as the game writes it, e.g. "J"), while the
		// button's control has no key of its own: once after each redraw that cleared it.
		// a_hold shows the key cap's hold underline, as the game's hold buttons do; false hides it.
		void SetKey(Root* a_root, const std::string& a_key, bool a_hold = false);

		// Another button on the same bar, by its index (the order the menu added them).
		bool Other(Root* a_root, std::int32_t a_index, Value* a_button);

		// Whether a button is on screen (its display object's visible).
		static bool Shown(const Value& a_button);

		// Its index on the bar (the order buttons were added), or -1 when not added.
		std::int32_t Index() const { return _index; }

		// How many buttons the bar has (MyButtonManager.NumButtons), or -1 if it can't be read.
		std::int32_t Count(Root* a_root);

		// Lays the bar out again (RefreshButtons), after buttons were shown or hidden.
		void Refresh(Root* a_root);

	private:
		bool Data(Root* a_root, bool a_shown, bool a_enabled, Value* a_data);

		const char*  _menu;
		const char*  _bar;
		const char*  _event;
		std::string  _label;
		const void*  _movie{ nullptr };
		// When the plugin first saw this movie, and how many frames since: buttons are only made once
		// the menu has settled (see Ensure).
		std::chrono::steady_clock::time_point _seenAt;
		std::uint32_t _frames{ 0 };
		RE::Scaleform::GFx::FunctionHandler* _function{ nullptr };
		std::int32_t _index{ -1 };  // in the bar; -1 when not added
		bool         _failed{ false };
		bool         _loggedFailure{ false };
		bool         _loggedKeyFailure{ false };
		bool         _keyHold{ false };  // the hold underline last written
		bool         _synced{ false };
		bool         _shown{ false };
		bool         _enabled{ false };
	};
}
