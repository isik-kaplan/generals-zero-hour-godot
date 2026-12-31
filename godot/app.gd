extends Node3D
# The whole game. The engine runs on its own thread and hands over finished pictures: the interface as triangles, and the world.
# Options after "--": game=folder base=folder user=folder size=WxH script="wait=ms click=x,y key=code text=word shot=file.png quit" args=...
const BONE_WIDTH := 1536 # must match unit.gdshaderinc
# Godot has already multiplied COLOR with the picture here. Doing it again squares the colours: bright ones stay, dark ones turn black.
const UI_CODE := ["COLOR = COLOR;", "COLOR = vec4(COLOR.rgb, 1.0);", "COLOR = vec4(COLOR.rgb, 1.0);"]
const UI_MODE := ["blend_mix", "blend_add", "blend_mix"]

var app := ZeroHourApp.new()
var options := {}
var size := Vector2i(1600, 900) # of the engine's picture
var textures := {}              # file name -> Texture2D or null
var images := {}                # image number -> ImageTexture
var ui_materials: Array[ShaderMaterial] = []
var ui_items: Array[RID] = []
var ui_root := Node2D.new()
var white: Texture2D
var view := preload("res://view.gd").new()
var bright := ColorRect.new()
var world := Node3D.new()
const SURFACE := preload("res://surface.gd")
var land := Node3D.new()
var chunks := {}
var units := {}
var materials := {}
var part_textures: Array[ImageTexture] = [null, null]
var part_turn := 0
var part_rows := 1 # never less again: a texture of another size costs much more than a few empty rows
var shown := {} # the meshes of the last picture
var effects := preload("res://effects.gd").new()
var camera := Camera3D.new()
var sun := DirectionalLight3D.new()
var fog: ImageTexture
var typing := false
var cursors := preload("res://cursors.gd").new()
var taken := 0
var maps := 0
var user_folder := ""
var leaving := false
var box := preload("res://box.gd").new()
var link := preload("res://link.gd").new()
var updater := preload("res://updater.gd").new()
var shaders := {} # by their text
var warm: RefCounted = preload("res://warm.gd").new()
var ready_to_show := false
var opened := 0 # when, in ms
var sky := MeshInstance3D.new()
var sky_height := 0.0
var snow := preload("res://snow.gd").new()
var flood: MeshInstance3D # water that a broken dam lets go; only three missions have it
var flood_pictures: Array[ImageTexture] = [null, null] # its heights now and one step before
var flood_moved := false
var bar_page: CanvasLayer # while the player changes the control bar
var keys_page: CanvasLayer # while the player changes the keys
var last := {} # numbers of the newest picture, for the tests

func _ready() -> void:
	link.app = self
	updater.app = self
	updater.box = box
	if link.handed_over(): # this start only brought a link
		set_process(false)
		get_tree().quit()
		return
	for a in OS.get_cmdline_user_args():
		var kv := a.split("=", true, 1)
		options[kv[0]] = kv[1] if kv.size() > 1 else "1"
	if not options.has("size") and not options.has("window") and DisplayServer.get_name() != "headless":
		get_window().mode = Window.MODE_FULLSCREEN
		Input.mouse_mode = Input.MOUSE_MODE_CONFINED
		await get_tree().process_frame
	size = get_window().size
	if options.has("size"):
		var s: PackedStringArray = options.size.split("x")
		size = Vector2i(int(s[0]), int(s[1]))
		get_window().size = size
	var game: String = options.get("game", find_game())
	if game.is_empty():
		game = await ask_for_game()
	var user: String = options.get("user", OS.get_user_data_dir())
	DirAccess.make_dir_recursive_absolute(user)
	user_folder = user
	build()
	var online := ConfigFile.new() # [server] address="example.org:8089" room="our secret name": matches through a server
	online.load(user + "/server.cfg")
	app.start({server = options.get("server", online.get_value("server", "address", "")), room = options.get("room", online.get_value("server", "room", "")), game_dir = game, base_dir = options.get("base", find_base(game)), user_dir = user + "/", old_options = options.get("old_options", old_options()), own_bar = own_bar(), width = size.x, height = size.y,
		fps = maxi(60, int(DisplayServer.screen_get_refresh_rate())) if not options.has("script") else 60, sound = 1 if AudioServer.get_driver_name() == "Dummy" else 2, args = arguments(), agreed = agreed()})
	get_tree().auto_accept_quit = false
	app.set_key_names(key_labels())
	box.keys.pressed.connect(open_keys)
	if options.has("script"):
		add_child(preload("res://apptest.gd").new())
	var account := preload("res://account.gd")
	box.address = account.SITE
	if account.OPEN or options.has("site"):
		add_child(account.new())
	opened = Time.get_ticks_msec()
	print("APP window after %d ms" % opened)
	await warm.run(self)
	ready_to_show = true
	for part: Node in [box, link, updater]:
		add_child(part)

# Our control bar: next to the program, inside the Mac's app, or in the project.
func own_bar() -> String:
	var here := OS.get_executable_path().get_base_dir()
	for p in [here.path_join("Coldwake.bar"), here.path_join("../Resources/Coldwake.bar").simplify_path(), ProjectSettings.globalize_path("res://Coldwake.bar")]:
		if FileAccess.file_exists(p):
			return p
	return ProjectSettings.globalize_path("res://Coldwake.bar")

# The options of the player's own Zero Hour. Tests have a folder of their own and take nothing from there.
func old_options() -> String:
	if OS.get_name() != "Windows" or options.has("user"):
		return ""
	return OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("Command and Conquer Generals Zero Hour Data/Options.ini")

