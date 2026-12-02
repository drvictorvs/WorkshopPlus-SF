#pragma once

// A Decorate button on the hand scanner's button bar, next to the outpost button. The plugin adds it
// to the loaded scanner menu through Scaleform each time the scanner opens (the menu file, vanilla or
// a replacement, is not changed). Its key cap shows its key (iDecorateButtonKey, J by default),
// which the plugin watches while the scanner is open; clicking it works too. Either opens a decorate
// workshop where you are. It is hidden while the outpost button itself reads Decorate (in an
// outpost's area) and whenever the outpost button is hidden.
namespace WSA::ScannerButton
{
	// Once per frame, after the game advances its menus.
	void Update();
}
