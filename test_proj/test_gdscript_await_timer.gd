extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var node = load("res://helper_await_timer.vg").new()
	root.add_child(node)
	await process_frame
	var value = await node.wait_timer()
	if value != 11:
		_fail("gdscript_await_vg_timer value=" + str(value))
		return
	print("PASS: gdscript_await_vg_timer")
	var looped = await node.wait_timer_loop()
	if looped != 3:
		_fail("gdscript_await_vg_timer_loop value=" + str(looped))
		return
	print("PASS: gdscript_await_vg_timer_loop")
	quit(0)
