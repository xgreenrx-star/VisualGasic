#ifndef VG_STRING_CONTRACTS_H
#define VG_STRING_CONTRACTS_H

#include <cmath>
#include <cstdint>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace VGStringContracts {

enum class Status { Unhandled, Ok, InvalidArgument };

inline int64_t find(const godot::String &text, const godot::String &needle, int64_t from, bool text_compare) {
	return text_compare ? text.findn(needle, from) : text.find(needle, from);
}

// Dispatch receives already-evaluated arguments. InvalidArgument supplies an
// error message for the caller to raise using the runtime's normal error path.
inline Status dispatch(const godot::String &name, const godot::Array &args,
		godot::Variant &result, godot::String &error) {
	using namespace godot;
	const String method = name.to_lower();
	const int64_t argc = args.size();
	if (method != "instr" && method != "instrrev" && method != "replace" &&
			method != "split" && method != "join") {
		return Status::Unhandled;
	}

	int64_t min_args = 0;
	int64_t max_args = 0;
	if (method == "instr" || method == "instrrev") {
		min_args = 2;
		max_args = 4;
	} else if (method == "replace") {
		min_args = 3;
		max_args = 6;
	} else if (method == "split") {
		min_args = 1;
		max_args = 4;
	} else {
		min_args = 1;
		max_args = 2;
	}
	if (argc < min_args || argc > max_args) {
		error = method + String(": invalid argument count");
		return Status::InvalidArgument;
	}

	if (method == "instr") {
		const bool has_start = argc >= 3;
		int64_t start = has_start ? int64_t(args[0]) : 1;
		const String text = args[has_start ? 1 : 0];
		const String needle = args[has_start ? 2 : 1];
		const int64_t compare = argc == 4 ? int64_t(args[3]) : 0;
		if (compare != 0 && compare != 1) {
			error = "InStr: compare must be 0 or 1";
			return Status::InvalidArgument;
		}
		// Preserve VG's existing behavior for start values below one.
		if (start < 1) start = 1;
		if (start > text.length()) {
			result = int64_t(0);
		} else if (needle.is_empty()) {
			result = start;
		} else {
			const int64_t pos = find(text, needle, start - 1, compare == 1);
			result = pos < 0 ? int64_t(0) : pos + 1;
		}
		return Status::Ok;
	}

	if (method == "instrrev") {
		const String text = args[0];
		const String needle = args[1];
		int64_t start = argc >= 3 ? int64_t(args[2]) : -1;
		const int64_t compare = argc == 4 ? int64_t(args[3]) : 0;
		if (start < -1 || (compare != 0 && compare != 1)) {
			error = "InStrRev: invalid start or compare";
			return Status::InvalidArgument;
		}
		if (start == -1) start = text.length();
		if (start == 0 || start > text.length()) {
			result = int64_t(0);
		} else if (needle.is_empty()) {
			result = start;
		} else if (needle.length() > start) {
			result = int64_t(0);
		} else {
			const int64_t last_start = start - needle.length();
			int64_t pos = find(text, needle, 0, compare == 1);
			int64_t last = -1;
			while (pos >= 0 && pos <= last_start) {
				last = pos;
				pos = find(text, needle, pos + 1, compare == 1);
			}
			result = last < 0 ? int64_t(0) : last + 1;
		}
		return Status::Ok;
	}

	if (method == "replace") {
		const String text = args[0];
		const String needle = args[1];
		const String replacement = args[2];
		const int64_t start = argc >= 4 ? int64_t(args[3]) : 1;
		const int64_t count = argc >= 5 ? int64_t(args[4]) : -1;
		const int64_t compare = argc >= 6 ? int64_t(args[5]) : 0;
		if (start < 1 || count < -1 || (compare != 0 && compare != 1)) {
			error = "Replace: invalid start, count, or compare";
			return Status::InvalidArgument;
		}
		if (start > text.length()) {
			result = String();
			return Status::Ok;
		}
		const String source = text.substr(start - 1);
		if (needle.is_empty() || count == 0) {
			result = source;
			return Status::Ok;
		}
		String output;
		int64_t from = 0;
		int64_t replaced = 0;
		while (count < 0 || replaced < count) {
			const int64_t pos = find(source, needle, from, compare == 1);
			if (pos < 0) break;
			output += source.substr(from, pos - from);
			output += replacement;
			from = pos + needle.length();
			++replaced;
		}
		output += source.substr(from);
		result = output;
		return Status::Ok;
	}

	if (method == "split") {
		const String text = args[0];
		const String delimiter = argc >= 2 ? String(args[1]) : String(" ");
		const int64_t limit = argc >= 3 ? int64_t(args[2]) : -1;
		const int64_t compare = argc >= 4 ? int64_t(args[3]) : 0;
		if (limit < -1 || (compare != 0 && compare != 1)) {
			error = "Split: invalid limit or compare";
			return Status::InvalidArgument;
		}
		Array output;
		if (limit == 0 || text.is_empty()) {
			result = output;
			return Status::Ok;
		}
		if (delimiter.is_empty() || limit == 1) {
			output.push_back(text);
			result = output;
			return Status::Ok;
		}
		int64_t from = 0;
		while (limit < 0 || output.size() < limit - 1) {
			const int64_t pos = find(text, delimiter, from, compare == 1);
			if (pos < 0) break;
			output.push_back(text.substr(from, pos - from));
			from = pos + delimiter.length();
		}
		output.push_back(text.substr(from));
		result = output;
		return Status::Ok;
	}

	const Variant input = args[0];
	const String delimiter = argc == 2 ? String(args[1]) : String(" ");
	if (input.get_type() == Variant::PACKED_STRING_ARRAY) {
		result = delimiter.join(PackedStringArray(input));
		return Status::Ok;
	}
	if (input.get_type() != Variant::ARRAY) {
		error = "Join: expected an array";
		return Status::InvalidArgument;
	}
	const Array values = input;
	PackedStringArray strings;
	for (int64_t i = 0; i < values.size(); ++i) {
		const Variant value = values[i];
		if (value.get_type() == Variant::FLOAT) {
			const double number = double(value);
			if (std::isfinite(number) && number == std::floor(number) &&
					number >= -9223372036854775808.0 && number < 9223372036854775808.0) {
				strings.push_back(String::num_int64(int64_t(number)));
				continue;
			}
		}
		strings.push_back(String(value));
	}
	result = delimiter.join(strings);
	return Status::Ok;
}

} // namespace VGStringContracts

#endif
