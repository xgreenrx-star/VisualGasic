extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var script = load("res://helper_method_callable.vg")
	if script == null:
		_fail("helper_method_callable.vg failed to load")
		return
	var node := Node.new()
	node.set_script(script)
	root.add_child(node)
	var handler = node.record
	if typeof(handler) != TYPE_CALLABLE:
		_fail("node.record is %s, expected Callable" % [handler])
		return
	handler.call("from-gdscript")
	if int(node.hits) != 1:
		_fail("Callable invoke did not run record, hits=%s" % [node.hits])
		return
	var deferred = node._submit_deferred_values
	if typeof(deferred) != TYPE_CALLABLE:
		_fail("node._submit_deferred_values is %s, expected Callable" % [deferred])
		return
	deferred.call(4)
	if int(node.hits) != 5:
		_fail("underscore Callable invoke failed, hits=%s" % [node.hits])
		return
	print("PASS: gdscript_vg_method_callable")
	quit()
