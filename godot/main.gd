extends Node3D
# A match against the computer. Options after "--": watch (computer players only) humans=... computers=... slot=... relay=host:port token=...
# map=... seed=... frames=... uitest shot=file.png seconds=N (measure, then quit) at=x,z or at=base1 zoom=... check
const STEP_MS := 1000.0 / 30.0
const CHUNK := 32        # terrain cells per piece
const CELL_PIXELS := 16  # terrain texture detail
const BONE_WIDTH := 1536 # must match unit.gdshaderinc

var game := ZeroHour.new()
var options := {}
var units := {}      # mesh id -> MultiMeshInstance3D
var textures := {}
var materials := {}
var part_textures: Array[ImageTexture] = [null, null] # this step and the previous one, swapped every step
var effects := preload("res://effects.gd").new()
var chunks := {}     # first cell -> MeshInstance3D
var camera := Camera3D.new()
var focus := Vector3.ZERO
var zoom := 350.0
var turn := 0.0
var clock := 0.0
var running := true
var label := Label.new()
var commands: Node
var heights: PackedFloat32Array
var map_width := 0
var map_height := 0
var map_border := 0
var cell_size := 10.0

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1)
		options[kv[0]] = kv[1] if kv.size() > 1 else "1"
	var root := ProjectSettings.globalize_path("res://").path_join("..").simplify_path()
	var user := root.path_join("out/godot-user")
	DirAccess.make_dir_recursive_absolute(user)
	var watching := options.has("watch") or options.has("check") or options.has("shot")
	var problem: String = game.start({
		game_dir = root + "/run/", base_dir = root + "/run/ZH_Generals/", user_dir = user,
		map = options.get("map", "Maps\\Alpine Assault.map"),
		humans = 0 if watching else int(options.get("humans", "1")),
		computers = int(options.get("computers", "2" if watching else "1")),
		slot = int(options.get("slot", "0")), seed = int(options.get("seed", "1")),
		relay = options.get("relay", ""), token = options.get("token", "")})
	if problem:
		push_error("Cannot start: " + problem)
		get_tree().quit(1)
		return
	if options.has("check"):
		run_check()
		return
	build_world()
	var t := Time.get_ticks_msec()
	build_terrain()
	build_water()
	effects.game = game
	effects.texture = texture
	add_child(effects)
	print("terrain ready in %d ms" % (Time.get_ticks_msec() - t))
	for i in int(options.get("frames", "0")):
		game.tick()
		if i % 8 == 0: # some effects only move when they are drawn
			game.scene(STEP_MS, 0, 0, 0)
	if options.get("at", "").begins_with("base"):
		focus = base_position(int(options.at.trim_prefix("base")))
	elif options.has("at"):
		var p: PackedStringArray = options.at.split(",")
		focus = Vector3(float(p[0]), 0, float(p[1]))
	zoom = float(options.get("zoom", str(zoom)))
	place_camera()
	show_scene()
	if not watching:
		commands = preload("res://commands.gd").new()
		commands.main = self
		add_child(commands)
		commands.look_home()
	if options.has("uitest"):
		add_child(preload("res://uitest.gd").new())
	if options.has("shot"):
		take_shot()

# Same checksums as the program without Godot, with the drawing code running on every frame.
func run_check() -> void:
	var last := int(options.get("frames", "3000"))
	var step := 0.0
	var draw := 0.0
	var most := 0
	while game.frame() < last and game.tick() > 0:
		var s: Dictionary = game.scene(STEP_MS, 0, 0, 1e6).meshes
		game.effects()
		var count := 0
		for k in s:
			count += s[k].size() / 20
		most = maxi(most, count)
		step += game.timings().x
		draw += game.timings().y
		if game.frame() % 100 == 0:
			print("frame=%d crc=%08X" % [game.frame(), game.checksum()])
	print("done: average step %.2f ms, collecting the scene %.2f ms, most parts at once %d" % [step / last, draw / last, most])
	get_tree().quit()

func take_shot() -> void:
	for i in 8:
		await get_tree().process_frame
	await RenderingServer.frame_post_draw
	get_viewport().get_texture().get_image().save_png(options.shot)
	print("saved %s, frame %d, %d particles, draw calls %d" % [options.shot, game.frame(), effects.particles, RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)])
	get_tree().quit()

func build_world() -> void:
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 40, 0)
	sun.light_energy = 1.3
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 1500
	add_child(sun)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.05, 0.06, 0.08)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.75, 0.8, 0.9)
	env.ambient_light_energy = 0.6
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	camera.fov = 45
	camera.near = 5
	camera.far = 6000
	add_child(camera)
	add_child(label)

