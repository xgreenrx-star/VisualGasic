extends SceneTree

# Universal VisualGasic Test Runner
# Reads test file path from res://current_test.txt
# Loads the VG script, attaches to a child Node, runs for N frames, quits.

var max_frames: int = 120

func _init():
	var expected_root := OS.get_environment("VG_EXPECT_USER_DATA_ROOT")
	if not expected_root.is_empty():
		var actual_dir := OS.get_user_data_dir().simplify_path()
		if not actual_dir.begins_with(expected_root.simplify_path().trim_suffix("/") + "/"):
			print("ERROR: Godot user data is outside the isolated test directory: " + actual_dir)
			quit(1)
			return

	var args = OS.get_cmdline_user_args()
	var vg_path: String = ""
	if not args.is_empty():
		vg_path = args[0]
	# Read test file path from current_test.txt
	if vg_path.is_empty():
		var f = FileAccess.open("res://current_test.txt", FileAccess.READ)
		if f == null:
			print("ERROR: Cannot open res://current_test.txt")
			quit(1)
			return
		vg_path = f.get_line().strip_edges()
		f.close()
	
	if vg_path == "":
		print("ERROR: Empty test file path")
		quit(1)
		return
	
	# Check if file has a max_frames override by reading the VG source
	var vgf = FileAccess.open(vg_path, FileAccess.READ)
	if vgf:
		for i in range(5):
			if vgf.eof_reached():
				break
			var line = vgf.get_line()
			if line.strip_edges().begins_with("' MAX_FRAMES:"):
				var val = line.strip_edges().substr(len("' MAX_FRAMES:")).strip_edges()
				if val.is_valid_int():
					max_frames = int(val)
		vgf.close()
	
	# Load the VG script
	var script = load(vg_path)
	if script == null:
		print("ERROR: Failed to load " + vg_path)
		quit(1)
		return
	
	# Honor Extends (CharacterBody2D / Node2D / …) so Me is the real owner type.
	# A plain Node owner makes Me.global_position NIL and hides Enemy.vg bugs.
	var test_node: Node = null
	var base_type: StringName = &"Node"
	if script is Script:
		var bt: StringName = script.get_instance_base_type()
		if bt != StringName() and ClassDB.class_exists(bt) and ClassDB.can_instantiate(bt):
			base_type = bt
	var inst = ClassDB.instantiate(base_type)
	if inst is Node:
		test_node = inst
	else:
		test_node = Node.new()
	test_node.name = "TestNode"
	test_node.set_script(script)
	root.add_child(test_node)
	# Match a real game run: the attached fixture is the current scene.
	# current_scene stays null for --script hosts unless the runner sets it.
	current_scene = test_node

var _frame: int = 0
func _process(_delta: float) -> bool:
	_frame += 1
	if _frame >= max_frames:
		print("VG_SUITE_COMPLETED")
		quit()
	return false
