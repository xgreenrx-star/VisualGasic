extends SceneTree

func _initialize() -> void:
	var script = load("res://helper_event_signal.vg")
	if script == null:
		print("FAIL: load_event_script")
		quit(1)
		return
	var node = script.new()
	root.add_child(node)
	if not node.has_signal("column_resized"):
		print("FAIL: has_signal_column_resized")
		quit(1)
		return
	print("PASS: has_signal_column_resized")
	var sig = node.get("column_resized")
	if typeof(sig) != TYPE_SIGNAL:
		print("FAIL: get_event_signal_property")
		quit(1)
		return
	print("PASS: get_event_signal_property")
	var seen := []
	node.column_resized.connect(func(column, width): seen.append([column, width]))
	node.ping(2, 140)
	if seen == [[2, 140]]:
		print("PASS: gdscript_connect_vg_event")
	else:
		print("FAIL: gdscript_connect_vg_event")
		quit(1)
		return
	node.queue_free()
	quit(0)
