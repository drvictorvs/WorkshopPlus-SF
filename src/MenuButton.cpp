#include "MenuButton.h"

namespace WSA::MenuButton
{
	namespace
	{
		constexpr auto kEventClass = "Shared.Components.ButtonControls.ButtonData.UserEventData";
		constexpr auto kDataClass = "Shared.Components.ButtonControls.ButtonData.ButtonBaseData";
		constexpr auto kButtonClass = "BasicButton";

		std::int32_t NumButtons(Value& a_bar)
		{
			Value manager, count;
			if (!a_bar.GetMember("MyButtonManager", &manager) || !manager.IsObject() || !manager.GetMember("NumButtons", &count)) {
				return -1;
			}
			if (count.IsInt()) {
				return count.GetInt();
			}
			if (count.IsUInt()) {
				return static_cast<std::int32_t>(count.GetUInt());
			}
			if (count.IsNumber()) {
				return static_cast<std::int32_t>(count.GetNumber());
			}
			return -1;
		}
	}

	Root* Button::Movie()
	{
		auto* const ui = RE::UI::GetSingleton();
		if (!ui) {
			return nullptr;
		}
		const RE::BSFixedString name{ _menu };
		if (!ui->IsMenuOpen(name)) {
			_movie = nullptr;
			return nullptr;
		}
		const auto movie = ui->GetMenuMovie(name);
		if (!movie || !movie->asMovieRoot) {
			return nullptr;
		}
		if (_movie != movie.get()) {
			_movie = movie.get();
			_index = -1;
			_failed = false;
			_synced = false;
			_seenAt = std::chrono::steady_clock::now();
			_frames = 0;
		} else if (_frames < std::numeric_limits<std::uint32_t>::max()) {
			++_frames;
		}
		return movie->asMovieRoot.get();
	}

	bool Button::Data(Root* a_root, bool a_shown, bool a_enabled, Value* a_data)
	{
		Value function;
		a_root->CreateFunction(&function, _function, nullptr);
		const Value eventArgs[]{ Value(_event), function };
		Value       event;
		a_root->CreateObject(&event, kEventClass, eventArgs, 2);
		if (!event.IsObject()) {
			return false;
		}
		const Value dataArgs[]{ Value(_label.c_str()), event, Value(a_enabled), Value(a_shown) };
		a_root->CreateObject(a_data, kDataClass, dataArgs, 4);
		return a_data->IsObject();
	}

	bool Button::Ensure(Root* a_root, const std::string& a_label, RE::Scaleform::GFx::FunctionHandler* a_function)
	{
		if (_index >= 0) {
			return true;
		}
		if (_failed) {
			return false;
		}
		if (_frames < 15 || std::chrono::steady_clock::now() - _seenAt < std::chrono::milliseconds(500)) {
			return false;  // let the menu finish opening first
		}
		const auto fail = [&](std::string_view a_why) {
			_failed = true;
			if (!_loggedFailure) {
				_loggedFailure = true;
				REX::WARN("{} button \"{}\": {}", _menu, a_label, a_why);
			}
			return false;
		};

		Value bar;
		if (!a_root->GetVariable(&bar, _bar) || !bar.IsObject()) {
			return fail(std::format("no {}", _bar));
		}
		_label = a_label;
		_function = a_function;
		const auto index = NumButtons(bar);
		if (index < 0) {
			return fail("the bar has no MyButtonManager.NumButtons");
		}
		if (index == 0) {
			return false;  // the menu hasn't put its own buttons on the bar yet
		}
		Value data;
		if (!Data(a_root, false, true, &data)) {
			return fail("could not create its data");
		}
		Value button;
		a_root->CreateObject(&button, kButtonClass);
		if (!button.IsObject()) {
			return fail("could not create a BasicButton");
		}
		const Value args[]{ button, data };
		if (!bar.Invoke("AddButtonWithData", nullptr, args, 2) || NumButtons(bar) != index + 1) {
			return fail("AddButtonWithData failed");
		}
		_index = index;
		_synced = false;
		REX::INFO("{}: added the \"{}\" button (bar index {})", _menu, _label, _index);
		return true;
	}

