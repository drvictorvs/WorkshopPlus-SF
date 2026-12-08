#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// The OSF Settings schema and values for the kept-markers section (MarkerList), as JSON text, without
// engine types (tests check them against OSF Settings' own schema).
namespace WSA::MarkerSchema
{
	inline constexpr const char* kKeep = "keep";
	inline constexpr const char* kDelete = "delete";

	struct Row
	{
		std::string key;    // the setting key ("marker" and the form ID in hex)
		std::string label;  // the row's text
		std::string hint;   // the details pane's text
		bool        deleting{ false };  // set to Delete and not yet removed
	};

	// One enum setting per row (Keep, Delete; Keep by default) in the group a_group, on the page of
	// a_host when it isn't empty (extends).
	std::string Build(const std::string& a_title, const std::string& a_description, const std::string& a_host,
		const std::string& a_group, const std::vector<Row>& a_rows);

	// The values: each row's key, "delete" or "keep".
	std::string Values(const std::vector<Row>& a_rows);

	// a_text as OSF Settings takes text: one line of valid UTF-8, at most a_max bytes. Control
	// characters and line separators become spaces, bytes that aren't UTF-8 become '?'; a cut falls
	// between characters.
	std::string OneLine(std::string_view a_text, std::size_t a_max = 1024);
}
