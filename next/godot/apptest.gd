extends Node
# Plays the steps of script=... and saves pictures. Positions are pixels of the engine's picture.
var frames: Array[float] = []
var measuring := false

func _ready() -> void:
	var app: Node = get_parent()
	while app.taken < 3:
		await get_tree().process_frame
	print("APP first picture after %d ms" % Time.get_ticks_msec())
	for step: String in app.options.script.split(" ", false):
		var name := step.get_slice("=", 0)
		var value := step.trim_prefix(name).trim_prefix("=")
		var at := Vector2i(int(value.get_slice(",", 0)), int(value.get_slice(",", 1)))
		match name:
			"wait":
				await get_tree().create_timer(int(value) / 1000.0).timeout
			"step": # map,step: until this step of the first, second ... map since the start; the one behind the menu counts
				while app.maps < at.x or app.last.frame < at.y:
					await get_tree().process_frame
				print("live: map %d step %d" % [app.maps, app.last.frame])
			"move":
				app.app.input(0, at.x, at.y, 0, false, false)
			"click", "rclick":
				var button := 1 if name == "click" else 2
				if app.bar_page or app.box.over(at): # our own pages take their clicks from Godot, not from the engine
					for down: bool in [true, false]:
						var press := InputEventMouseButton.new()
						press.position = at
						press.global_position = at
						press.button_index = button
						press.button_mask = button if down else 0
						press.pressed = down
						get_viewport().push_input(press, true)
						await get_tree().create_timer(0.1).timeout
					continue
				app.app.input(0, at.x, at.y, 0, false, false)
				await get_tree().create_timer(0.1).timeout
				app.app.input(1, at.x, at.y, button, true, false)
				await get_tree().create_timer(0.1).timeout
				app.app.input(1, at.x, at.y, button, false, false)
			"drag": # x,y,x2,y2 with the left button
				var to := Vector2i(int(value.get_slice(",", 2)), int(value.get_slice(",", 3)))
				app.app.input(0, at.x, at.y, 0, false, false)
				app.app.input(1, at.x, at.y, 1, true, false)
				for i in 10:
					await get_tree().create_timer(0.03).timeout
					var p := Vector2i(Vector2(at).lerp(Vector2(to), (i + 1) / 10.0))
					app.app.input(0, p.x, p.y, 0, false, false)
				app.app.input(1, to.x, to.y, 1, false, false)
			"pan": # x,y,x2,y2,milliseconds: the camera's way with the right button held away from where it was pressed
				var part := value.split(",")
				var off := Vector2i(int(part[2]), int(part[3]))
				app.app.input(0, at.x, at.y, 0, false, false)
				app.app.input(1, at.x, at.y, 2, true, false)
				app.app.input(0, off.x, off.y, 0, false, false)
				await get_tree().create_timer(0.3).timeout
				var from: Vector3 = app.camera.position
				var start := Time.get_ticks_usec()
				await get_tree().create_timer(int(part[4]) / 1000.0).timeout
				var way: Vector3 = app.camera.position - from
				var seconds := (Time.get_ticks_usec() - start) / 1000000.0
				app.app.input(1, off.x, off.y, 2, false, false)
				print("live: pan %d,%d pixels: %.1f, %.1f units a second" % [off.x - at.x, off.y - at.y, way.x / seconds, way.z / seconds])
			"tour": # milliseconds: the camera goes over the whole map with the right button held, and slow pictures are printed
				var over := Time.get_ticks_msec() + int(value)
				var middle: Vector2i = app.size / 2
				frames.clear()
				measuring = true
				var turn := 0
				while Time.get_ticks_msec() < over:
					var way: Vector2i = [Vector2i(250, 0), Vector2i(0, 200), Vector2i(-250, 0), Vector2i(0, 200), Vector2i(250, 0), Vector2i(0, -250), Vector2i(-250, -150)][turn % 7]
					app.app.input(0, middle.x, middle.y, 0, false, false)
					app.app.input(1, middle.x, middle.y, 2, true, false)
					app.app.input(0, middle.x + way.x, middle.y + way.y, 0, false, false)
					await get_tree().create_timer(2.0).timeout
					app.app.input(1, middle.x + way.x, middle.y + way.y, 2, false, false)
					await get_tree().create_timer(0.1).timeout
					turn += 1
				measuring = false
				frames.sort()
				print("live: tour: %d pictures, median %.1f ms, slowest 1%% %.1f ms, longest %.1f ms, over 25 ms: %d" % [frames.size(), frames[frames.size() / 2], frames[int(frames.size() * 0.99)], frames[-1], frames.filter(func(x: float) -> bool: return x > 25.0).size()])
			"wheel": # parts of a notch, 120 is one: the camera's height before and after
				var high: float = app.camera.position.y
				app.app.input(2, 800, 400, int(value), false, false)
				await get_tree().create_timer(1.5).timeout
				print("live: wheel %s: height %.1f to %.1f" % [value, high, app.camera.position.y])
			"screen": # pictures a second, as a screen would take them; a hidden window has no limit
				Engine.max_fps = int(value)
			"rhythm": # milliseconds: pictures on the screen that showed nothing new, and how uneven the time between new ones is
				var end := Time.get_ticks_msec() + int(value)
				var shown := 0
				var same := 0
				var seen: int = app.taken
				var last := Time.get_ticks_usec()
				var gaps: Array[float] = []
				while Time.get_ticks_msec() < end:
					await get_tree().process_frame
					shown += 1
					if app.taken == seen:
						same += 1
						continue
					seen = app.taken
					gaps.append((Time.get_ticks_usec() - last) / 1000.0)
					last = Time.get_ticks_usec()
				gaps.sort()
				print("live: rhythm: %d pictures, %d without anything new, gaps middle %.1f, 99 of 100 below %.1f, longest %.1f ms" % [shown, same, gaps[gaps.size() / 2], gaps[int(gaps.size() * 0.99)], gaps[-1]])
			"key":
				app.app.input(3, 0, 0, int(value), true, false)
				await get_tree().create_timer(0.1).timeout
				app.app.input(3, 0, 0, int(value), false, false)
			"down", "up":
				app.app.input(3, 0, 0, int(value), name == "down", false)
			"text":
				for c in value:
					app.app.input(4, 0, 0, c.unicode_at(0), true, false)
			"flash": # waits until something explodes in sight, at most so many milliseconds
				var until := Time.get_ticks_msec() + int(value)
				while Time.get_ticks_msec() < until and app.last.get("flashes", PackedFloat32Array()).is_empty():
					await get_tree().process_frame
			"flashpair": # the same moment with and without the light of explosions: value-on.png, value-off.png
				app.set_process(false)
				await RenderingServer.frame_post_draw
				await RenderingServer.frame_post_draw
				var on := get_viewport().get_texture().get_image()
				RenderingServer.global_shader_parameter_set("flash_count", 0)
				await RenderingServer.frame_post_draw
				await RenderingServer.frame_post_draw
				var off := get_viewport().get_texture().get_image()
				app.set_process(true)
				on.save_png(value + "-on.png")
				off.save_png(value + "-off.png")
				var brighter := 0
				var most := 0.0
				for y in range(0, on.get_height(), 2):
					for x in range(0, on.get_width(), 2):
						var d := on.get_pixel(x, y).get_luminance() - off.get_pixel(x, y).get_luminance()
						most = maxf(most, d)
						if d > 0.02:
							brighter += 1
				print("live: flash pair: %d lights, %.2f%% of the picture brighter, most %.2f, first %s" % [app.last.get("flashes", PackedFloat32Array()).size() / 8, brighter * 400.0 / (on.get_width() * on.get_height()), most, app.last.get("flashes", PackedFloat32Array()).slice(0, 8)])
			"held": # what is kept for drawing now
				print("live: snow %s, hot air %s, dam water %s, blur %s" % [app.snow.visible and app.snow.get_child_count() > 0, app.effects.drawn_with(9), app.flood != null and app.flood.visible, app.view.look.shader == app.view.blurred])
				print("live: held: %d pictures, %d models, %d materials, %d effects, %d nodes" % [app.textures.size(), app.units.size(), app.materials.size(), app.effects.materials.size(), Performance.get_monitor(Performance.OBJECT_NODE_COUNT)])
			"pictures": # the pictures of the interface on screen now, and their sizes
				var shown := {}
				for b: Array in app.last.ui:
					if b[0] is String and b[0]:
						var t: Texture2D = app.textures.get(b[0])
						shown[b[0]] = "%s %dx%d" % [b[0], t.get_width(), t.get_height()] if t else b[0] + " MISSING"
				print("live: pictures: ", ", ".join(shown.values()))
			"ui": # the whole interface as data, for a picture without a window: scratch tool agents/lead/ui.py
				DirAccess.make_dir_recursive_absolute(value)
				var list := []
				for b: Array in app.last.ui:
					var t: Texture2D = app.images.get(b[0]) if b[0] is int else app.textures.get(b[0])
					var file := ("%s" % b[0]).validate_filename() if t else ""
					if t and not FileAccess.file_exists(value.path_join(file + ".png")):
						var image := t.get_image()
						if image.is_compressed():
							image.decompress()
						image.convert(Image.FORMAT_RGBA8)
						image.save_png(value.path_join(file + ".png"))
					var colors := []
					for c: Color in b[4]:
						colors.append([c.r, c.g, c.b, c.a])
					var points := []
					for v: Vector2 in b[3]:
						points.append([v.x, v.y])
					var uvs := []
					for v: Vector2 in b[5]:
						uvs.append([v.x, v.y])
					list.append([file, b[1], Array(b[2]), points, colors, uvs])
				FileAccess.open(value.path_join("ui.json"), FileAccess.WRITE).store_string(JSON.stringify(list))
				print("live: interface written, %d parts" % list.size())
			"memory": # what the program and the graphics card hold, then the pictures by format
				var rd := RenderingServer.get_rendering_device()
				print("live: memory of Godot %.1f MB (most %.1f), graphics %.1f MB: textures %.1f, buffers %.1f; sun shadows %s" % [OS.get_static_memory_usage() / 1048576.0, OS.get_static_memory_peak_usage() / 1048576.0,
					Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1048576.0, Performance.get_monitor(Performance.RENDER_TEXTURE_MEM_USED) / 1048576.0, Performance.get_monitor(Performance.RENDER_BUFFER_MEM_USED) / 1048576.0, app.sun.shadow_enabled])
				if rd:
					print("live: graphics driver: program side %.1f MB in %d parts, card side %.1f MB in %d parts (0 without --extra-gpu-memory-tracking)" % [rd.get_driver_total_memory() / 1048576.0, rd.get_driver_allocation_count(), rd.get_device_total_memory() / 1048576.0, rd.get_device_allocation_count()])
				var models := [0, 0, 0] # bytes, bytes without the points a surface does not use, surfaces
				var ground := [0, 0, 0]
				for pair: Array in [[models, app.units.values().map(func(n: Node) -> Mesh: return n.multimesh.mesh)], [ground, app.chunks.values().map(func(n: Node) -> Mesh: return n.mesh)]]:
					for mesh: ArrayMesh in pair[1]:
						for i in mesh.get_surface_count():
							var a := mesh.surface_get_arrays(i)
							var points: int = a[Mesh.ARRAY_VERTEX].size()
							var each: int = 12 + 4 + 8 + (8 if a[Mesh.ARRAY_TEX_UV2] else 0) + (4 if a[Mesh.ARRAY_COLOR] else 0) + (4 * a[Mesh.ARRAY_CUSTOM0].size() / points if a[Mesh.ARRAY_CUSTOM0] else 0) + (4 if a[Mesh.ARRAY_CUSTOM1] else 0)
							var used := {}
							for k in a[Mesh.ARRAY_INDEX]:
								used[k] = true
							var width: int = 2 if points < 65536 else 4
							pair[0][0] += points * each + a[Mesh.ARRAY_INDEX].size() * width
							pair[0][1] += used.size() * each + a[Mesh.ARRAY_INDEX].size() * width
							pair[0][2] += 1
				print("live: models %.1f MB (%.1f with only the points in use) in %d surfaces, ground %.1f MB in %d" % [models[0] / 1048576.0, models[1] / 1048576.0, models[2], ground[0] / 1048576.0, ground[2]])
				var sum := {}
				var big := []
				for k in app.textures:
					var t: Texture2D = app.textures[k]
					if t:
						var i := t.get_image()
						var f := "format %d%s" % [i.get_format(), "" if i.has_mipmaps() else " without smaller copies"]
						sum[f] = [sum.get(f, [0, 0])[0] + 1, sum.get(f, [0, 0])[1] + i.get_data_size()]
						big.append([i.get_data_size(), k])
				var drawn := 0
				for k in app.images:
					drawn += app.images[k].get_image().get_data_size()
				big.sort()
				big.reverse()
				for f in sum:
					print("live: %s: %d pictures, %.1f MB" % [f, sum[f][0], sum[f][1] / 1048576.0])
				print("live: made by the game itself: %d, %.1f MB; largest: %s" % [app.images.size(), drawn / 1048576.0, big.slice(0, 12)])
			"speed": # steps a second, to get to a big battle sooner
				app.app.input(7, 0, 0, int(value), false, false)
			"bright": # is the brightness of the options applied
				print("live: brightness shown %s, power %s" % [app.bright.visible, app.bright.material.get_shader_parameter("power")])
			"moving": # name=milliseconds: how many parts of things that stand still change in that time
				var one: PackedFloat32Array = app.last.matrices
				await get_tree().create_timer(int(value) / 1000.0).timeout
				var two: PackedFloat32Array = app.last.matrices
				var turned := 0
				if one.size() == two.size():
					for i in range(0, one.size(), 12):
						for k in 12:
							if absf(one[i + k] - two[i + k]) > 0.001:
								turned += 1
								break
				print("live: moving parts: %d of %d, before %d" % [turned, two.size() / 12, one.size() / 12])
			"kinds": # milliseconds: the most parts of each kind (see ZheKind), sliding textures, and the fades of the picture in that time
				var until := Time.get_ticks_msec() + int(value)
				var most := {plain = 0, buildings = 0, covered = 0, glowing = 0, faded = 0, sliding = 0, particles = 0}
				var fades := {}
				while Time.get_ticks_msec() < until:
					await get_tree().process_frame
					var now := {}
					for id: int in app.last.get("meshes", {}):
						var list: PackedFloat32Array = app.last.meshes[id]
						var kind: String = "faded" if id < 0 else ["plain", "buildings", "covered", "glowing"][id >> 24]
						now[kind] = now.get(kind, 0) + list.size() / 20
						for i in range(18, list.size(), 20):
							if list[i] != 0.0:
								now.sliding = now.get("sliding", 0) + 1
					now.particles = app.effects.particles
					for k in now:
						most[k] = maxi(most[k], now[k])
					if app.last.get("fade", 0):
						fades[app.last.fade] = snappedf(app.last.fade_value, 0.01)
				print("live: most at once: ", most, ", fades (kind: last value): ", fades)
			"shot":
				await RenderingServer.frame_post_draw
				get_viewport().get_texture().get_image().save_png(value)
				print("saved %s: frame %d, world %s, %d interface parts, cursor %s, %d sounds so far, draw calls %d" % [value, app.last.frame, app.last.world, app.last.ui.size(), app.last.cursor, app.last.sounds, RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)])
			"measure": # milliseconds
				await get_tree().create_timer(0.3).timeout # saving a picture takes long
				frames.clear()
				measuring = true
				var before: int = app.taken
				await get_tree().create_timer(int(value) / 1000.0).timeout
				measuring = false
				frames.sort()
				print("live: %d pictures shown, %d from the engine, median %.1f ms, slowest 1%% %.1f ms, longest %.1f ms" % [frames.size(), app.taken - before, frames[frames.size() / 2], frames[int(frames.size() * 0.99)], frames[-1]])
			"monkey": # milliseconds of random clicks, boxes and shortcut keys
				var until := Time.get_ticks_msec() + int(value)
				while Time.get_ticks_msec() < until:
					var bar := randi() % 3 == 0
					var spot := Vector2i(randi() % app.size.x, app.size.y * 3 / 4 + randi() % (app.size.y / 4) if bar else randi() % (app.size.y * 3 / 4))
					var button := 2 if randi() % 3 == 0 else 1
					if randi() % 5 == 0:
						var k: int = [16, 17, 18, 19, 20, 21, 22, 23, 30, 31, 32, 33, 34, 44, 45, 46, 47, 48, 2, 3, 4].pick_random()
						app.app.input(3, 0, 0, k, true, false)
						app.app.input(3, 0, 0, k, false, false)
					else:
						app.app.input(0, spot.x, spot.y, 0, false, false)
						app.app.input(1, spot.x, spot.y, button, true, false)
						if button == 1 and randi() % 4 == 0:
							spot = Vector2i(randi() % app.size.x, randi() % (app.size.y * 3 / 4))
							app.app.input(0, spot.x, spot.y, 0, false, false)
						app.app.input(1, spot.x, spot.y, button, false, false)
					await get_tree().create_timer(0.07).timeout
			"speed": # steps per second
				app.app.input(7, 0, 0, int(value), false, false)
			"quit":
				app.app.quit()

var clock := 0

func _process(_smoothed: float) -> void:
	var delta := (Time.get_ticks_usec() - clock) / 1000000.0 # Godot evens out the time it hands over
	clock = Time.get_ticks_usec()
	if measuring:
		frames.append(delta * 1000.0)
		if delta > 0.025:
			var l: Dictionary = get_parent().last
			print("live: slow picture %.0f ms at %.1f s: new textures %d, new meshes %s, shaders %d, terrain pieces %d, ground kinds %s, scene %.1f ms, engine %.1f ms, script %.1f ms, pipelines %d" % [delta * 1000.0, Time.get_ticks_msec() / 1000.0, l.get("textures", {}).size(), l.get("new_meshes", {}).keys(), get_parent().shaders.size(), l.get("chunks", []).size(), l.get("ground", {}).keys(), l.get("scene_ms", 0.0), l.get("engine_ms", 0.0), Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0, Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_DRAW) + Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_SURFACE) + Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_SPECIALIZATION) + Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_MESH)])
