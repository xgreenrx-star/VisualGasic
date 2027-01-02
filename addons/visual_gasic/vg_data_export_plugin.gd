@tool
extends EditorExportPlugin
## Ships the files named by DataFile / LoadData statements with exported games.
## Godot's export skips plain .csv/.txt/.vgd files (and imports CSV as a
## translation), so without this the exported game cannot open them.

var _pattern: RegEx

func _get_name() -> String:
	return "VisualGasicDataFiles"

func _export_begin(_features: PackedStringArray, _is_debug: bool, _path: String, _flags: int) -> void:
	var paths := {}
	_scan_dir("res://", paths)
	for data_path in paths:
		add_file(data_path, FileAccess.get_file_as_bytes(data_path), false)

func _scan_dir(dir_path: String, paths: Dictionary) -> void:
	var dir := DirAccess.open(dir_path)
	if dir == null or dir.file_exists(".gdignore"):
		return
	for sub in dir.get_directories():
		if not sub.begins_with("."):
			_scan_dir(dir_path.path_join(sub), paths)
	for file_name in dir.get_files():
		if file_name.get_extension().to_lower() == "vg":
			for data_path in find_data_paths(FileAccess.get_file_as_string(dir_path.path_join(file_name))):
				if FileAccess.file_exists(data_path):
					paths[data_path] = true
				else:
					push_warning("[VisualGasic] %s names a data file that does not exist: %s" % [dir_path.path_join(file_name), data_path])

## Returns the res:// paths of literal DataFile / LoadData statements in source.
func find_data_paths(source: String) -> PackedStringArray:
	if _pattern == null:
		_pattern = RegEx.create_from_string("(?im)(?:^|:|\\bThen\\b)[ \\t]*(?:DataFile|LoadData)[ \\t]+\"([^\"\\r\\n]+)\"")
	var result := PackedStringArray()
	for found in _pattern.search_all(source):
		var data_path := found.get_string(1)
		if data_path.begins_with("user://") or data_path.is_absolute_path() and not data_path.begins_with("res://"):
			continue
		if not data_path.begins_with("res://"):
			data_path = "res://" + data_path
		result.append(data_path.simplify_path())
	return result
