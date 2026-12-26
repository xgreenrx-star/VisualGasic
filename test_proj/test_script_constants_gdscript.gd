extends SceneTree

func _initialize() -> void:
	var script = load("res://test_suite/helper_script_constants.vg")
	if script == null:
		print("FAIL: load_constant_script")
		quit(1)
		return
	print("PASS: load_constant_script")
	if script.MAX_SIZE != 100:
		print("FAIL: script_const_integer")
		quit(1)
		return
	print("PASS: script_const_integer")
	if script.GREETING != "Hello":
		print("FAIL: script_const_string")
		quit(1)
		return
	print("PASS: script_const_string")
	var colors = script.RESULT_COLORS
	if typeof(colors) != TYPE_DICTIONARY or not colors.has("Pass"):
		print("FAIL: script_const_dictionary")
		quit(1)
		return
	print("PASS: script_const_dictionary")
	if colors["Pass"][1] != Color("#185b35"):
		print("FAIL: script_const_dictionary_color")
		quit(1)
		return
	print("PASS: script_const_dictionary_color")
	var constant_map: Dictionary = script.get_script_constant_map()
	if constant_map.get("MAX_SIZE") != 100:
		print("FAIL: script_constant_map")
		quit(1)
		return
	print("PASS: script_constant_map")
	if script.Pass != 1 or script.Fail != 2:
		print("FAIL: script_enum_values")
		quit(1)
		return
	print("PASS: script_enum_values")
	var node = script.new()
	root.add_child(node)
	if node.MAX_SIZE != 100:
		print("FAIL: instance_const_integer")
		quit(1)
		return
	print("PASS: instance_const_integer")
	node.queue_free()
	quit(0)
