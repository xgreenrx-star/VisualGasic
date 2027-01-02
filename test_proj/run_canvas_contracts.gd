extends SceneTree

func _initialize() -> void:
	call_deferred("_run")

func _run() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 1 or args.size() > 2:
		push_error("Expected VG canvas fixture path and optional capture directory")
		quit(1)
		return
	if DisplayServer.get_name() == "headless":
		push_error("Canvas contracts require a real renderer; use Xvfb, not --headless")
		quit(1)
		return
	var script: Script = load(args[0])
	if script == null:
		push_error("Cannot load canvas contract fixture: " + args[0])
		quit(1)
		return
	var viewport := SubViewport.new()
	viewport.size = Vector2i(320, 240)
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	viewport.canvas_item_default_texture_filter = Viewport.DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_NEAREST
	root.add_child(viewport)
	var canvas := Node2D.new()
	canvas.set_script(script)
	viewport.add_child(canvas)
	for phase in range(2):
		for frame in range(3):
			await process_frame
			await RenderingServer.frame_post_draw
		var image := viewport.get_texture().get_image()
		if image == null or image.is_empty() or image.get_size() != viewport.size:
			push_error("Renderer did not provide a 320x240 framebuffer; do not use --headless")
			quit(1)
			return
		if args.size() == 2:
			var error := image.save_png(args[1].path_join("phase-%d.png" % phase))
			if error != OK:
				push_error("Cannot save canvas capture: " + error_string(error))
				quit(1)
				return
		canvas.call("VerifyRendered", image, phase)
		if phase == 0:
			canvas.call("Advance")
	viewport.queue_free()
	await process_frame
	quit()