# The player's own Zero Hour: chosen earlier, next to this program, what the installer noted, or a Steam library. Nothing is written there.
func find_game() -> String:
	var places := PackedStringArray([FileAccess.get_file_as_string("user://game-folder.txt") if FileAccess.file_exists("user://game-folder.txt") else "",
		OS.get_executable_path().get_base_dir(), ProjectSettings.globalize_path("res://").path_join("../run-full").simplify_path()])
	var steam := PackedStringArray([OS.get_environment("HOME") + "/Library/Application Support/Steam", OS.get_environment("HOME") + "/.local/share/Steam", OS.get_environment("HOME") + "/.steam/steam"])
	if OS.get_name() == "Windows":
		places.append(registry("Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour", "InstallPath"))
		steam = PackedStringArray([registry("Valve\\Steam", "InstallPath")])
	for s in steam:
		var list := s + "/steamapps/libraryfolders.vdf"
		if s.is_empty() or not FileAccess.file_exists(list):
			continue
		for line in FileAccess.get_file_as_string(list).split("\n"):
			var part := line.split("\"")
			if part.size() > 3 and part[1] == "path":
				places.append(part[3].replace("\\\\", "/") + "/steamapps/common/Command & Conquer Generals - Zero Hour")
	for p in places:
		if is_game(p):
			return folder(p)
	return ""

func registry(key: String, value: String) -> String:
	for root in ["HKLM\\SOFTWARE\\WOW6432Node\\", "HKLM\\SOFTWARE\\", "HKCU\\SOFTWARE\\"]:
		var out := []
		if OS.execute("reg", ["query", root + key, "/v", value], out) == 0 and "REG_SZ" in out[0]:
			return out[0].get_slice("REG_SZ", 1).get_slice("\n", 0).strip_edges()
	return ""

func folder(path: String) -> String:
	return path.replace("\\", "/").trim_suffix("/") + "/"

func is_game(path: String) -> bool:
	return not path.is_empty() and FileAccess.file_exists(folder(path) + "INIZH.big")

# Zero Hour needs the files of Generals too. Steam keeps them inside, the disc version next to it.
func find_base(game: String) -> String:
	var places := [game + "ZH_Generals/", folder(game.trim_suffix("/").get_base_dir()) + "Command and Conquer Generals/", folder(game.trim_suffix("/").get_base_dir()) + "Command & Conquer Generals/"]
	if OS.get_name() == "Windows":
		places.append(folder(registry("Electronic Arts\\EA Games\\Generals", "InstallPath")))
	for p: String in places:
		if FileAccess.file_exists(p + "INI.big"):
			return p
	return places[0]

func ask_for_game() -> String:
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	var dialog := FileDialog.new()
	dialog.file_mode = FileDialog.FILE_MODE_OPEN_DIR
	dialog.access = FileDialog.ACCESS_FILESYSTEM
	dialog.title = "Choose your Zero Hour folder (the one with INIZH.big)"
	dialog.canceled.connect(func() -> void: get_tree().quit())
	add_child(dialog)
	while true:
		dialog.popup_centered_ratio(0.7)
		var path: String = await dialog.dir_selected
		if is_game(path):
			var f := FileAccess.open("user://game-folder.txt", FileAccess.WRITE)
			f.store_string(folder(path))
			dialog.queue_free()
			return folder(path)
		dialog.title = "INIZH.big is not in there. Choose your Zero Hour folder"
	return ""

# online=map|seat|people|computers|seed|loss: a match without a lobby, for tests.
func agreed() -> Dictionary:
	var a: PackedStringArray = options.get("online", "").split("|")
	return {map = a[0], seat = int(a[1]), people = int(a[2]), computers = int(a[3]), seed = int(a[4]), loss = int(a[5])} if a.size() == 6 else {}

# match=map computers=N seed=N: watch a match between computer players.
func arguments() -> PackedStringArray:
	var a := PackedStringArray(options.args.split("|")) if options.has("args") else PackedStringArray()
	if options.has("match"):
		a.append_array(["-aiMatch", options.match, "-aiMatchPlayers", options.get("computers", "2"), "-aiMatchSeed", options.get("seed", "1")])
	return a

func build() -> void:
	var one := Image.create(1, 1, false, Image.FORMAT_RGBA8)
	one.fill(Color.WHITE)
	white = ImageTexture.create_from_image(one)
	RenderingServer.global_shader_parameter_set("fog", white)
	RenderingServer.global_shader_parameter_set("fog_area", Vector4(1, 1, 1, 0))
	for gray in 2:
		for i in 3:
			var shader := Shader.new()
			shader.code = "shader_type canvas_item;\nrender_mode %s;\nvoid fragment() {\n\t%s\n%s}\n" % [UI_MODE[i], UI_CODE[i], "\tCOLOR.rgb = vec3(dot(COLOR.rgb, vec3(0.3, 0.59, 0.11)));\n" if gray else ""]
			var m := ShaderMaterial.new()
			m.shader = shader
			ui_materials.append(m)
	var layer := CanvasLayer.new()
	add_child(layer)
	layer.add_child(ui_root)
	var top := CanvasLayer.new() # brightness: over everything, like the graphics card's own table in the original
	top.layer = 100
	add_child(top)
	bright.set_anchors_preset(Control.PRESET_FULL_RECT)
	bright.mouse_filter = Control.MOUSE_FILTER_IGNORE
	bright.visible = false
	var curve := Shader.new()
	curve.code = """shader_type canvas_item;
render_mode blend_disabled;
uniform sampler2D screen : hint_screen_texture, filter_nearest;
uniform float power = 1.0;
void fragment() { COLOR = vec4(pow(texture(screen, SCREEN_UV).rgb, vec3(power)), 1.0); }
"""
	var curved := ShaderMaterial.new()
	curved.shader = curve
	bright.material = curved
	top.add_child(bright)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	var we := WorldEnvironment.new()
	we.environment = env
	get_viewport().disable_3d = true
	add_child(view)
	view.view.add_child(we)
	view.view.add_child(world)
	world.add_child(land)
	sun.directional_shadow_max_distance = 1200
	# The camera is far above the ground, so nothing is near it: one part up to the middle of the view and one behind it, instead of
	# four that are mostly empty. More points and softer edges, or the long shadows of a low sun get steps.
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	sun.directional_shadow_split_1 = 0.45
	sun_shadows(false)
	RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_MEDIUM)
	world.add_child(sun)
	sky.visible = false
	sky.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	world.add_child(sky)
	world.add_child(snow)
	camera.projection = Camera3D.PROJECTION_FRUSTUM
	world.add_child(camera)
	effects.texture = texture
	effects.ground_material = ground_material
	world.add_child(effects)

