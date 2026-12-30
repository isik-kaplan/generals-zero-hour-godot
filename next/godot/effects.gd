extends Node3D
# Particles, lines, roads, scorch marks and bridges, with colours as they are stored (see view.gd). The data comes from the engine after every step.
const BLEND := ["blend_mix", "blend_mix", "blend_mix", "blend_add", "blend_mul", "blend_mix", "blend_mix", "blend_add", "blend_mix", "blend_add", "blend_premul_alpha"]
const LAYERS := 96 # as ZHE_LAYERS in zhe_api.h
const SPRITE := """
global uniform float phase;
uniform sampler2D albedo : filter_linear_mipmap, repeat_disable;
uniform bool flat_on_ground = false;
varying vec4 tint;
void vertex() {
	tint = max(COLOR, vec4(0.0));
	vec3 at = mix(MODEL_MATRIX[0].xyz, MODEL_MATRIX[3].xyz, phase);
	float size = mix(MODEL_MATRIX[1].y, MODEL_MATRIX[1].x, phase);
	float s = sin(MODEL_MATRIX[1].z), c = cos(MODEL_MATRIX[1].z);
	vec2 q = vec2(VERTEX.x * c - VERTEX.y * s, VERTEX.x * s + VERTEX.y * c) * size;
	if (flat_on_ground) VERTEX = (VIEW_MATRIX * vec4(at + vec3(q.x, 0.0, -q.y), 1.0)).xyz;
	else VERTEX = (VIEW_MATRIX * vec4(at, 1.0)).xyz + vec3(q, 0.0);
	NORMAL = vec3(0.0, 0.0, 1.0);
}
"""
# Hot air: bends what is behind it, most in the middle, and tints it. The picture behind has no roads, marks, water or smoke yet, so only the
# difference that the bending makes is added; those stay as they are instead of vanishing.
const HAZE := """
uniform sampler2D behind : hint_screen_texture, filter_linear, repeat_disable;
varying vec2 place;
varying flat vec2 push;
float chance(uint n) { n = (n ^ 61u) ^ (n >> 16u); n *= 9u; n ^= n >> 4u; n *= 0x27d4eb2du; n ^= n >> 15u; return float(n & 65535u) / 65535.0; }
"""
const HAZE_LOOK := """void fragment() {
	float middle = max(1.0 - 2.0 * max(abs(place.x), abs(place.y)), 0.0);
	vec3 bent = texture(behind, SCREEN_UV + push * middle).rgb * vec3(1.0, 0.933, 0.867);
	ALBEDO = bent - texture(behind, SCREEN_UV).rgb;
	ALPHA = middle * tint.a;
"""
const LINE := """
uniform sampler2D albedo : filter_linear_mipmap, repeat_enable, hint_default_white;
varying vec4 tint;
void vertex() {
	tint = max(COLOR, vec4(0.0));
	vec3 at = (VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 along = mat3(VIEW_MATRIX) * CUSTOM0.xyz;
	vec3 side = cross(along, at);
	VERTEX = at + side / max(length(side), 0.0001) * CUSTOM0.w;
	NORMAL = vec3(0.0, 0.0, 1.0);
}
"""
var game: ZeroHour
var shaders := {} # by their text; compiling one takes long
var texture: Callable
var ground_material := Callable() # the whole game has its own light
var sprites := {}   # kind -> MultiMeshInstance3D
var lines := {}     # kind -> MeshInstance3D
var materials := {}
var ground := [Node3D.new(), Node3D.new(), Node3D.new()]
var versions := [-1, -1, -1]
var quad := QuadMesh.new()
var particles := 0
var layers := Texture2DArray.new() # the textures of the sorted particles, filled as they come up

func _ready() -> void:
	var empty: Array[Image] = []
	empty.resize(LAYERS)
	empty.fill(Image.create(256, 256, true, Image.FORMAT_RGBA8))
	layers.create_from_images(empty)
	for g in ground:
		add_child(g)

