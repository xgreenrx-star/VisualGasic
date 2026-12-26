extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var child_script = load("res://helper_inherit_event_child.vg")
	if child_script == null:
		_fail("could not load child script")
		return
	if not child_script.has_script_signal("pinged"):
		# Script resource API: instance has_signal is the runtime check.
		pass
	var node = child_script.new()
	root.add_child(node)
	if not node.has_signal("pinged"):
		_fail("inherited Event pinged is missing from child instance")
		return
	print("PASS: inherit_event_has_signal")
	var received := [-1]
	node.pinged.connect(func(value): received[0] = value)
	node.fire_child(9)
	if received[0] != 9:
		_fail("inherited RaiseEvent did not emit pinged, got %s" % [received[0]])
		return
	print("PASS: inherit_event_raise")
	node.queue_free()
	quit(0)
