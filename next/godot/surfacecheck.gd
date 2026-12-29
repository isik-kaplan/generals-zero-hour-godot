extends SceneTree
# Units and buildings by calculation, without a picture: compiles the shader of every surface that a match shows, and works out the
# mean brightness of each part facing up, by the original's formula (all layers) and by the earlier one (one layer, no material).
# godot --headless --path godot --script res://surfacecheck.gd -- map=... [show=NAME] [steps=N]
const SURFACE := preload("res://surface.gd")
var g := ZeroHour.new()
var means := {}

func mean(file: String) -> Color:
	if not means.has(file):
		var image := Image.new()
		var base := "Art/Textures/" + file.get_basename()
		var data := g.read_file(base + ".dds")
		var error := image.load_dds_from_buffer(data) if data.size() else ERR_FILE_NOT_FOUND
		if error != OK:
			data = g.read_file(base + ".tga")
			error = image.load_tga_from_buffer(data) if data.size() else ERR_FILE_NOT_FOUND
		var sum := Color(1, 1, 1, 1)
		if error == OK:
			if image.is_compressed():
				image.decompress()
			sum = Color(0, 0, 0, 0)
			for i in 400:
				sum += image.get_pixel((i % 20 * image.get_width()) / 20, (i / 20 * image.get_height()) / 20) / 400.0
		means[file] = sum
	return means[file]

func vec(c: Color) -> Vector3: return Vector3(c.r, c.g, c.b)

func _init() -> void:
	var options := {}
	for a: String in OS.get_cmdline_user_args():
		options[a.get_slice("=", 0)] = a.trim_prefix(a.get_slice("=", 0) + "=")
	var root := ProjectSettings.globalize_path("res://").path_join("..").simplify_path()
	var user: String = root + "/out/" + options.get("user", "look-surface")
	DirAccess.make_dir_recursive_absolute(user)
	var problem := g.start({game_dir = root + "/run-full/", base_dir = root + "/run-full/ZH_Generals/", user_dir = user + "/", map = options.map, computers = 2})
	if problem:
		push_error(problem)
		quit(1)
		return
	var lights: Array = g.map_lights()
	var ambient: Vector3 = lights[1][0]
	var lamps := Vector3.ZERO
	for k in 3:
		lamps += lights[1][1 + k * 2] * maxf(-(lights[1][2 + k * 2] as Vector3).y, 0.0)
	var ids := {}
	print("started %d ms" % Time.get_ticks_msec())
	for i in int(options.get("steps", "300")):
		g.tick()
		if i % 30 == 0:
			for id: int in g.scene(1000.0 / 30.0, 0, 0, 1e6).meshes:
				ids[id] = true
	print("steps done %d ms, %d meshes" % [Time.get_ticks_msec(), ids.size()])
	var codes := {}
	var broken := 0; var surfaces := 0; var darker := 0; var brighter := 0; var layered := 0; var mirrors := 0; var colored := 0; var sliding := 0; var unlit := 0
	for id: int in ids:
		var m := g.mesh(id)
		var points: Array = m.mesh.surface_get_arrays(0)
		var mean_color := Color.WHITE
		if points[Mesh.ARRAY_CUSTOM1]:
			colored += 1
			mean_color = Color(0, 0, 0, 0)
			var list: PackedByteArray = points[Mesh.ARRAY_CUSTOM1]
			for i in range(0, list.size(), 4):
				mean_color += Color8(list[i], list[i + 1], list[i + 2], list[i + 3]) / (list.size() / 4.0)
		for s: Dictionary in m.surfaces:
			surfaces += 1
			for look in 5:
				var code := SURFACE.code(s, look == 4, look % 4)
				if not codes.has(code):
					var shader := Shader.new()
					shader.code = code
					codes[code] = shader.get_shader_uniform_list().size() > 0
					if not codes[code]:
						broken += 1
						print("BROKEN\n", code)
			var all := Vector3.ZERO
			for i: int in s.passes.size():
				var p: Dictionary = s.passes[i]
				var one: Dictionary = p.stages[0]
				var t := mean(one.texture) if one.texture else Color.WHITE
				var lit := Vector3.ONE
				if p.lit:
					lit = (p.emissive + (vec(mean_color) if p.ambient_from_mesh else p.ambient) * ambient + (vec(mean_color) if p.diffuse_from_mesh else p.diffuse) * lamps).clamp(Vector3.ZERO, Vector3.ONE)
				else:
					unlit += 1
				if one.mapping: mirrors += 1
				if one.slides or p.stages[1].slides: sliding += 1
				var c := vec(t) * (lit if p.gradient else Vector3.ONE)
				if i == 0: all = c
				elif p.dst == SURFACE.ONE: all += c * (t.a if p.src == 2 else 1.0)
				elif p.dst == SURFACE.ONE_MINUS_SRC_ALPHA: all = c * t.a + all * (1.0 - t.a)
				elif p.dst == SURFACE.ONE_MINUS_SRC_COLOR: all = c + all * (Vector3.ONE - c)
			all = all.clamp(Vector3.ZERO, Vector3.ONE)
			layered += 1 if s.passes.size() > 1 else 0
			var was := vec(mean(s.texture)) * (ambient + lamps).clamp(Vector3.ZERO, Vector3.ONE)
			var d := (all - was).dot(Vector3(0.3, 0.59, 0.11))
			if s.passes[0].dst == 0:
				if d > 0.03: brighter += 1
				elif d < -0.03: darker += 1
			if options.has("show") and (options.show.to_upper() in m.name.to_upper() if options.show != "changed" else absf(d) > 0.03 and s.passes[0].dst == 0):
				print("  %s now %s before %s" % [m.name, all, was])
				for p: Dictionary in s.passes:
					print("    %s + %s src %d dst %d gradient %d detail %d %d lit %s a %s d %s e %s o %.2f map %d %d" % [p.stages[0].texture, p.stages[1].texture, p.src, p.dst, p.gradient, p.detail_color, p.detail_alpha, p.lit, p.ambient, p.diffuse, p.emissive, p.opacity, p.stages[0].mapping, p.stages[1].mapping])
	print("SURFACES %s: %d meshes, %d surfaces, %d shaders, %d broken; %d with several layers, %d reflections, %d sliding, %d without light, %d meshes with colours" % [options.map, ids.size(), surfaces, codes.size(), broken, layered, mirrors, sliding, unlit, colored])
	print("  solid surfaces compared with one plain layer: %d brighter, %d darker by more than 0.03" % [brighter, darker])
	quit()
