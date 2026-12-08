#include "MarkerSchema.h"

#include "Json.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace WSA::MarkerSchema
{
	std::string OneLine(std::string_view a_text, std::size_t a_max)
	{
		std::string out;
		out.reserve(std::min(a_text.size(), a_max));
		std::size_t i = 0;
		while (i < a_text.size()) {
			const auto c = static_cast<unsigned char>(a_text[i]);
			std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
			std::uint32_t code = len == 1 ? c : len == 2 ? (c & 0x1Fu) : len == 3 ? (c & 0x0Fu) : (c & 0x07u);
			bool valid = len != 0 && i + len <= a_text.size();
			for (std::size_t k = 1; valid && k < len; ++k) {
				const auto b = static_cast<unsigned char>(a_text[i + k]);
				valid = (b & 0xC0) == 0x80;
				code = (code << 6) | (b & 0x3Fu);
			}
			// Overlong forms, surrogates and values past Unicode aren't UTF-8.
			valid = valid && !(len == 2 && code < 0x80) && !(len == 3 && code < 0x800) && !(len == 4 && (code < 0x10000 || code > 0x10FFFF)) &&
			        !(code >= 0xD800 && code < 0xE000);
			std::string_view piece;
			if (!valid) {
				piece = "?";
				len = 1;
			} else if (code < 0x20 || (code >= 0x7F && code <= 0x9F) || code == 0x2028 || code == 0x2029) {
				piece = " ";
			} else {
				piece = a_text.substr(i, len);
			}
			if (out.size() + piece.size() > a_max) {
				break;
			}
			out += piece;
			i += len;
		}
		return out;
	}

	std::string Build(const std::string& a_title, const std::string& a_description, const std::string& a_host,
		const std::string& a_group, const std::vector<Row>& a_rows)
	{
		using Json::Quote;
		std::string text = "{\"schemaVersion\":1,\"title\":" + Quote(OneLine(a_title, 256)) + ",\"description\":" + Quote(OneLine(a_description));
		if (!a_host.empty()) {
			text += ",\"extends\":" + Quote(a_host);
		}
		text += ",\"groups\":{" + Quote(a_group) + ":[";
		bool first = true;
		for (const auto& row : a_rows) {
			if (!std::exchange(first, false)) {
				text += ',';
			}
			text += "{\"key\":" + Quote(row.key) + ",\"type\":\"enum\",\"label\":" + Quote(OneLine(row.label, 256)) + ",\"hint\":" + Quote(OneLine(row.hint)) +
			        ",\"default\":" + Quote(kKeep) + ",\"options\":{" + Quote(kKeep) + ":\"Keep\"," + Quote(kDelete) + ":\"Delete\"}}";
		}
		text += "]}}";
		return text;
	}

	std::string Values(const std::vector<Row>& a_rows)
	{
		std::string text = "{";
		bool        first = true;
		for (const auto& row : a_rows) {
			if (!std::exchange(first, false)) {
				text += ',';
			}
			text += Json::Quote(row.key) + ':' + Json::Quote(row.deleting ? kDelete : kKeep);
		}
		text += '}';
		return text;
	}
}
