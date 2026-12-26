extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var script = load("res://helper_typed_array_return.vg")
	if script == null:
		_fail("helper_typed_array_return.vg failed to load")
		return
	var methods: Array = script.get_script_method_list()
	var info := {}
	for method in methods:
		if str(method.get("name", "")) == "busy_reasons":
			info = method
			break
	if info.is_empty():
		_fail("busy_reasons missing from script method list")
		return
	var ret: Dictionary = info.get("return", {})
	if int(ret.get("type", -1)) != TYPE_ARRAY:
		_fail("busy_reasons return type is %s, expected Array" % [ret])
		return
	if str(ret.get("hint_string", "")) != "String":
		_fail("busy_reasons hint_string is %s, expected String" % [ret.get("hint_string", "")])
		return
	print("PASS: gdscript_vg_typed_array_return_meta")

	var node := Node.new()
	node.set_script(script)
	root.add_child(node)
	var reasons: Array[String] = node.busy_reasons()
	if reasons.size() != 2 or reasons[0] != "Service request check" or reasons[1] != "Labor dashboard":
		_fail("typed Array[String] assignment got %s" % [reasons])
		return
	print("PASS: gdscript_vg_typed_array_return_assign")
	node.queue_free()
	quit(0)
