#include "Json.h"

#include <algorithm>
#include <cstdint>
#include <format>

namespace WSA::Json
{
	namespace
	{
		class Reader
		{
		public:
			explicit Reader(std::string_view a_text) :
				_text(a_text) {}

			void Space()
			{
				while (_at < _text.size() && (_text[_at] == ' ' || _text[_at] == '\t' || _text[_at] == '\r' || _text[_at] == '\n')) {
					++_at;
				}
			}

			bool Take(char a_c)
			{
				Space();
				if (_at < _text.size() && _text[_at] == a_c) {
					++_at;
					return true;
				}
				return false;
			}

			char Peek()
			{
				Space();
				return _at < _text.size() ? _text[_at] : '\0';
			}

			bool AtEnd()
			{
				Space();
				return _at == _text.size();
			}

			// A string (the opening quote next), decoded to UTF-8.
			std::optional<std::string> String()
			{
				if (!Take('"')) {
					return std::nullopt;
				}
				std::string out;
				while (_at < _text.size()) {
					const char c = _text[_at++];
					if (c == '"') {
						return out;
					}
					if (static_cast<unsigned char>(c) < 0x20) {
						return std::nullopt;
					}
					if (c != '\\') {
						out += c;
						continue;
					}
					if (_at >= _text.size()) {
						return std::nullopt;
					}
					switch (const char e = _text[_at++]) {
					case '"':
					case '\\':
					case '/':
						out += e;
						break;
					case 'b':
						out += '\b';
						break;
					case 'f':
						out += '\f';
						break;
					case 'n':
						out += '\n';
						break;
					case 'r':
						out += '\r';
						break;
					case 't':
						out += '\t';
						break;
					case 'u':
						{
							auto code = Hex4();
							if (!code) {
								return std::nullopt;
							}
							if (*code >= 0xD800 && *code < 0xDC00) {
								// A surrogate pair.
								if (_at + 1 < _text.size() && _text[_at] == '\\' && _text[_at + 1] == 'u') {
									_at += 2;
									const auto low = Hex4();
									if (!low || *low < 0xDC00 || *low >= 0xE000) {
										return std::nullopt;
									}
									*code = 0x10000 + ((*code - 0xD800) << 10) + (*low - 0xDC00);
								} else {
									return std::nullopt;
								}
							} else if (*code >= 0xDC00 && *code < 0xE000) {
								return std::nullopt;
							}
							Utf8(*code, out);
							break;
						}
					default:
						return std::nullopt;
					}
				}
				return std::nullopt;
			}

			// Skips any value: string, number, true/false/null, object or array.
			bool SkipValue()
			{
				const char c = Peek();
				if (c == '"') {
					return String().has_value();
				}
				if (c == '{' || c == '[') {
					const char close = c == '{' ? '}' : ']';
					++_at;
					if (Take(close)) {
						return true;
					}
					for (;;) {
						if (c == '{') {
							if (!String() || !Take(':')) {
								return false;
							}
						}
						if (!SkipValue()) {
							return false;
						}
						if (Take(close)) {
							return true;
						}
						if (!Take(',')) {
							return false;
						}
					}
				}
				// A number or a literal: up to the next delimiter.
				const auto start = _at;
				while (_at < _text.size() && std::string_view(",}] \t\r\n").find(_text[_at]) == std::string_view::npos) {
					++_at;
				}
				return _at > start;
			}

		private:
			std::optional<std::uint32_t> Hex4()
			{
				if (_at + 4 > _text.size()) {
					return std::nullopt;
				}
				std::uint32_t value = 0;
				for (int i = 0; i < 4; ++i) {
					const char c = _text[_at++];
					value <<= 4;
					if (c >= '0' && c <= '9') {
						value |= static_cast<std::uint32_t>(c - '0');
					} else if (c >= 'a' && c <= 'f') {
						value |= static_cast<std::uint32_t>(c - 'a' + 10);
					} else if (c >= 'A' && c <= 'F') {
						value |= static_cast<std::uint32_t>(c - 'A' + 10);
					} else {
						return std::nullopt;
					}
				}
				return value;
			}

			static void Utf8(std::uint32_t a_code, std::string& a_out)
			{
				if (a_code < 0x80) {
					a_out += static_cast<char>(a_code);
				} else if (a_code < 0x800) {
					a_out += static_cast<char>(0xC0 | (a_code >> 6));
					a_out += static_cast<char>(0x80 | (a_code & 0x3F));
				} else if (a_code < 0x10000) {
					a_out += static_cast<char>(0xE0 | (a_code >> 12));
					a_out += static_cast<char>(0x80 | ((a_code >> 6) & 0x3F));
					a_out += static_cast<char>(0x80 | (a_code & 0x3F));
				} else {
					a_out += static_cast<char>(0xF0 | (a_code >> 18));
					a_out += static_cast<char>(0x80 | ((a_code >> 12) & 0x3F));
					a_out += static_cast<char>(0x80 | ((a_code >> 6) & 0x3F));
					a_out += static_cast<char>(0x80 | (a_code & 0x3F));
				}
			}

			std::string_view _text;
			std::size_t      _at{ 0 };
		};
	}

	std::string Clean(std::string_view a_text, std::size_t a_max)
	{
		std::string out;
		out.reserve(std::min(a_text.size(), a_max));
		std::size_t i = 0;
		while (i < a_text.size()) {
			const auto c = static_cast<unsigned char>(a_text[i]);
			std::size_t   len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
			std::uint32_t code = len == 1 ? c : len == 2 ? (c & 0x1Fu) : len == 3 ? (c & 0x0Fu) : (c & 0x07u);
			bool          valid = len != 0 && i + len <= a_text.size();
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

	std::string Quote(std::string_view a_text)
	{
		std::string out;
		out.reserve(a_text.size() + 2);
		out += '"';
		for (const char c : a_text) {
			switch (c) {
			case '"':
				out += "\\\"";
				break;
			case '\\':
				out += "\\\\";
				break;
			case '\n':
				out += "\\n";
				break;
			case '\r':
				out += "\\r";
				break;
			case '\t':
				out += "\\t";
				break;
			default:
				if (static_cast<unsigned char>(c) < 0x20) {
					out += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
				} else {
					out += c;
				}
				break;
			}
		}
		out += '"';
		return out;
	}

	std::optional<std::vector<std::pair<std::string, std::string>>> StringMembers(std::string_view a_json)
	{
		Reader in(a_json);
		if (!in.Take('{')) {
			return std::nullopt;
		}
		std::vector<std::pair<std::string, std::string>> members;
		if (!in.Take('}')) {
			for (;;) {
				auto key = in.String();
				if (!key || !in.Take(':')) {
					return std::nullopt;
				}
				if (in.Peek() == '"') {
					auto value = in.String();
					if (!value) {
						return std::nullopt;
					}
					members.emplace_back(std::move(*key), std::move(*value));
				} else if (!in.SkipValue()) {
					return std::nullopt;
				}
				if (in.Take('}')) {
					break;
				}
				if (!in.Take(',')) {
					return std::nullopt;
				}
			}
		}
		if (!in.AtEnd()) {
			return std::nullopt;
		}
		return members;
	}
}
