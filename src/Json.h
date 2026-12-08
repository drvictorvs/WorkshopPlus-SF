#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The little JSON the kept-markers menu (OSF UI) needs, without a JSON library: writing the replies
// and reading the requests' payloads.
namespace WSA::Json
{
	// a_text as a JSON string, quotes included. a_text is UTF-8 and passes through as it is; quotes,
	// backslashes and control characters are escaped. Text that isn't valid UTF-8 should go through
	// Clean first (a JSON parser rejects it).
	std::string Quote(std::string_view a_text);

	// a_text as one line of valid UTF-8, at most a_max bytes: control characters and line separators
	// become spaces, bytes that aren't UTF-8 become '?'; a cut falls between characters.
	std::string Clean(std::string_view a_text, std::size_t a_max = 1024);

	// The string members of a JSON object, in order ({"a":"x","b":1} gives a = x; members whose
	// value isn't a string are skipped). Nullopt if a_json isn't one object.
	std::optional<std::vector<std::pair<std::string, std::string>>> StringMembers(std::string_view a_json);
}
