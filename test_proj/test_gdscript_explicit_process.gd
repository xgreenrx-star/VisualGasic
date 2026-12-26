extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var script = load("res://helper_explicit_process.vg")
	if script == null:
		_fail("helper_explicit_process.vg failed to load")
		return
	var node = Node.new()
	node.set_script(script)
	root.add_child(node)
	await process_frame
	await process_frame
	var after_frames: int = node.ticks
	if after_frames < 1:
		_fail("engine frames did not run _Process, ticks=%s" % after_frames)
		return
	node._process(0.0)
	if node.ticks != after_frames + 1:
		_fail("explicit _process did not run, ticks=%s expected %s" % [node.ticks, after_frames + 1])
		return
	node.call("_Process", 0.0)
	if node.ticks != after_frames + 2:
		_fail("explicit call _Process did not run, ticks=%s expected %s" % [node.ticks, after_frames + 2])
		return
	print("PASS: gdscript_explicit_process_call")
	node.queue_free()
	quit(0)