	void Button::Set(Root* a_root, bool a_shown, bool a_enabled)
	{
		if (_index < 0 || (_synced && a_shown == _shown && a_enabled == _enabled)) {
			return;
		}
		Value bar, button, data;
		if (!a_root->GetVariable(&bar, _bar) || !bar.IsObject()) {
			return;
		}
		const Value index(_index);
		if (!bar.Invoke("GetButton", &button, &index, 1) || !button.IsObject() || !Data(a_root, a_shown, a_enabled, &data)) {
			return;
		}
		button.Invoke("SetButtonData", nullptr, &data, 1);
		bar.Invoke("RefreshButtons");
		_synced = true;
		_shown = a_shown;
		_enabled = a_enabled;
	}

	void Button::SetKey(Root* a_root, const std::string& a_key, bool a_hold)
	{
		if (_index < 0 || !_shown || a_key.empty()) {
			return;
		}
		// The key cap: the button's public PCButton_mc holds the PCButton component
		// (ButtonInstance_mc), whose public SetText is what the button itself calls with the key's name.
		Value bar, button, clip, cap, field, text;
		const Value index(_index);
		if (!a_root->GetVariable(&bar, _bar) || !bar.IsObject() || !bar.Invoke("GetButton", &button, &index, 1) || !button.IsObject()) {
			return;
		}
		const auto fail = [&](std::string_view a_why) {
			if (!_loggedKeyFailure) {
				_loggedKeyFailure = true;
				REX::WARN("{} button \"{}\": no key cap ({})", _menu, _label, a_why);
			}
		};
		if (!button.GetMember("PCButton_mc", &clip) || !clip.IsObject() || !clip.GetMember("ButtonInstance_mc", &cap) || !cap.IsObject()) {
			return fail("no PCButton_mc.ButtonInstance_mc");
		}
		if (cap.GetMember("PCButton_tf", &field) && field.IsObject() && field.GetMember("text", &text) && text.IsString() &&
			a_key == text.GetString() && a_hold == _keyHold) {
			return;
		}
		const Value key(a_key.c_str());
		if (!cap.Invoke("SetText", nullptr, &key, 1)) {
			return fail("SetText failed");
		}
		// PCButton's public setter: the hold underline. Written either way, so switching the door key
		// from hold to a press in play takes it off again.
		cap.SetMember("holdArrowVisible", Value(a_hold));
		_keyHold = a_hold;
		// Lay the key cap and label out again, as the button does when its key changes.
		const Value alignment("alignment"), background("background");
		button.Invoke("invalidate", nullptr, &alignment, 1);
		button.Invoke("invalidate", nullptr, &background, 1);
		bar.Invoke("RefreshButtons");
	}

	bool Button::Other(Root* a_root, std::int32_t a_index, Value* a_button)
	{
		Value bar;
		if (!a_root->GetVariable(&bar, _bar) || !bar.IsObject()) {
			return false;
		}
		const Value index(a_index);
		return bar.Invoke("GetButton", a_button, &index, 1) && a_button->IsObject();
	}

	std::int32_t Button::Count(Root* a_root)
	{
		Value bar;
		if (!a_root->GetVariable(&bar, _bar) || !bar.IsObject()) {
			return -1;
		}
		return NumButtons(bar);
	}

	void Button::Refresh(Root* a_root)
	{
		Value bar;
		if (a_root->GetVariable(&bar, _bar) && bar.IsObject()) {
			bar.Invoke("RefreshButtons");
		}
	}

	bool Button::Shown(const Value& a_button)
	{
		Value visible;
		return a_button.GetMember("visible", &visible) && visible.IsBoolean() && visible.GetBoolean();
	}
}
