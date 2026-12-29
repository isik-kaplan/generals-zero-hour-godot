extends SubViewportContainer
# The world is drawn here with colours as they are stored in the textures, like the original, so light, blending and fog of
# war give the same numbers. The picture must then reach the screen without the usual conversion for linear light: an HDR
# viewport keeps the values as they are, and the shader below copies them.
var view := SubViewport.new()
var look := ShaderMaterial.new()
var plain := Shader.new()
var blurred := Shader.new()
var blur_scene := -1

# As the original, which drew the picture up to 31 times over itself, each time a little larger. blur: 0 to 60.
const BLUR := """	vec2 at = (UV - 0.5) * sqrt(1.0 - 0.9 * float(blur) / 60.0);
	vec3 c = clamp(textureLod(TEXTURE, at + 0.5, 0.0).rgb, 0.0, 1.0);
	int times = min(blur, 30);
	float part = adds ? float(9 + (blur - times) / 5 + (blur == 60 ? 60 : 0)) / 255.0 : 21.0 / 255.0;
	for (int i = 0; i < times; i++) {
		at *= adds ? 0.98 : 0.99;
		vec3 next = clamp(textureLod(TEXTURE, at + 0.5, 0.0).rgb, 0.0, 1.0);
		c = adds ? min(c + next * part, vec3(1.0)) : mix(c, next, part);
	}
"""

# The world stands still while it is blurred, so it is drawn only once for each place: the blur costs less than the game does without it.
func show_blur(amount: int, adds: bool, scene: int) -> void:
	var on := amount > 0
	view.render_target_update_mode = SubViewport.UPDATE_DISABLED if on and scene == blur_scene else SubViewport.UPDATE_WHEN_VISIBLE
	blur_scene = scene if on else -1
	if on or look.shader == blurred:
		look.shader = blurred if on else plain
		look.set_shader_parameter("blur", amount)
		look.set_shader_parameter("adds", adds)

func _init() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	stretch = true
	view.use_hdr_2d = true
	view.own_world_3d = true
	view.handle_input_locally = false
	view.gui_disable_input = true
	view.msaa_3d = Viewport.MSAA_2X
	view.anisotropic_filtering_level = Viewport.ANISOTROPY_8X
	view.render_target_update_mode = SubViewport.UPDATE_WHEN_VISIBLE
	add_child(view)
	# What scripts do to the picture, as the original: black and white, and the fades of the camera.
	var code := """shader_type canvas_item;
render_mode blend_disabled;
uniform float gray = 0.0;
uniform vec3 gray_tint = vec3(1.0);
uniform int fade = 0; // 1 add, 2 subtract, 3 saturate, 4 multiply
uniform float fade_strength = 0.0;
uniform int blur = 0;
uniform bool adds = false;
void fragment() {
%s	c = mix(c, dot(c, vec3(0.3, 0.59, 0.11)) * gray_tint, gray);
	if (fade == 1) c += fade_strength;
	else if (fade == 2) c -= fade_strength;
	else if (fade == 3) c *= 4.0 * fade_strength * fade_strength; // drawn twice with twice the product
	else if (fade == 4) c *= fade_strength;
	COLOR = vec4(clamp(c, 0.0, 1.0), 1.0);
}
"""
	plain.code = code % "	vec3 c = clamp(texture(TEXTURE, UV).rgb, 0.0, 1.0);\n"
	blurred.code = code % BLUR
	look.shader = plain
	material = look