func _process(_delta: float) -> void:
	if not ready_to_show and Time.get_ticks_msec() < opened + 4500: # a slow computer goes on with it behind the menu
		return
	var f: Dictionary = app.take()
	if f.is_empty():
		if not app.is_running():
			var problem := app.error()
			if problem:
				push_error("The game cannot start: " + problem)
			leave(1 if problem else 0)
		return
	taken += 1
	if taken == 1:
		print("APP engine's first picture after %d ms" % Time.get_ticks_msec())
	if f.has("forget"):
		forget()
	for key: String in f.textures:
		var image: Image = f.textures[key]
		textures[key] = ImageTexture.create_from_image(image) if image else null
		if image == null:
			print("texture missing: ", key)
	for id: int in f.images:
		var image: Image = f.images[id]
		if images.has(id) and Vector2i(images[id].get_size()) == image.get_size():
			images[id].update(image)
		else:
			images[id] = ImageTexture.create_from_image(image)
	show_ui(f.ui)
	for id: int in f.dropped:
		images.erase(id)
	if f.has("new_map"):
		new_map(f)
	view.visible = f.world
	if f.has("chunks") and not f.has("new_map"):
		for c: Dictionary in f.chunks:
			chunks[c.cell].mesh = c.mesh
			for copy: MeshInstance3D in mirrored.get(c.cell, []):
				copy.mesh = c.mesh
	if f.has("meshes"):
		show_world(f)
	RenderingServer.global_shader_parameter_set("phase", f.phase)
	if f.has("camera"):
		var v: Vector4 = f.view
		camera.transform = f.camera
		sky.position = Vector3(camera.position.x, sky_height, camera.position.z)
		var near := 5.0
		if f.has("snow_time"):
			snow.fall(f.snow_time, camera.position)
		camera.set_frustum((v.w - v.z) * near, Vector2(v.x + v.y, v.z + v.w) * near / 2, near, 12000)
	typing = f.typing
	box.in_menu = f.menu
	bright.visible = absf(f.brightness - 1.0) > 0.001
	bright.material.set_shader_parameter("power", 1.0 / f.brightness)
	if sun.shadow_enabled != f.sun_shadows:
		sun_shadows(f.sun_shadows)
	if f.has("cursor_file"):
		cursors.add(f.cursor, f.cursor_file)
	cursors.show(f.cursor)
	if f.has("bar_page") and bar_page == null:
		bar_page = preload("res://bar_page.gd").new()
		bar_page.app = app
		bar_page.file = user_folder.path_join("bar.cfg")
		bar_page.closed.connect(func() -> void: bar_page = null)
		add_child(bar_page)
	if f.has("screenshot"):
		screenshot(f.screenshot)
	last = f

# The page for the keys, from the main menu or from the page of the control bar.
func open_keys() -> void:
	if keys_page:
		return
	keys_page = preload("res://keys_page.gd").new()
	keys_page.app = app
	keys_page.codes = KEYS
	keys_page.labels = key_labels()
	keys_page.file = user_folder.path_join("keys.cfg")
	keys_page.closed.connect(func() -> void: keys_page = null)
	add_child(keys_page)

# What is printed on the keys of this keyboard, by scan code: the game knows them by their place.
func key_labels() -> PackedStringArray:
	var out := PackedStringArray()
	out.resize(256)
	for key: Key in KEYS:
		var label := key
		if DisplayServer.get_name() != "headless" and (key < KEY_0 or key > KEY_9): # a French keyboard has other signs on these, but everybody calls them by their number
			label = DisplayServer.keyboard_get_label_from_physical(key)
		out[KEYS[key]] = String.chr(label).to_upper() if label > 32 and label < 0x3000 else OS.get_keycode_string(label).replace("Kp ", "Num ")
	return out

# The picture for the shadows takes 128 MB of graphics memory, so it exists only while they are switched on.
func sun_shadows(on: bool) -> void:
	sun.shadow_enabled = on
	RenderingServer.directional_shadow_atlas_set_size(8192 if on else 256, true)

func screenshot(file: String) -> void:
	await RenderingServer.frame_post_draw
	var image := get_viewport().get_texture().get_image()
	var folder: String = user_folder.path_join("Screenshots")
	DirAccess.make_dir_absolute(folder)
	if image:
		WorkerThreadPool.add_task(func() -> void: image.save_jpg(folder.path_join(file), 0.9)) # the function keeps the picture alive

func texture(file: String) -> Texture2D:
	return textures.get(file)

func show_ui(batches: Array) -> void:
	ui_root.scale = get_viewport().get_visible_rect().size / Vector2(size)
	while ui_items.size() < batches.size():
		var item := RenderingServer.canvas_item_create()
		RenderingServer.canvas_item_set_parent(item, ui_root.get_canvas_item())
		RenderingServer.canvas_item_set_draw_index(item, ui_items.size())
		RenderingServer.canvas_item_set_default_texture_filter(item, RenderingServer.CANVAS_ITEM_TEXTURE_FILTER_LINEAR)
		ui_items.append(item)
	for i in ui_items.size():
		RenderingServer.canvas_item_clear(ui_items[i])
		if i >= batches.size():
			continue
		var b: Array = batches[i] # texture, blend, indices, points, colors, uvs
		var t: Texture2D = images.get(b[0]) if b[0] is int else (textures.get(b[0]) if b[0] else white)
		if t == null:
			continue
		RenderingServer.canvas_item_set_material(ui_items[i], ui_materials[b[1]].get_rid())
		RenderingServer.canvas_item_add_triangle_array(ui_items[i], b[2], b[3], b[4], b[5], PackedInt32Array(), PackedFloat32Array(), t.get_rid())

