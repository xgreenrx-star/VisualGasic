#ifndef VG_ARRAY_BOUND_CONTRACTS_H
#define VG_ARRAY_BOUND_CONTRACTS_H

#include <cstdint>
#include <vector>

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/packed_vector4_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace vg_array_bounds {

enum class Result {
	OK,
	INVALID_DIMENSION,
	NOT_ARRAY,
	UNOBSERVABLE_DIMENSION,
	NON_RECTANGULAR,
	CYCLIC,
};

inline bool sequence_size(const godot::Variant &value, int64_t &size) {
	using namespace godot;
	switch (value.get_type()) {
		case Variant::ARRAY: size = ((Array)value).size(); return true;
		case Variant::PACKED_BYTE_ARRAY: size = ((PackedByteArray)value).size(); return true;
		case Variant::PACKED_INT32_ARRAY: size = ((PackedInt32Array)value).size(); return true;
		case Variant::PACKED_INT64_ARRAY: size = ((PackedInt64Array)value).size(); return true;
		case Variant::PACKED_FLOAT32_ARRAY: size = ((PackedFloat32Array)value).size(); return true;
		case Variant::PACKED_FLOAT64_ARRAY: size = ((PackedFloat64Array)value).size(); return true;
		case Variant::PACKED_STRING_ARRAY: size = ((PackedStringArray)value).size(); return true;
		case Variant::PACKED_VECTOR2_ARRAY: size = ((PackedVector2Array)value).size(); return true;
		case Variant::PACKED_VECTOR3_ARRAY: size = ((PackedVector3Array)value).size(); return true;
		case Variant::PACKED_COLOR_ARRAY: size = ((PackedColorArray)value).size(); return true;
		case Variant::PACKED_VECTOR4_ARRAY: size = ((PackedVector4Array)value).size(); return true;
		default: return false;
	}
}

// Inspect all observable branches up to the requested 1-based dimension.
// Empty outer arrays carry no information about inner dimensions; ragged
// arrays have no single bound. The caller chooses how to report those cases.
inline Result extent(const godot::Variant &value, int64_t dimension, int64_t &out_size) {
	using namespace godot;
	if (dimension < 1) return Result::INVALID_DIMENSION;

	struct Frame {
		Array elements;
		int64_t next_index;
	};
	std::vector<Frame> stack;
	std::vector<int64_t> sizes;
	Variant current = value;
	int64_t depth = 1;
	for (;;) {
		if (current.get_type() == Variant::ARRAY) {
			for (const Frame &frame : stack) {
				if (UtilityFunctions::is_same(current, frame.elements)) {
					return Result::CYCLIC;
				}
			}
		}
		int64_t size = 0;
		if (!sequence_size(current, size)) {
			return depth == 1 ? Result::NOT_ARRAY : Result::UNOBSERVABLE_DIMENSION;
		}
		if (static_cast<size_t>(depth) > sizes.size()) {
			sizes.push_back(size);
		} else if (sizes[static_cast<size_t>(depth - 1)] != size) {
			return Result::NON_RECTANGULAR;
		}

		if (depth < dimension) {
			if (size == 0 || current.get_type() != Variant::ARRAY) {
				return Result::UNOBSERVABLE_DIMENSION;
			}
			Array elements = current;
			current = elements[0];
			stack.push_back({ elements, 1 });
			++depth;
			continue;
		}

		while (!stack.empty() && stack.back().next_index >= stack.back().elements.size()) {
			stack.pop_back();
		}
		if (stack.empty()) {
			out_size = sizes[static_cast<size_t>(dimension - 1)];
			return Result::OK;
		}
		Frame &frame = stack.back();
		current = frame.elements[frame.next_index++];
		depth = static_cast<int64_t>(stack.size()) + 1;
	}
}

} // namespace vg_array_bounds

#endif