func material(kind: String, code: String, file: String, blend: int) -> ShaderMaterial:
	if materials.has(kind):
		return materials[kind]
	if blend == 9:
		code = HAZE + SPRITE.replace("void vertex() {\n", """void vertex() {
	place = VERTEX.xy;
	uint moment = uint(TIME * 30.0) * 64u + uint(INSTANCE_ID);
	push = vec2(chance(moment), chance(moment + 77777u)) * 0.12 - 0.06;
""").replace("	NORMAL = vec3(0.0, 0.0, 1.0);\n", """	push *= size * 0.5 * abs(vec2(PROJECTION_MATRIX[0][0], PROJECTION_MATRIX[1][1])) / max(-(VIEW_MATRIX * vec4(at, 1.0)).z, 1.0);
	NORMAL = vec3(0.0, 0.0, 1.0);
""")
	var body := "void fragment() {\n\tvec4 c = texture(albedo, UV) * tint;\n\tALBEDO = c.rgb;\n\tALPHA = c.a;\n"
	if blend == 1:
		body += "\tALPHA = 1.0;\n\tif (c.a < 0.4) discard;\n"
	elif blend == 3 or blend == 4: # these ignore transparency in the original
		body = "void fragment() {\n\tALBEDO = (texture(albedo, UV) * tint).rgb;\n\tALPHA = 1.0;\n"
	elif blend == 5:
		body = "void fragment() {\n\tvec3 c = (texture(albedo, UV) * tint).rgb;\n\tALPHA = clamp(max(c.r, max(c.g, c.b)), 0.0, 1.0);\n\tALBEDO = c / max(ALPHA, 0.01);\n"
	elif blend == 10: # smoke and fire in one list from far to near: each covers what is behind it, or adds to it
		# It gets thinner just before it enters the ground or a unit: the original cuts it off there in a straight line.
		code = SPRITE.replace("uniform sampler2D albedo", "uniform sampler2DArray albedo").replace("void vertex() {\n", "uniform sampler2D depths : hint_depth_texture, filter_nearest, repeat_disable;\nvarying flat vec2 which;\nvarying flat float reach;\nvoid vertex() {\n\twhich = MODEL_MATRIX[2].xy;\n\treach = clamp(mix(MODEL_MATRIX[1].y, MODEL_MATRIX[1].x, phase) * 0.1, 0.01, 4.0);\n")
		body = "void fragment() {\n\tvec4 c = texture(albedo, vec3(UV, floor(which.x + 0.5))) * tint;\n\tvec4 back = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, texture(depths, SCREEN_UV).r, 1.0);\n\tfloat soft = clamp((VERTEX.z - back.z / back.w) / reach, 0.0, 1.0);\n\tbool adds = which.y > 0.5;\n\tALBEDO = (adds ? c.rgb : c.rgb * c.a) * soft;\n\tALPHA = adds ? 0.0 : c.a * soft;\n"
	elif blend == 9:
		body = HAZE_LOOK
	elif blend == 6 or blend == 7: # a picture on the ground, with nothing beside it
		body = "void fragment() {\n\tif (UV.x < 0.0 || UV.y < 0.0 || UV.x > 1.0 || UV.y > 1.0) discard;\n\tvec4 c = texture(albedo, UV) * tint;\n\tALBEDO = c.rgb;\n\tALPHA = %s;\n" % ("c.a" if blend == 6 else "1.0")
		code = code.replace("repeat_enable", "repeat_disable")
	var text: String = "shader_type spatial;\nrender_mode unshaded, shadows_disabled, cull_disabled, skip_vertex_transform, depth_draw_never, %s;\n%s%s}\n" % [BLEND[blend], code, body]
	if not shaders.has(text):
		shaders[text] = Shader.new()
		shaders[text].code = text
	var shader: Shader = shaders[text]
	var m := ShaderMaterial.new()
	m.shader = shader
	# Pictures on the ground, then smoke trails, then all sorted particles, then beams of light, hot air last.
	if blend == 10:
		m.render_priority = 2
	elif blend == 9:
		m.render_priority = 4
	elif blend == 8:
		m.render_priority = -15
	elif blend >= 6:
		m.render_priority = -10
	elif code == LINE:
		m.render_priority = 3 if blend == 3 or blend == 5 else 1
	var t: Texture = layers if blend == 10 else texture.call(file)
	if t:
		m.set_shader_parameter("albedo", t)
	materials[kind] = m
	return m

