extends SceneTree

func _initialize() -> void:
	_run.call_deferred()

func _run() -> void:
	var node = load("res://probe_vg_async.vg").new()
	root.add_child(node)
	await process_frame
	var value = await node.wait_value()
	if value != 7:
		push_error("FAIL: gdscript_await_vg_function value=" + str(value))
		quit(1)
		return
	print("PASS: gdscript_await_vg_function")
	await node.wait_done()
	print("PASS: gdscript_await_vg_sub")
	var first = node.wait_value()
	var second = node.wait_value()
	var a = await first
	var b = await second
	if a != 7 or b != 7:
		push_error("FAIL: gdscript_await_vg_overlap a=" + str(a) + " b=" + str(b))
		quit(1)
		return
	print("PASS: gdscript_await_vg_overlap")
	quit(0)
