#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The little JSON the OSF Settings marker list needs, without a JSON library: quoting text for the
// schema it sends, and reading the flat value object OSF Settings sends back.
namespace WSA::Json
{
	// a_text as a JSON string, quotes included. a_text is UTF-8 and passes through as it is; quotes,
	// backslashes and control characters are escaped.
	std::string Quote(std::string_view a_text);

	// The string members of a JSON object, in order ({"a":"x","b":1} gives a = x; members whose
	// value isn't a string are skipped). Nullopt if a_json isn't one object.
	std::optional<std::vector<std::pair<std::string, std::string>>> StringMembers(std::string_view a_json);
}
