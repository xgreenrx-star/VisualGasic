extends Node

var done := false

func wait_value() -> int:
	await get_tree().process_frame
	done = true
	return 7