func show_step() -> void:
	show_effects(game.effects())
	for kind in 3:
		var v: int = game.ground_version(kind)
		if v != versions[kind]:
			versions[kind] = v
			show_ground_kind(kind, game.ground(kind))

func show_effects(e: Dictionary) -> void:
	particles = 0
	for i: int in e.layers:
		layers.update_layer(e.layers[i], i)
	for n in sprites.values():
		n.visible = false
	for s in e.sprites:
		var kind := "%s|%d|%s" % [s.texture, s.blend, s.flat]
		if not sprites.has(kind):
			sprites[kind] = add_sprites(kind, s)
		var node: MultiMeshInstance3D = sprites[kind]
		var count: int = s.buffer.size() / 16
		particles += count
		if node.multimesh.instance_count < count:
			node.multimesh.instance_count = nearest_po2(count) # the number changes all the time: not a new buffer for each
		var buffer: PackedFloat32Array = s.buffer
		buffer.resize(node.multimesh.instance_count * 16)
		node.multimesh.buffer = buffer
		node.multimesh.visible_instance_count = count
		node.visible = true
	for n in lines.values():
		n.visible = false
	for l in e.lines:
		var kind := "line|%s|%d" % [l.texture, l.blend]
		if not lines.has(kind):
			var node := MeshInstance3D.new()
			node.material_override = material(kind, LINE, l.texture, l.blend)
			node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			node.extra_cull_margin = 100
			add_child(node)
			lines[kind] = node
		lines[kind].mesh = l.mesh
		lines[kind].visible = true

func add_sprites(kind: String, s: Dictionary) -> MultiMeshInstance3D:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_colors = true
	mm.mesh = quad
	mm.custom_aabb = AABB(Vector3(-1000, -1000, -10000), Vector3(12000, 3000, 12000))
	var node := MultiMeshInstance3D.new()
	node.multimesh = mm
	node.material_override = material(kind, SPRITE, s.texture, s.blend)
	node.material_override.set_shader_parameter("flat_on_ground", s.flat)
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(node)
	return node

func drawn_with(blend: int) -> bool: # for tests
	return sprites.keys().any(func(k: String) -> bool: return k.get_slice("|", 1) == str(blend) and sprites[k].visible)

func forget() -> void:
	for all: Dictionary in [sprites, lines]:
		for kind in all:
			all[kind].queue_free()
		all.clear()
	for g in ground:
		for c in g.get_children():
			c.queue_free()

func show_ground_kind(kind: int, parts: Array) -> void:
	for c in ground[kind].get_children():
		c.queue_free()
	for g: Dictionary in parts:
		var key := "ground|%d|%s" % [kind, g.texture]
		if not materials.has(key):
			materials[key] = ground_material.call(kind, g.texture) if ground_material.is_valid() else plain_ground(kind, g.texture)
		var node := MeshInstance3D.new()
		node.mesh = g.mesh
		node.material_override = materials[key]
		if kind < 2:
			node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		ground[kind].add_child(node)

func plain_ground(kind: int, file: String) -> Material:
	var m := StandardMaterial3D.new()
	m.albedo_texture = texture.call(file)
	m.roughness = 1.0
	m.metallic_specular = 0.0
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.texture_filter = BaseMaterial3D.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR if kind == 2 else BaseMaterial3D.TRANSPARENCY_ALPHA
	if kind < 2:
		m.render_priority = -20 + kind
	return m
