extends SceneTree

const Helper = preload("res://helper_typed_api.vg")

func _initialize() -> void:
	_run.call_deferred()

func _fail(message: String) -> void:
	push_error("FAIL: " + message)
	quit(1)

func _run() -> void:
	var script = load("res://helper_typed_api.vg")
	var methods: Array = script.get_script_method_list()
	var collect_info := {}
	for method in methods:
		if str(method.get("name", "")) == "collect_dict":
			collect_info = method
			break
	if collect_info.is_empty():
		_fail("collect_dict missing from script method list")
		return
	var ret: Dictionary = collect_info.get("return", {})
	if int(ret.get("type", -1)) != TYPE_DICTIONARY:
		_fail("collect_dict return type is %s, expected Dictionary" % [ret])
		return
	print("PASS: gdscript_vg_method_return_type")

	var props: Array = script.get_script_property_list()
	var items_type := -1
	var title_type := -1
	for prop in props:
		var pname := str(prop.get("name", ""))
		if pname == "items":
			items_type = int(prop.get("type", -1))
		elif pname == "title":
			title_type = int(prop.get("type", -1))
	if items_type != TYPE_ARRAY or title_type != TYPE_STRING:
		_fail("Dim property types items=%s title=%s" % [items_type, title_type])
		return
	print("PASS: gdscript_vg_dim_property_types")

	var node := Helper.new()
	root.add_child(node)
	node.title = "typed"
	node.items = ["a", "b"]
	node.extra = ["x"]
	var collected := node.collect_dict()
	var count := node.item_count()
	var size := node.items.size()
	if collected.title != "typed" or count != 2 or size != 2 or node.extra.size() != 1:
		_fail("typed GDScript inference runtime values collected=%s count=%s size=%s extra=%s" % [collected, count, size, node.extra])
		return
	print("PASS: gdscript_vg_typed_inference")
	node.queue_free()
	quit(0)
