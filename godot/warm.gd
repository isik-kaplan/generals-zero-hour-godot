extends RefCounted
# The first use of a shader takes up to a second on a new computer and after an update, and the picture waits for it. So everything that a match can
# show is made here once, while the engine reads its files: Godot and the graphics driver work on what is in the world but not visible with
# many threads. Afterwards both remember it, and later starts are quick.
const LOOKS := preload("res://looks.gd").LOOKS
const POINTS := Mesh.ARRAY_FORMAT_VERTEX | Mesh.ARRAY_FORMAT_NORMAL | Mesh.ARRAY_FORMAT_TEX_UV | Mesh.ARRAY_FORMAT_INDEX
const COLORED := POINTS | Mesh.ARRAY_FORMAT_COLOR
const LINES := COLORED | Mesh.ARRAY_FORMAT_CUSTOM0 | Mesh.ARRAY_CUSTOM_RGBA_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT
const GROUND := COLORED | Mesh.ARRAY_FORMAT_TEX_UV2 | Mesh.ARRAY_FORMAT_CUSTOM0 | Mesh.ARRAY_FORMAT_CUSTOM1 | Mesh.ARRAY_CUSTOM_RG_FLOAT << Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT
var things := Node3D.new() # never visible

# A triangle with the same kinds of data for each point as the real thing: a pipeline fits only those.
func triangle(format: int) -> ArrayMesh:
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3.ZERO, Vector3.RIGHT, Vector3.BACK])
	a[Mesh.ARRAY_NORMAL] = PackedVector3Array([Vector3.UP, Vector3.UP, Vector3.UP])
	a[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2.ZERO, Vector2.ZERO, Vector2.ZERO])
	a[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2])
	if format & Mesh.ARRAY_FORMAT_COLOR:
		a[Mesh.ARRAY_COLOR] = PackedColorArray([Color.WHITE, Color.WHITE, Color.WHITE])
	if format & Mesh.ARRAY_FORMAT_TEX_UV2:
		a[Mesh.ARRAY_TEX_UV2] = a[Mesh.ARRAY_TEX_UV]
	for i in 2:
		if format & (Mesh.ARRAY_FORMAT_CUSTOM0 << i):
			var kind := format >> (Mesh.ARRAY_FORMAT_CUSTOM0_SHIFT + i * Mesh.ARRAY_FORMAT_CUSTOM_BITS) & Mesh.ARRAY_FORMAT_CUSTOM_MASK
			var list: Variant = PackedByteArray() if kind == Mesh.ARRAY_CUSTOM_RGBA8_UNORM else PackedFloat32Array()
			list.resize(6 if kind == Mesh.ARRAY_CUSTOM_RG_FLOAT else 12)
			a[Mesh.ARRAY_CUSTOM0 + i] = list
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a, [], {}, format & ~((1 << Mesh.ARRAY_FORMAT_CUSTOM_BASE) - 1) & 0x1FFFFFF)
	return mesh

func add(format: int, look: Material, shadow := true) -> void:
	var node := MeshInstance3D.new()
	node.mesh = triangle(format)
	node.material_override = look
	if not shadow:
		node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	things.add_child(node)

# The line for looks.gd.
static func line(s: Dictionary, format: int, fade: bool, kind: int) -> String:
	var passes := []
	for p: Dictionary in s.passes:
		var stages := []
		for t: Dictionary in p.stages:
			var special: String = t.texture.left(4).to_upper()
			stages.append([special if special in ["ZHCA", "ZHCD"] else "x" if t.texture else "", t.mapping, t.uvs, int(t.slides)])
		passes.append([p.src, p.dst, p.gradient, p.detail_color, p.detail_alpha, int(p.alpha_test), int(p.lit), int(p.ambient_from_mesh), int(p.diffuse_from_mesh), stages])
	return JSON.stringify([format, int(s.two_sided), int(s.house == 1), int(fade), kind, passes])

func surface(look: Array) -> Dictionary:
	var passes := []
	for p: Array in look[5]:
		var stages := []
		for t: Array in p[9]:
			stages.append({texture = t[0], mapping = t[1], uvs = t[2], slides = t[3] == 1, scale = Vector2.ONE})
		passes.append({src = p[0], dst = p[1], gradient = p[2], detail_color = p[3], detail_alpha = p[4], alpha_test = p[5] == 1, lit = p[6] == 1, ambient_from_mesh = p[7] == 1, diffuse_from_mesh = p[8] == 1,
			stages = stages, ambient = Vector3.ONE, diffuse = Vector3.ONE, emissive = Vector3.ZERO, opacity = 1.0})
	return {two_sided = look[1] == 1, house = look[2], passes = passes}

func run(app: Node3D) -> void:
	var began := Time.get_ticks_msec()
	things.visible = false
	app.world.add_child(things)
	# Ground, roads, scorch marks, bridges and water
	add(GROUND, app.land_material({images = [Image.create(4, 4, false, Image.FORMAT_RGBA8)]}))
	for format: int in [POINTS, COLORED]:
		add(format, app.ground_material(0, ""), false)
		add(format, app.ground_material(2, ""))
	for additive in 2:
		var water := {additive = additive == 1, texture = "", color = Vector3.ONE, full_depth = 1.0, opacity = 1.0}
		add(POINTS & ~Mesh.ARRAY_FORMAT_TEX_UV, app.water_material(water), false)
		add(POINTS, app.water_material(water, true), false)
	await app.get_tree().process_frame
	# Particles, beams, tracks and marks on the ground
	var none := PackedFloat32Array()
	none.resize(16)
	var sprites := []
	for s: Array in [[1, false], [10, false], [4, false], [9, false], [2, true], [3, true]]:
		sprites.append({texture = "", blend = s[0], flat = s[1], buffer = none})
	var lines := []
	for blend in range(1, 9):
		lines.append({texture = "", blend = blend, mesh = triangle(LINES)})
	app.effects.show_effects({sprites = sprites, lines = lines, layers = {}})
	app.effects.show_effects({sprites = [], lines = [], layers = {}})
	await app.get_tree().process_frame
	# Units and buildings, the most common first, and only so many at once that the engine can go on reading its files
	var at_once := clampi(int(app.options.get("cores", OS.get_processor_count())) / 3, 1, 8)
	for i in range(0, LOOKS.size(), at_once):
		var looks := LOOKS.slice(i, i + at_once)
		var found := looks.map(func(look: Array) -> Material: return app.unit_material(surface(look), look[0] & Mesh.ARRAY_FORMAT_TEX_UV2 != 0, look[3] == 1, look[4]))
		for m: ShaderMaterial in found:
			m.shader.get_rid() # starts the first part of the work; the picture would wait for it
		await app.get_tree().process_frame
		for k in looks.size():
			add(looks[k][0], found[k], looks[k][3] == 0 and looks[k][4] < 2)
		await app.get_tree().process_frame
	print("APP %d shaders ready after %d ms" % [app.shaders.size(), Time.get_ticks_msec() - began])
