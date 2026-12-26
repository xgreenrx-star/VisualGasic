extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var script = load("res://helper_const_fn_collide.vg")
	if script == null:
		_fail("helper_const_fn_collide.vg failed to load")
		return
	var node := Node.new()
	node.set_script(script)
	root.add_child(node)
	var text: Array = node.friendly("from-gdscript")
	if text.size() != 2 or str(text[0]) != "called" or str(text[1]) != "from-gdscript":
		_fail("GDScript friendly() got %s" % [text])
		return
	print("PASS: gdscript_const_fn_collide_call")
	quit()
