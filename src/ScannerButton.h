#pragma once

// A Decorate button on the hand scanner's button bar, next to the outpost button. The plugin creates
// it in the loaded scanner menu through Scaleform each time the scanner opens (the menu file, vanilla
// or a replacement, is not changed). It shows the outpost button's key with the label sDecorateLabel
// and the decorate key's name; clicking it, or the decorate key with the outpost button's key, opens
// a decorate workshop where you are. It is hidden while the outpost button itself reads Decorate (in
// an outpost's area) and whenever the outpost button is hidden.
namespace WSA::ScannerButton
{
	// Once per frame, after the game advances its menus.
	void Update();
}
