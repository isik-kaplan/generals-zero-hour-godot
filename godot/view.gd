extends SubViewportContainer
# The world is drawn here with colours as they are stored in the textures, like the original, so light, blending and fog of
# war give the same numbers. The picture must then reach the screen without the usual conversion for linear light: an HDR
# viewport keeps the values as they are, and the shader below copies them.
var view := SubViewport.new()
var look := ShaderMaterial.new()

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
	var shader := Shader.new()
	# What scripts do to the picture, as the original: black and white, and the fades of the camera.
	shader.code = """shader_type canvas_item;
render_mode blend_disabled;
uniform float gray = 0.0;
uniform vec3 gray_tint = vec3(1.0);
uniform int fade = 0; // 1 add, 2 subtract, 3 saturate, 4 multiply
uniform float fade_strength = 0.0;
void fragment() {
	vec3 c = clamp(texture(TEXTURE, UV).rgb, 0.0, 1.0);
	c = mix(c, dot(c, vec3(0.3, 0.59, 0.11)) * gray_tint, gray);
	if (fade == 1) c += fade_strength;
	else if (fade == 2) c -= fade_strength;
	else if (fade == 3) c *= 4.0 * fade_strength * fade_strength; // drawn twice with twice the product
	else if (fade == 4) c *= fade_strength;
	COLOR = vec4(clamp(c, 0.0, 1.0), 1.0);
}
"""
	look.shader = shader
	material = look
