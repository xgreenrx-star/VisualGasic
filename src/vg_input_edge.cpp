#include "vg_input_edge.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/input.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/templates/hash_set.hpp>

using namespace godot;

namespace {

uint64_t s_frame = UINT64_MAX;
HashSet<Key> s_tracked_keys;
HashSet<Key> s_pressed_end_of_prev_frame;
HashSet<Key> s_pressed_this_frame;

void sync_frame() {
	Engine *engine = Engine::get_singleton();
	if (!engine) {
		return;
	}
	uint64_t frame = engine->get_process_frames();
	Input *input = Input::get_singleton();
	if (!input) {
		return;
	}
	if (frame != s_frame) {
		if (s_frame != UINT64_MAX) {
			s_pressed_end_of_prev_frame = s_pressed_this_frame;
		}
		s_frame = frame;
		s_pressed_this_frame.clear();
	}
	for (Key key : s_tracked_keys) {
		if (input->is_key_pressed(key) || input->is_physical_key_pressed(key)) {
			s_pressed_this_frame.insert(key);
		} else {
			s_pressed_this_frame.erase(key);
		}
	}
}

// Sample tracked keys every frame so edges stay correct when a script
// does not query a key on every frame.
void track_key(Key p_key) {
	s_tracked_keys.insert(p_key);
	SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
	const Callable sampler = callable_mp_static(&sync_frame);
	if (tree && !tree->is_connected("process_frame", sampler)) {
		tree->connect("process_frame", sampler);
	}
}

} // namespace

bool VGInputEdge::is_key_down(Key p_key) {
	Input *input = Input::get_singleton();
	if (!input) {
		return false;
	}
	track_key(p_key);
	sync_frame();
	return input->is_key_pressed(p_key) || input->is_physical_key_pressed(p_key);
}

bool VGInputEdge::is_key_just_pressed(Key p_key) {
	return is_key_down(p_key) && !s_pressed_end_of_prev_frame.has(p_key);
}

bool VGInputEdge::is_key_just_released(Key p_key) {
	return !is_key_down(p_key) && s_pressed_end_of_prev_frame.has(p_key);
}