# The pictures and models of the map before. Compiled shaders stay, so that the new map does not begin with a stutter.
func forget() -> void:
	for id: int in units:
		units[id].queue_free()
	units.clear()
	shown = {}
	textures.clear()
	for all: Dictionary in [materials, effects.materials]:
		for key in all.keys():
			if not all[key] is Shader:
				all.erase(key)
	effects.forget()

func new_map(f: Dictionary) -> void:
	maps += 1
	for c in land.get_children():
		c.queue_free()
	chunks.clear()
	mirrored.clear()
	flood = null
	if f.has("snow"):
		snow.begin(f.snow, texture(f.snow.texture))
	else:
		snow.end()
	var data := Image.create(8, 2, false, Image.FORMAT_RGBAF)
	for s in 2:
		for i in 8:
			var v: Vector3 = f.lights[s][i]
			data.set_pixel(i, s, Color(v.x, v.y, v.z))
	light_texture = ImageTexture.create_from_image(data)
	RenderingServer.global_shader_parameter_set("lights", light_texture)
	RenderingServer.global_shader_parameter_set("infantry_light", f.infantry)
	var land_look := land_material(f.ground_layers)
	for k in ["clouds", "pattern"]:
		var over: Texture2D = texture(f[k]) if f[k] else null
		RenderingServer.global_shader_parameter_set(k, over if over else white)
	var toward: Vector3 = f.lights[1][2]
	if absf(toward.y) < 0.999:
		sun.look_at_from_position(Vector3.ZERO, toward)
	else:
		sun.rotation_degrees = Vector3(-90, 0, 0)
	for c: Dictionary in f.chunks:
		var node := MeshInstance3D.new()
		node.mesh = c.mesh
		node.material_override = land_look
		land.add_child(node)
		chunks[c.cell] = node
	mirror_edges()
	var look := water_material(f.water_look)
	water_look = f.water_look
	add_waves(f.waves)
	for w: Dictionary in f.water:
		for i in w.points.size(): # water at the edge of the map goes on beyond it
			var p: Vector2 = w.points[i]
			w.points[i] = Vector2(p.x - 1500 if p.x < 30 else p.x + 1500 if p.x > f.land.x - 30 else p.x, p.y + 1500 if p.y > -30 else p.y - 1500 if p.y < 30 - f.land.y else p.y)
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
		node.material_override = look
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		land.add_child(node)
var water_look := {}
var mirrored := {} # cell -> copies beyond the edge of the map
var beyond: Node3D # holds them; they know nothing of the fog, so they show only while a script lights the land there
var beyond_lit := false
var light_texture: ImageTexture
var flash_texture: ImageTexture

const CLOUDS := """global uniform sampler2D clouds : filter_linear_mipmap, repeat_enable;
global uniform sampler2D pattern : filter_linear_mipmap, repeat_enable;
varying vec3 shade;
vec3 cloud(vec3 at, float time) { return texture(clouds, vec2(at.x, -at.z) / 315.0 - time * vec2(0.02, 0.03)).rgb; }
vec3 overlay(vec3 at, float time) { return texture(pattern, vec2(at.x, -at.z) / 315.0).rgb * cloud(at, time); }
"""
const GROUND_POINT := """	vec3 ambient_light, direct_light;
	world_at = VERTEX;
	shine(VERTEX, NORMAL, vec3(0.0), 1.0, ambient_light, direct_light);
	shade = clamp(ambient_light + direct_light, 0.0, 1.0);
	in_lamp = facing_lamp(NORMAL);
"""

# The ground: up to three textures blended over each other, then light, pattern, clouds and fog.
func land_material(info: Dictionary) -> ShaderMaterial:
	if info.has("plain"):
		print("live: ground: %d textures, cells: %d plain, %d blended, %d with a third texture, %d stretched on cliffs, %d with a drawn border" % [info.images.size(), info.plain, info.blended, info.third, info.stretched, info.edges])
	var shader := compiled("""shader_type spatial;
render_mode cull_disabled, ambient_light_disabled, specular_disabled, depth_draw_opaque;
#define LIGHT_SET 0
#include "res://light.gdshaderinc"
%suniform sampler2DArray layers : filter_linear_mipmap_anisotropic, repeat_enable;
varying vec2 third_at;
varying vec2 cover;
varying flat vec3 number;
void vertex() {
%s	number = floor(CUSTOM1.rgb * 255.0 + 0.5);
	third_at = CUSTOM0.xy;
	cover = COLOR.rg;
}
void fragment() {
	vec3 c = mix(texture(layers, vec3(UV, number.x)).rgb, texture(layers, vec3(UV2, number.y)).rgb, cover.x);
	c = mix(c, texture(layers, vec3(third_at, number.z)).rgb, cover.y);
	ALBEDO = c * shade * overlay(world_at, TIME) * seen(world_at);
}
#include "res://lit.gdshaderinc"
""" % [CLOUDS, GROUND_POINT])
	var m := ShaderMaterial.new()
	m.shader = shader
	var layers := Texture2DArray.new()
	if layers.create_from_images(info.images) == OK:
		m.set_shader_parameter("layers", layers)
	return m

# For things that lie on the ground and do not move.
func lit_material(t: Texture2D, modes: String, alpha: String, bridge := false) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = compiled("""shader_type spatial;
render_mode cull_disabled, ambient_light_disabled, specular_disabled, %s;
#define LIGHT_SET 0
#include "res://light.gdshaderinc"
%suniform sampler2D albedo : filter_linear_mipmap_anisotropic, repeat_enable;
void vertex() {
%s}
void fragment() {
	vec4 c = texture(albedo, UV);
	ALBEDO = c.rgb * shade * %s * seen(world_at);
	%s
}
#include "res://lit.gdshaderinc"
""" % [modes, CLOUDS, "	world_at = VERTEX;\n	shade = COLOR.rgb;\n	in_lamp = 1.0;\n" if bridge else GROUND_POINT, "cloud(world_at, TIME)" if bridge else "overlay(world_at, TIME)", alpha])
	m.set_shader_parameter("albedo", t)
	return m

