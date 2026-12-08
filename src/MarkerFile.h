#pragma once

#include <cstdint>
#include <istream>
#include <string>
#include <string_view>
#include <vector>

// The file that remembers the markers the plugin kept (Markers.txt), without engine types: Markers.cpp
// reads and writes it, and tests can check it on its own.
//
// One marker per line, tab-separated: form ID, base form ID (hex), x, y, z, beacon (1/0), the game's
// refusal status where it was placed, when it was placed and when it was last seen in a loaded game
// (Unix seconds), and the place's name (last, so it may hold spaces). Lines starting with # are
// comments. SFSE has no co-save, so the file is shared by every save: a line only counts in a game where
// its form ID is still a reference of that base at that position.
namespace WSA::MarkerFile
{
	struct Record
	{
		std::uint32_t formID{ 0 };
		std::uint32_t base{ 0 };
		float         x{ 0.0F };
		float         y{ 0.0F };
		float         z{ 0.0F };
		bool          beacon{ false };
		std::uint8_t  refused{ 0 };
		std::int64_t  placed{ 0 };
		std::int64_t  lastSeen{ 0 };
		std::string   place;

		bool operator==(const Record&) const = default;
	};

	// The file's text: a comment header, then one line per record.
	std::string Format(const std::vector<Record>& a_records);

	// The records in a file's text. Lines that don't parse are skipped (counted in a_skipped if given).
	std::vector<Record> Parse(std::istream& a_in, std::size_t* a_skipped = nullptr);

	// One record's line, and back.
	std::string FormatLine(const Record& a_record);
	bool        ParseLine(std::string_view a_line, Record& a_out);

	// At most a_max records: the ones seen most recently stay (ties: the later in the list).
	void Trim(std::vector<Record>& a_records, std::size_t a_max);
}
