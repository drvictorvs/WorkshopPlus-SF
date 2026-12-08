#pragma once

#include "Engine.h"

// The markers (workshops) the plugin placed: the ones placed in this game session, and the ones it kept
// in earlier sessions, which it remembers in Documents\My Games\Starfield\SFSE\WorkshopPlusSF\Markers.txt.
// SFSE has no co-save, so that file is shared by every save: a remembered marker only counts in a loaded
// game where its form ID is still a reference of the same base at the same place. Game thread only.
namespace WSA::Markers
{
	struct Marker
	{
		std::uint32_t formID{ 0 };
		std::uint32_t base{ 0 };
		Engine::Vec3  position;
		bool          beacon{ false };    // made from the outpost beacon: it is an outpost
		std::uint8_t  refused{ 0 };       // the game's refusal where it was placed (0: none)
		std::int64_t  placed{ 0 };        // Unix seconds
		std::int64_t  lastSeen{ 0 };      // Unix seconds, in a loaded game
		std::string   place;              // the player's location where it was placed (may be empty)
		bool          recorded{ false };  // in Markers.txt: it stayed when workshop mode last ended on it
		bool          removed{ false };   // the plugin removed it in this session
		std::optional<bool> keep;         // the player's choice for when workshop mode ends on it
		bool          announced{ false };  // the refusal warning was shown (or it's from an earlier session)
	};

	// Reads Markers.txt (at plugin load).
	void Load();

	// The plugin's marker that a_ref is, or null: one placed in this session or remembered, whose form
	// ID, base and position a_ref still has. Removed ones count (the caller checks whether a_ref is
	// deleted).
	Marker* Find(RE::TESObjectREFR* a_ref);

	// The plugin placed a_ref now (where the player is, a_place: the player's location's name).
	Marker& Add(RE::TESObjectREFR* a_ref, bool a_beacon, std::uint8_t a_refused, std::string a_place);

	// Workshop mode ended on a_marker and it stays: remembered (Markers.txt is written).
	void Keep(Marker& a_marker, RE::TESObjectREFR* a_ref);

	// The plugin removed a_marker: no longer remembered.
	void Forget(Marker& a_marker);

	// The remembered markers in the loaded game: references that exist, aren't deleted or disabled, and
	// still match. Notes them as seen.
	struct Live
	{
		Marker*            marker;
		RE::TESObjectREFR* ref;
	};
	std::vector<Live> Kept();

	// The newest of the plugin's markers in an interior cell that is still there (placed in this
	// session or kept, not removed, deleted or disabled), if any.
	std::optional<Live> InCell(const void* a_cell);

	// Changes whenever the remembered markers change (kept, forgotten).
	std::uint64_t Revision();

	// A short name for a marker's kind ("decoration marker", "outpost beacon").
	std::string_view KindName(const Marker& a_marker);
}