func ground_material(kind: int, file: String) -> Material:
	if kind == 2: # bridges
		return lit_material(texture(file), "depth_draw_opaque", "ALPHA = c.a;\n\tALPHA_SCISSOR_THRESHOLD = 0.4;", true)
	var m := lit_material(texture(file), "depth_draw_never", "ALPHA = c.a;")
	m.render_priority = -20 + kind
	return m

# As the original: a wobbling texture with sparkles, clear at the shore and more solid with depth.
func water_material(look: Dictionary, moving := false) -> ShaderMaterial:
	var shader := compiled("""shader_type spatial;
render_mode cull_disabled, unshaded, depth_draw_never, %s;
#define LIGHT_SET 0
#include "res://light.gdshaderinc"
uniform sampler2D surface : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D sparkles : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform sampler2D depths : hint_depth_texture, filter_nearest, repeat_disable;
uniform vec3 color;
uniform float full_depth;
uniform float opacity;
%s
void fragment() {
	float t = TIME * 0.06;
	vec2 at = vec2(world_at.x, -world_at.z);
	vec2 uv = at / 150.0 + 0.02 * vec2(cos(11.0 * t), cos(5.0 * t)) * sin(25.0 * t + at * 0.0785398);
	vec3 c = texture(surface, uv).rgb * color + texture(sparkles, vec2(at.x, at.y + 0.3 * at.x) / 50.0).rgb * texture(noise, at / 16.0 + t).rgb;
	vec4 ground = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, texture(depths, SCREEN_UV).r, 1.0);
	float deep = world_at.y - (INV_VIEW_MATRIX * vec4(ground.xyz / ground.w, 1.0)).y;
	ALBEDO = clamp(c, 0.0, 1.0) * seen(world_at);
	ALPHA = full_depth > 0.0 ? clamp(deep / full_depth, 0.0, opacity) : opacity;
}
""" % ["blend_add" if look.additive else "blend_mix", FLOOD if moving else "void vertex() { world_at = VERTEX; }"])
	var m := ShaderMaterial.new()
	m.shader = shader
	m.render_priority = -10
	m.set_shader_parameter("surface", texture(look.texture))
	m.set_shader_parameter("sparkles", texture("WaterSurfaceBubbles.tga"))
	m.set_shader_parameter("noise", texture("Noise0000.tga"))
	for k in ["color", "full_depth", "opacity"]:
		m.set_shader_parameter(k, look[k])
	return m

# Wide screens see past the end of the map. It is black there, as in the original, but a script can light it: then the outermost land goes on as in a mirror.
func mirror_edges() -> void:
	beyond = Node3D.new()
	beyond.visible = beyond_lit
	land.add_child(beyond)
	var all := AABB()
	for cell: Vector2i in chunks:
		var box: AABB = chunks[cell].mesh.get_aabb()
		all = all.merge(box) if all.has_surface() else box
	for cell: Vector2i in chunks:
		var source: MeshInstance3D = chunks[cell]
		var box := source.mesh.get_aabb()
		for x: int in [-1, 0, 1]:
			for z: int in [-1, 0, 1]:
				if x == 0 and z == 0:
					continue
				var edge := Vector3(all.end.x if x > 0 else all.position.x, 0, all.end.z if z > 0 else all.position.z)
				var away_x := box.position.x - edge.x if x < 0 else edge.x - box.end.x
				var away_z := box.position.z - edge.z if z < 0 else edge.z - box.end.z
				if (x and away_x > 600) or (z and away_z > 600):
					continue
				var copy := MeshInstance3D.new()
				copy.mesh = source.mesh
				copy.material_override = source.material_override
				copy.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
				copy.transform = Transform3D(Basis.from_scale(Vector3(-1 if x else 1, 1, -1 if z else 1)), Vector3(2 * edge.x if x else 0.0, 0, 2 * edge.z if z else 0.0))
				beyond.add_child(copy)
				if not mirrored.has(cell):
					mirrored[cell] = []
				mirrored[cell].append(copy)

const FLOOD := """global uniform float phase;
uniform sampler2D heights_now : filter_nearest, repeat_disable;
uniform sampler2D heights_before : filter_nearest, repeat_disable;
uniform vec2 first;
uniform vec2 along;
uniform vec2 across;
void vertex() {
	ivec2 p = ivec2(UV * vec2(textureSize(heights_now, 0) - 1) + 0.5);
	vec2 at = first + along * float(p.x) + across * float(p.y);
	VERTEX = vec3(at.x, mix(texelFetch(heights_before, p, 0).r, texelFetch(heights_now, p, 0).r, phase), at.y);
	world_at = VERTEX;
}"""

