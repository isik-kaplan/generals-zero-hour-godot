extends Node3D
# Snow or rain, as the map sets it, in a box around the camera. The graphics card works out where every flake is, so a picture costs the
# processor two numbers. In the box the flakes stand on a grid, in 8 x 8 parts, and what the camera does not see is left out.
const PARTS := 8
const LOOK := """shader_type spatial;
render_mode unshaded, shadows_disabled, cull_disabled, skip_vertex_transform, depth_draw_never;
uniform sampler2D albedo : filter_linear_mipmap, repeat_disable;
uniform float time;
uniform float box;
uniform float spacing;
uniform float velocity;
uniform vec3 sway; // how far, and how fast in x and z
uniform vec3 size; // width at distance 1 in heights of the picture, least and most pixels
void vertex() {
	vec2 grid = round(vec2(MODEL_MATRIX[3].x, -MODEL_MATRIX[3].z) / spacing) + VERTEX.xz;
	uvec2 g = uvec2(ivec2(grid) + 65536) & uvec2(63u);
	uint n = g.x + g.y * 64u;
	n = (n ^ 61u) ^ (n >> 16u); n *= 9u; n ^= n >> 4u; n *= 0x27d4eb2du; n ^= n >> 15u;
	float middle = MODEL_MATRIX[3].y;
	float height = middle + box * 0.5 - mod(time * velocity + mod(middle, box) + float(n & 65535u) / 65536.0 * box, box);
	vec2 flat_at = grid * spacing + sway.x * sin(height * sway.yz + grid);
	vec3 at = (VIEW_MATRIX * vec4(flat_at.x, height, -flat_at.y, 1.0)).xyz;
	float pixels = clamp(VIEWPORT_SIZE.y * size.x / max(length(at), 0.001), size.y, size.z);
	vec2 corner = vec2(float(int(VERTEX.y) & 1), float(int(VERTEX.y) >> 1));
	UV = vec2(corner.x, 1.0 - corner.y);
	VERTEX = at + vec3((corner - 0.5) * pixels * 2.0 * -at.z / (VIEWPORT_SIZE.y * abs(PROJECTION_MATRIX[1][1])), 0.0);
	NORMAL = vec3(0.0, 0.0, 1.0);
}
void fragment() {
	vec4 c = texture(albedo, UV);
	ALBEDO = c.rgb;
	ALPHA = c.a;
}
"""
var look := ShaderMaterial.new()
var spacing := 1.0

func begin(s: Dictionary, picture: Texture2D) -> void:
	end()
	if picture == null:
		return
	if look.shader == null:
		look.shader = Shader.new()
		look.shader.code = LOOK
		look.render_priority = 10 # over everything, like the original
	spacing = s.spacing
	look.set_shader_parameter("albedo", picture)
	for k in ["box", "spacing", "velocity", "sway", "size"]:
		look.set_shader_parameter(k, s[k])
	var half := floori(s.box / spacing * 0.5) # flakes from the camera to the side of the box
	var row := ceili(half * 2.0 / PARTS)
	var points := PackedVector3Array()
	var order := PackedInt32Array()
	for y in row:
		for x in row:
			for i in [0, 1, 2, 2, 1, 3]:
				order.append(points.size() + i)
			for corner in 4:
				points.append(Vector3(x, corner, y))
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = points
	arrays[Mesh.ARRAY_INDEX] = order
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.surface_set_material(0, look)
	var beyond: float = s.sway.x + 2.0
	var wide := row * spacing
	for y in PARTS:
		for x in PARTS:
			var node := MeshInstance3D.new()
			node.mesh = mesh
			node.position = Vector3(x * row - half, 0, half - y * row) * Vector3(spacing, 0, spacing)
			node.custom_aabb = AABB(Vector3(-beyond, -s.box / 2 - beyond, -wide - beyond), Vector3(wide + beyond * 2, s.box + beyond * 2, wide + beyond * 2))
			node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			add_child(node)

func end() -> void:
	visible = false
	for c in get_children():
		c.queue_free()

# time: less than 0 while a script has switched the weather off
func fall(time: float, eye: Vector3) -> void:
	visible = time >= 0.0
	if visible:
		position = Vector3(floorf(eye.x / spacing) * spacing, eye.y, ceilf(eye.z / spacing) * spacing)
		look.set_shader_parameter("time", time)
