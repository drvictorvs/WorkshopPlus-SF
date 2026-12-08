#include "MarkerFile.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <numeric>
#include <string>
#include <system_error>

namespace WSA::MarkerFile
{
	namespace
	{
		// The place name goes last and may hold spaces, but not the separators.
		std::string Clean(std::string_view a_text)
		{
			std::string text(a_text);
			std::ranges::replace_if(text, [](char c) { return c == '\t' || c == '\r' || c == '\n'; }, ' ');
			return text;
		}

		template <class T>
		bool Number(std::string_view a_text, T& a_out, int a_base = 10)
		{
			if (a_text.empty()) {
				return false;
			}
			const auto* const end = a_text.data() + a_text.size();
			std::from_chars_result result;
			if constexpr (std::is_floating_point_v<T>) {
				result = std::from_chars(a_text.data(), end, a_out);
			} else {
				result = std::from_chars(a_text.data(), end, a_out, a_base);
			}
			return result.ec == std::errc{} && result.ptr == end;
		}
	}

	std::string FormatLine(const Record& a_record)
	{
		// Floats in their shortest exact form, so they read back as the same value.
		return std::format("{:08X}\t{:08X}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", a_record.formID, a_record.base, a_record.x, a_record.y,
			a_record.z, a_record.beacon ? 1 : 0, a_record.refused, a_record.placed, a_record.lastSeen, Clean(a_record.place));
	}

	bool ParseLine(std::string_view a_line, Record& a_out)
	{
		while (!a_line.empty() && (a_line.back() == '\r' || a_line.back() == '\n')) {
			a_line.remove_suffix(1);
		}
		std::vector<std::string_view> fields;
		for (std::size_t start = 0;;) {
			const auto tab = a_line.find('\t', start);
			if (tab == std::string_view::npos || fields.size() == 9) {
				fields.push_back(a_line.substr(start));  // the place: the rest of the line
				break;
			}
			fields.push_back(a_line.substr(start, tab - start));
			start = tab + 1;
		}
		if (fields.size() != 10) {
			return false;
		}
		Record     r;
		int        beacon = 0;
		unsigned   refused = 0;
		const bool ok = Number(fields[0], r.formID, 16) && Number(fields[1], r.base, 16) && Number(fields[2], r.x) &&
		                Number(fields[3], r.y) && Number(fields[4], r.z) && Number(fields[5], beacon) && Number(fields[6], refused) &&
		                Number(fields[7], r.placed) && Number(fields[8], r.lastSeen);
		if (!ok || r.formID == 0 || (beacon != 0 && beacon != 1) || refused > 0xFF) {
			return false;
		}
		r.beacon = beacon == 1;
		r.refused = static_cast<std::uint8_t>(refused);
		r.place = std::string(fields[9]);
		a_out = std::move(r);
		return true;
	}

	std::string Format(const std::vector<Record>& a_records)
	{
		std::string text =
			"# Workshop Plus: the markers it placed and kept, written by the plugin (Delete them in OSF Settings, not here).\n"
			"# form ID\tbase\tx\ty\tz\tbeacon\trefusal\tplaced\tlast seen\tplace\n";
		for (const auto& record : a_records) {
			text += FormatLine(record);
			text += '\n';
		}
		return text;
	}

	std::vector<Record> Parse(std::istream& a_in, std::size_t* a_skipped)
	{
		std::vector<Record> records;
		std::size_t         skipped = 0;
		std::string         line;
		while (std::getline(a_in, line)) {
			const auto first = line.find_first_not_of(" \t\r\n");
			if (first == std::string::npos || line[first] == '#') {
				continue;
			}
			Record record;
			if (ParseLine(line, record)) {
				records.push_back(std::move(record));
			} else {
				++skipped;
			}
		}
		if (a_skipped) {
			*a_skipped = skipped;
		}
		return records;
	}

	void Trim(std::vector<Record>& a_records, std::size_t a_max)
	{
		if (a_records.size() <= a_max) {
			return;
		}
		// Drop the ones seen longest ago, keeping the rest in their order.
		std::vector<std::size_t> order(a_records.size());
		std::iota(order.begin(), order.end(), std::size_t{ 0 });
		std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return a_records[a].lastSeen < a_records[b].lastSeen; });
		std::vector<bool> drop(a_records.size(), false);
		for (std::size_t i = 0; i < a_records.size() - a_max; ++i) {
			drop[order[i]] = true;
		}
		std::vector<Record> kept;
		kept.reserve(a_max);
		for (std::size_t i = 0; i < a_records.size(); ++i) {
			if (!drop[i]) {
				kept.push_back(std::move(a_records[i]));
			}
		}
		a_records = std::move(kept);
	}
}