# The surface lies under the ground until the dam breaks and is not drawn then. A step costs one small picture of heights.
func show_flood(f: Dictionary) -> void:
	if not f.has("moving_water"):
		if flood_moved: # at rest: the step before is the same as now
			flood_moved = false
			flood.material_override.set_shader_parameter("heights_before", flood_pictures[0])
		return
	var w: Dictionary = f.moving_water
	var heights: Image = w.heights
	if flood == null:
		var grid := PlaneMesh.new() # the shader puts its points in their places
		grid.subdivide_width = heights.get_width() - 2
		grid.subdivide_depth = heights.get_height() - 2
		flood = MeshInstance3D.new()
		flood.mesh = grid
		flood.material_override = water_material(water_look, true)
		flood.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		var corner := Vector2(w.first.x, w.first.z)
		var box := AABB(Vector3(corner.x, -1000, corner.y), Vector3(0, 3000, 0))
		for end: Vector2 in [corner + w.along * (heights.get_width() - 1), corner + w.across * (heights.get_height() - 1), corner + w.along * (heights.get_width() - 1) + w.across * (heights.get_height() - 1)]:
			box = box.expand(Vector3(end.x, 0, end.y))
		flood.custom_aabb = box
		for k in ["along", "across"]:
			flood.material_override.set_shader_parameter(k, w[k])
		flood.material_override.set_shader_parameter("first", corner)
		land.add_child(flood)
		flood_pictures = [ImageTexture.create_from_image(heights), ImageTexture.create_from_image(heights)]
	flood_pictures.reverse()
	flood_pictures[0].update(heights)
	flood.material_override.set_shader_parameter("heights_now", flood_pictures[0])
	flood.material_override.set_shader_parameter("heights_before", flood_pictures[1])
	flood_moved = true
	flood.visible = w.shows

# The waves at the shore move in the shader, so they cost nothing.
func add_waves(w: PackedFloat32Array) -> void:
	if w.is_empty():
		return
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	st.set_custom_format(0, SurfaceTool.CUSTOM_RGBA_FLOAT)
	for i in range(0, w.size(), 8):
		for corner in [0, 1, 2, 2, 1, 3]:
			st.set_custom(0, Color(w[i + 3], w[i + 4], w[i + 5], w[i + 6]))
			st.set_uv(Vector2(corner & 1, corner >> 1))
			st.set_uv2(Vector2(w[i + 7], 0))
			st.add_vertex(Vector3(w[i], w[i + 1], -w[i + 2]))
	var shader := compiled("""shader_type spatial;
render_mode cull_disabled, unshaded, depth_draw_never;
#define LIGHT_SET 0
#include "res://light.gdshaderinc"
uniform sampler2D albedo : filter_linear_mipmap, repeat_disable;
varying float strength;
// pond, ocean, close ocean, close ocean double, radial: width and height at the beach, way, speed per ms
const vec4 SHAPE[5] = {vec4(28.0, 18.0, 25.0, 0.018), vec4(55.0, 36.0, 80.0, 0.015), vec4(55.0, 36.0, 80.0, 0.015), vec4(55.0, 36.0, 80.0, 0.015), vec4(55.0, 27.0, 80.0, 0.015)};
// time to fade, width at first, height at first, time until the back turns
const vec4 START[5] = {vec4(900.0, 0.01, 0.18, 1500.0), vec4(2000.0, 0.5, 0.18, 1000.0), vec4(2000.0, 0.05, 0.18, 1000.0), vec4(4000.0, 0.01, 0.18, 2000.0), vec4(2000.0, 0.01, 8.0, 2000.0)};
void vertex() {
	int kind = int(CUSTOM0.w + 0.5);
	vec4 shape = SHAPE[kind], start = START[kind];
	float width = shape.x, height = shape.y, speed = shape.w;
	float back = width * start.y * start.z; // depth of the wave when it appears
	float reach = (shape.z - height) / speed, stop = 2.0 * height / speed;
	float slower = -speed * speed / (2.0 * height), follow = 2.0 * back / (stop * stop);
	float t = mod(TIME * 1000.0 + CUSTOM0.z, reach + 2.0 * stop);
	float front, tail;
	if (t < reach) {
		strength = t / reach;
		width *= mix(start.y, 1.0, strength);
		front = speed * t;
		tail = front - back;
	} else {
		float e = t - reach, turn = stop + start.w;
		strength = 1.0 - clamp((e - stop) / start.x, 0.0, 1.0);
		front = speed * (reach + e) + 0.5 * slower * e * e;
		tail = speed * reach - back + (e > turn ? 0.5 * follow * turn * turn + 0.5 * slower * (e - turn) * (e - turn) : 0.5 * follow * e * e);
	}
	vec2 way = CUSTOM0.xy, across = vec2(way.y, -way.x);
	vec2 at = way * ((UV.y > 0.5 ? front : tail) - shape.z) + across * (UV.x - 0.5) * width;
	VERTEX += vec3(at.x, 0.0, -at.y);
	world_at = VERTEX;
	UV.x = abs(UV2.x - UV.x);
}
void fragment() {
	vec4 c = texture(albedo, UV);
	ALBEDO = c.rgb * seen(world_at);
	ALPHA = c.a * strength;
}
""")
	var m := ShaderMaterial.new()
	m.shader = shader
	m.render_priority = -9
	m.set_shader_parameter("albedo", texture("wave256.tga"))
	var node := MeshInstance3D.new()
	node.mesh = st.commit()
	node.material_override = m
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	node.extra_cull_margin = 100
	land.add_child(node)

# Many textures, few kinds of shader: compiling one takes long.
func compiled(code: String) -> Shader:
	if not shaders.has(code):
		shaders[code] = Shader.new()
		shaders[code].code = code
	return shaders[code]

func unit_material(s: Dictionary, skinned: bool, fade: bool, kind: int) -> ShaderMaterial:
	var key := "%s|%s|%s|%s|%s|%d" % [s.passes, s.two_sided, s.house, skinned, fade, kind]
	if materials.has(key):
		return materials[key]
	var code := SURFACE.code(s, fade, kind)
	var m := ShaderMaterial.new()
	m.shader = compiled(code)
	m.set_shader_parameter("skinned", skinned)
	if kind < SURFACE.COVERED:
		SURFACE.fill(m, s, texture)
	else:
		m.render_priority = -5 # before smoke and fire
	materials[key] = m
	return m

