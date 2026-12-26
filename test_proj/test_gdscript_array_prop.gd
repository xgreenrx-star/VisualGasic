extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var node = load("res://helper_array_prop.vg").new()
	root.add_child(node)
	if typeof(node.requests) != TYPE_ARRAY or not node.requests.is_empty():
		_fail("typed Array property default is " + str(node.requests))
		return
	print("PASS: gdscript_vg_array_property_default")
	node.queue_free()
	quit(0)