func build_terrain() -> void:
	var t: Dictionary = game.terrain()
	var w: int = t.width
	var h: int = t.height
	var border: int = t.border
	var cell: float = t.cell_size
	heights = t.heights
	map_width = w
	map_height = h
	map_border = border
	cell_size = cell
	focus = Vector3((w - 2 * border) * cell / 2, 0, -(h - 2 * border) * cell / 2)
	for cy in range(0, h - 1, CHUNK):
		for cx in range(0, w - 1, CHUNK):
			var image: Image = game.terrain_image(cx, cy, CHUNK, CELL_PIXELS)
			image.generate_mipmaps()
			var m := StandardMaterial3D.new()
			m.albedo_texture = ImageTexture.create_from_image(image)
			m.texture_repeat = false
			m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC
			m.roughness = 1.0
			m.metallic_specular = 0.0
			var node := MeshInstance3D.new()
			node.mesh = game.terrain_mesh(cx, cy, CHUNK)
			node.material_override = m
			add_child(node)
			chunks[Vector2i(cx, cy)] = node

func build_water() -> void:
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.1, 0.25, 0.32, 0.72)
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.roughness = 0.15
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	for w in game.water():
		var tri := Geometry2D.triangulate_polygon(w.points)
		if tri.is_empty():
			continue
		var st := SurfaceTool.new()
		st.begin(Mesh.PRIMITIVE_TRIANGLES)
		for i in tri:
			st.set_normal(Vector3.UP)
			st.add_vertex(Vector3(w.points[i].x, w.level, w.points[i].y))
		var node := MeshInstance3D.new()
		node.mesh = st.commit()
		node.material_override = m
		add_child(node)

func texture(file: String) -> Texture2D:
	if file == "":
		return null
	var key := file.get_basename().to_lower()
	if textures.has(key):
		return textures[key]
	var image := Image.new()
	var data: PackedByteArray = game.read_file("Art/Textures/" + key + ".dds")
	var error := image.load_dds_from_buffer(data) if data.size() else ERR_FILE_NOT_FOUND
	if error != OK:
		data = game.read_file("Art/Textures/" + key + ".tga")
		error = image.load_tga_from_buffer(data) if data.size() else ERR_FILE_NOT_FOUND
		if error == OK:
			image.generate_mipmaps()
	if error != OK:
		print("texture missing: ", file)
	textures[key] = ImageTexture.create_from_image(image) if error == OK else null
	return textures[key]

func material(s: Dictionary, skinned: bool) -> ShaderMaterial:
	var key := "%s|%d|%s|%s|%s" % [s.texture, s.blend, s.two_sided, s.house, skinned]
	if materials.has(key):
		return materials[key]
	var modes: String = ["blend_mix, depth_draw_opaque", "blend_mix, depth_draw_opaque", "blend_mix", "blend_add, depth_draw_never, unshaded", "blend_mul, depth_draw_never, unshaded", "blend_mix"][s.blend]
	modes += ", cull_disabled" if s.two_sided else ", cull_back"
	var paint: String = ["c.rgb", "c.rgb * tint.rgb", "tint.rgb * max(c.r, max(c.g, c.b))", "team_hue(c)"][s.house]
	var body := "void fragment() {\n\tvec4 c = texture(albedo, UV);\n\tALBEDO = " + paint + ";\n\tROUGHNESS = 0.9;\n\tSPECULAR = 0.2;\n"
	if s.blend == 1:
		body += "\tALPHA = c.a;\n\tALPHA_SCISSOR_THRESHOLD = 0.4;\n"
	elif s.blend == 2:
		body += "\tALPHA = c.a * tint.a;\n"
	elif s.blend == 5: # black is see-through
		body += "\tALPHA = clamp(max(ALBEDO.r, max(ALBEDO.g, ALBEDO.b)) * 1.5, 0.0, 1.0);\n\tALBEDO /= max(ALPHA, 0.01);\n"
	var shader := Shader.new()
	shader.code = "shader_type spatial;\nrender_mode %s;\n#include \"res://unit.gdshaderinc\"\n%s}\n" % [modes, body]
	var m := ShaderMaterial.new()
	m.shader = shader
	m.set_shader_parameter("skinned", skinned)
	var tex := texture(s.texture)
	if tex:
		m.set_shader_parameter("albedo", tex)
	materials[key] = m
	return m

func add_unit_mesh(id: int) -> MultiMeshInstance3D:
	var info: Dictionary = game.mesh(id)
	var mesh: ArrayMesh = info.mesh
	if options.has("list"):
		print("MESH %s skinned=%s %s" % [info.name, info.skinned, info.surfaces])
	for i in mesh.get_surface_count():
		mesh.surface_set_material(i, material(info.surfaces[i], info.skinned))
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.use_custom_data = true
	mm.mesh = mesh
	mm.custom_aabb = AABB(Vector3(-1000, -1000, -10000), Vector3(12000, 3000, 12000))
	var node := MultiMeshInstance3D.new()
	node.multimesh = mm
	add_child(node)
	units[id] = node
	return node