# For a surface of a mod or another map that looks.gd does not know: its picture, plainly lit, for the seconds until its shader is ready.
func simple_look(s: Dictionary) -> Dictionary:
	var p: Dictionary = s.passes[0].duplicate()
	var stage: Dictionary = p.stages[0].duplicate()
	stage.merge({mapping = 0, uvs = 0, slides = false}, true)
	p.merge({stages = [stage, {texture = "", mapping = 0, uvs = 0, slides = false, scale = Vector2.ONE}], gradient = 1, detail_color = 0, detail_alpha = 0, alpha_test = false, lit = true, ambient_from_mesh = false, diffuse_from_mesh = false}, true)
	if p.dst != SURFACE.ZERO:
		p.merge({src = 2, dst = SURFACE.ONE_MINUS_SRC_ALPHA}, true)
	return {two_sided = false, house = 0, passes = [p]}

func finish_later(mesh: ArrayMesh, late: Dictionary) -> void:
	for m: ShaderMaterial in late.values():
		m.shader.get_rid() # starts the work; whoever draws it too early waits for it
	await get_tree().create_timer(1.0).timeout
	var unseen := MeshInstance3D.new()
	unseen.mesh = mesh
	unseen.visible = false
	for i: int in late:
		unseen.set_surface_override_material(i, late[i])
	world.add_child(unseen)
	await get_tree().create_timer(6.0).timeout
	for i: int in late:
		mesh.surface_set_material(i, late[i])
	unseen.queue_free()

func add_mesh(id: int, info: Dictionary) -> void:
	var mesh: ArrayMesh = info.mesh
	var late := {}
	for i in mesh.get_surface_count():
		var s: Dictionary = info.surfaces[i]
		var known := shaders.size()
		var m := unit_material(s, info.skinned, id < 0, maxi(id, 0) >> 24)
		if shaders.size() > known and ready_to_show:
			late[i] = m
			print("live: not in looks.gd: %s, %s" % [warm.line(s, mesh.surface_get_format(i), id < 0, maxi(id, 0) >> 24), info.name])
			known = shaders.size()
			var simple := unit_material(simple_look(s), info.skinned, id < 0, maxi(id, 0) >> 24)
			if shaders.size() == known:
				m = simple
		mesh.surface_set_material(i, m)
	if late:
		finish_later(mesh, late)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.use_custom_data = true
	mm.mesh = mesh
	mm.custom_aabb = AABB(Vector3(-1000, -1000, -12000), Vector3(14000, 3000, 14000))
	var node := MultiMeshInstance3D.new()
	node.multimesh = mm
	if id < 0 or id >> 24 >= SURFACE.COVERED:
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	node.visible = false
	world.add_child(node)
	units[id] = node

func show_world(f: Dictionary) -> void:
	for id: int in f.new_meshes:
		add_mesh(id, f.new_meshes[id])
	update_parts(f.matrices)
	var meshes: Dictionary = f.meshes
	for id: int in shown:
		if not meshes.has(id):
			units[id].visible = false
	shown = meshes
	for id: int in meshes:
		units[id].visible = true
		var mm: MultiMesh = units[id].multimesh
		var buffer: PackedFloat32Array = meshes[id]
		var count := buffer.size() / 20
		if mm.instance_count != count:
			mm.instance_count = count
		mm.buffer = buffer
	show_flashes(f.flashes)
	for k in ["gray", "fade"]:
		view.look.set_shader_parameter(k, f[k])
	view.look.set_shader_parameter("gray_tint", f.gray_color)
	view.look.set_shader_parameter("fade_strength", f.fade_value)
	view.show_blur(f.blur, f.blur_adds, f.blur_scene)
	show_flood(f)
	show_sky(f)
	effects.show_effects(f.effects)
	for kind: int in f.ground:
		effects.show_ground_kind(kind, f.ground[kind])
	if f.has("fog"):
		beyond_lit = f.fog.get_pixel(0, 0).r > 0.0
		if is_instance_valid(beyond):
			beyond.visible = beyond_lit
		if fog and Vector2i(fog.get_size()) == f.fog.get_size():
			fog.update(f.fog)
		else:
			fog = ImageTexture.create_from_image(f.fog)
			RenderingServer.global_shader_parameter_set("fog", fog)
		RenderingServer.global_shader_parameter_set("fog_area", Vector4(1.0 / f.fog_size.x, 1.0 / f.fog_size.y, f.fog_border, 0))

# Some missions show a sky. It stays around the camera and has no light or fog of its own.
func show_sky(f: Dictionary) -> void:
	sky.visible = f.has("sky")
	if not sky.visible:
		return
	sky_height = f.sky
	if f.has("sky_mesh"):
		sky.mesh = f.sky_mesh
		for i in sky.mesh.get_surface_count():
			var m := ShaderMaterial.new()
			m.shader = compiled("shader_type spatial;\nrender_mode unshaded, cull_disabled;\nuniform sampler2D albedo : filter_linear_mipmap, repeat_disable;\nvoid fragment() { ALBEDO = texture(albedo, UV).rgb; }\n")
			m.set_shader_parameter("albedo", texture(f.sky_textures[i]))
			sky.set_surface_override_material(i, m)

# Up to 32 explosions light up what is around them.
func show_flashes(list: PackedFloat32Array) -> void:
	var count := mini(list.size() / 8, 32)
	RenderingServer.global_shader_parameter_set("flash_count", count)
	if count == 0:
		return
	var data := PackedFloat32Array()
	data.resize(32 * 8)
	for i in count:
		for k in 4:
			data[i * 4 + k] = list[i * 8 + k]
			data[(32 + i) * 4 + k] = list[i * 8 + 4 + k]
	var image := Image.create_from_data(32, 2, false, Image.FORMAT_RGBAF, data.to_byte_array())
	if flash_texture:
		flash_texture.update(image)
	else:
		flash_texture = ImageTexture.create_from_image(image)
		RenderingServer.global_shader_parameter_set("flashes", flash_texture)

func update_parts(data: PackedFloat32Array) -> void:
	while part_rows * BONE_WIDTH * 4 < data.size():
		part_rows *= 2
	data.resize(part_rows * BONE_WIDTH * 4)
	var image := Image.create_from_data(BONE_WIDTH, part_rows, false, Image.FORMAT_RGBAF, data.to_byte_array())
	part_turn = 1 - part_turn
	if part_textures[part_turn] and part_textures[part_turn].get_height() == part_rows:
		part_textures[part_turn].update(image)
	else:
		part_textures[part_turn] = ImageTexture.create_from_image(image)
		for i in 2: # another texture means work for every material, so only when it must be larger
			RenderingServer.global_shader_parameter_set(["parts_first", "parts_second"][i], part_textures[i] if part_textures[i] else part_textures[part_turn])
	RenderingServer.global_shader_parameter_set("parts_turn", part_turn)

# Others may still play a match that runs through this computer: then the program stays as a small window until they are done.
# Closing it once more ends it at once.
func leave(code := 0) -> void:
	if leaving:
		get_tree().quit(code)
		return
	leaving = true
	set_process(false)
	AudioServer.set_bus_mute(0, true)
	app.input(5, 0, 0, 0, false, false)
	if app.still_hosting():
		DisplayServer.window_set_title("Coldwake: the others are still playing. Close again to end their match")
		DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED)
		DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_MINIMIZED)
		while app.still_hosting():
			await get_tree().create_timer(1.0).timeout
	updater.replace() # nothing may be loaded from our files after this
	app.quit()
	get_tree().quit(code)

func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		leave()
	elif what == NOTIFICATION_APPLICATION_FOCUS_IN or what == NOTIFICATION_APPLICATION_FOCUS_OUT:
		app.input(5, 0, 0, 0, what == NOTIFICATION_APPLICATION_FOCUS_IN, false)
		if what == NOTIFICATION_APPLICATION_FOCUS_IN:
			app.set_key_names(key_labels()) # the layout may be another one now

func _input(event: InputEvent) -> void:
	if bar_page or keys_page or box.takes(event): # the page has the mouse and the keys
		return
	if event is InputEventMouse:
		var at := Vector2i(event.position / ui_root.scale)
		if event is InputEventMouseMotion:
			app.input(0, at.x, at.y, 0, false, false)
		elif event.button_index == MOUSE_BUTTON_WHEEL_UP or event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			if event.pressed: # touchpads and fine wheels send parts of a notch, which is 120
				app.input(2, at.x, at.y, roundi(120 * event.factor) * (1 if event.button_index == MOUSE_BUTTON_WHEEL_UP else -1), false, false)
		elif event.button_index <= MOUSE_BUTTON_MIDDLE:
			app.input(1, at.x, at.y, event.button_index, event.pressed, event.double_click)
	elif event is InputEventKey:
		if typing and event.pressed and event.unicode >= 32:
			app.input(4, 0, 0, event.unicode, true, false)
		var code: int = KEYS.get(event.physical_keycode, 0)
		if event.location == KEY_LOCATION_RIGHT:
			code = {KEY_SHIFT: 54, KEY_CTRL: 157, KEY_ALT: 184}.get(event.physical_keycode, code)
		if code and not event.echo:
			app.input(3, 0, 0, code, event.pressed, false)

# Scan codes of a PC keyboard, extended keys plus 128.
const KEYS := {
	KEY_ESCAPE: 1, KEY_1: 2, KEY_2: 3, KEY_3: 4, KEY_4: 5, KEY_5: 6, KEY_6: 7, KEY_7: 8, KEY_8: 9, KEY_9: 10, KEY_0: 11, KEY_MINUS: 12, KEY_EQUAL: 13, KEY_BACKSPACE: 14,
	KEY_TAB: 15, KEY_Q: 16, KEY_W: 17, KEY_E: 18, KEY_R: 19, KEY_T: 20, KEY_Y: 21, KEY_U: 22, KEY_I: 23, KEY_O: 24, KEY_P: 25, KEY_BRACKETLEFT: 26, KEY_BRACKETRIGHT: 27, KEY_ENTER: 28, KEY_CTRL: 29,
	KEY_A: 30, KEY_S: 31, KEY_D: 32, KEY_F: 33, KEY_G: 34, KEY_H: 35, KEY_J: 36, KEY_K: 37, KEY_L: 38, KEY_SEMICOLON: 39, KEY_APOSTROPHE: 40, KEY_QUOTELEFT: 41, KEY_SHIFT: 42, KEY_BACKSLASH: 43,
	KEY_Z: 44, KEY_X: 45, KEY_C: 46, KEY_V: 47, KEY_B: 48, KEY_N: 49, KEY_M: 50, KEY_COMMA: 51, KEY_PERIOD: 52, KEY_SLASH: 53, KEY_KP_MULTIPLY: 55, KEY_ALT: 56, KEY_SPACE: 57, KEY_CAPSLOCK: 58,
	KEY_F1: 59, KEY_F2: 60, KEY_F3: 61, KEY_F4: 62, KEY_F5: 63, KEY_F6: 64, KEY_F7: 65, KEY_F8: 66, KEY_F9: 67, KEY_F10: 68, KEY_NUMLOCK: 69, KEY_SCROLLLOCK: 70,
	KEY_KP_7: 71, KEY_KP_8: 72, KEY_KP_9: 73, KEY_KP_SUBTRACT: 74, KEY_KP_4: 75, KEY_KP_5: 76, KEY_KP_6: 77, KEY_KP_ADD: 78, KEY_KP_1: 79, KEY_KP_2: 80, KEY_KP_3: 81, KEY_KP_0: 82, KEY_KP_PERIOD: 83,
	KEY_F11: 87, KEY_F12: 88, KEY_KP_ENTER: 156, KEY_KP_DIVIDE: 181, KEY_HOME: 199, KEY_UP: 200, KEY_PAGEUP: 201, KEY_LEFT: 203, KEY_RIGHT: 205, KEY_END: 207, KEY_DOWN: 208, KEY_PAGEDOWN: 209, KEY_INSERT: 210, KEY_DELETE: 211}