func show_scene() -> void:
	var s: Dictionary = game.scene(STEP_MS, focus.x, focus.z, view_radius())
	update_parts(s.matrices)
	var meshes: Dictionary = s.meshes
	for id in units:
		units[id].visible = meshes.has(id)
	for id in meshes:
		var node: MultiMeshInstance3D = units[id] if units.has(id) else add_unit_mesh(id)
		var buffer: PackedFloat32Array = meshes[id]
		var count := buffer.size() / 20
		if node.multimesh.instance_count != count:
			node.multimesh.instance_count = count
		node.multimesh.buffer = buffer
	effects.show_step()
	var changed: Array = game.terrain_changes(CHUNK)
	if changed.size():
		heights = game.terrain().heights
	for c in changed:
		chunks[c].mesh = game.terrain_mesh(c.x, c.y, CHUNK)

# Everything further away than this from the middle of the picture is left out.
func view_radius() -> float:
	return zoom * 2.2 + 250

func update_parts(data: PackedFloat32Array) -> void:
	var rows := 64
	while rows * BONE_WIDTH * 4 < data.size():
		rows *= 2
	data.resize(rows * BONE_WIDTH * 4)
	var image := Image.create_from_data(BONE_WIDTH, rows, false, Image.FORMAT_RGBAF, data.to_byte_array())
	part_textures.reverse()
	if part_textures[0] and part_textures[0].get_height() == rows:
		part_textures[0].update(image)
	else:
		part_textures[0] = ImageTexture.create_from_image(image)
	RenderingServer.global_shader_parameter_set("parts_first", part_textures[0])
	RenderingServer.global_shader_parameter_set("parts_second", part_textures[1] if part_textures[1] else part_textures[0])

# Middle of the buildings of the nth player.
func base_position(n: int) -> Vector3:
	var sum := Vector3.ZERO
	var count := 0
	for o in game.objects():
		if o.slot == n and o.building:
			sum += o.position
			count += 1
	return sum / count if count else focus

func ground_height(x: float, z: float) -> float:
	var gx := clampi(int(x / cell_size) + map_border, 0, map_width - 1)
	var gy := clampi(int(-z / cell_size) + map_border, 0, map_height - 1)
	return heights[gy * map_width + gx]

# Where a screen position meets the ground.
func ground_at(screen: Vector2) -> Vector3:
	var p := camera.project_ray_origin(screen)
	var d := camera.project_ray_normal(screen)
	if d.y > -0.01:
		return focus
	for i in 600:
		if p.y <= ground_height(p.x, p.z):
			break
		p += d * maxf((p.y - ground_height(p.x, p.z)) * 0.3, 1.0)
	return Vector3(p.x, ground_height(p.x, p.z), p.z)

func place_camera() -> void:
	var back := Vector3(sin(turn), 0, cos(turn))
	camera.position = focus + back * zoom * 0.75 + Vector3.UP * (zoom + 60)
	camera.look_at(focus + Vector3.UP * 20)

func _process(delta: float) -> void:
	if options.has("shot") or options.has("check") or camera.get_parent() == null:
		return
	clock = minf(clock + delta * 1000.0, STEP_MS * 4)
	var stepped := false
	while clock >= STEP_MS and running:
		clock -= STEP_MS
		var ran: int = game.tick()
		running = ran >= 0
		stepped = stepped or ran > 0
	if stepped:
		show_scene()
	var move := Vector3(Input.get_axis("ui_left", "ui_right"), 0, Input.get_axis("ui_up", "ui_down"))
	focus += move.rotated(Vector3.UP, turn) * zoom * 1.5 * delta
	RenderingServer.global_shader_parameter_set("phase", clampf(clock / STEP_MS, 0.0, 1.0))
	place_camera()
	if options.has("seconds"):
		measure(delta)
	label.text = "%d FPS   game step %.1f ms   scene %.1f ms   frame %d" % [Engine.get_frames_per_second(), game.timings().x, game.timings().y, game.frame()]

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			zoom = maxf(zoom * 0.9, 60)
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			zoom = minf(zoom * 1.1, 2500)
	elif event is InputEventMouseMotion and event.button_mask & MOUSE_BUTTON_MASK_MIDDLE:
		turn -= event.relative.x * 0.005

var frame_times: Array[float] = []
var measured := 0.0

func measure(delta: float) -> void:
	measured += delta
	if measured > 2.0: # skip loading
		frame_times.append(delta * 1000.0)
	if measured < float(options.seconds) + 2.0:
		return
	frame_times.sort()
	print("live: %d frames drawn, median %.1f ms, slowest 1%% %.1f ms, longest %.1f ms, game frame %d, step %.2f ms, scene %.2f ms" % [
		frame_times.size(), frame_times[frame_times.size() / 2], frame_times[int(frame_times.size() * 0.99)], frame_times[-1],
		game.frame(), game.timings().x, game.timings().y])
	get_tree().quit()
