extends RefCounted
# Builds the shader of a surface from the layers the original draws it with (ZhePass in zhe_api.h). Several layers become one.
const SET := ["UV", "CUSTOM0.xy", "CUSTOM0.zw"]
# mapping: from the mesh, or the direction of the surface or its reflection, seen from the camera or in the world
const MAPPING := ["", "facing", "mirrored", "vec2(n.x, -n.z)", "vec2(world_mirrored.x, -world_mirrored.z)"]
const GRADIENT := ["t", "t * lit%d", "vec4(t.rgb + lit%d.rgb, t.a * lit%d.a)", "t * lit%d", "t * lit%d", "vec4(t.rgb * lit%d.rgb * 2.0, t.a * lit%d.a)"]
const DETAIL_COLOR := ["c.rgb", "s.rgb", "c.rgb * s.rgb", "c.rgb + s.rgb - c.rgb * s.rgb", "c.rgb + s.rgb", "s.rgb - c.rgb", "c.rgb - s.rgb", "mix(c.rgb, s.rgb, s.a)", "mix(c.rgb, s.rgb, c.a)",
	"c.rgb + s.rgb - 0.5", "(c.rgb + s.rgb - 0.5) * 2.0", "c.rgb * s.rgb * 2.0", "c.rgb + c.a * s.rgb"]
const DETAIL_ALPHA := ["c.a", "s.a", "c.a * s.a", "c.a + s.a - c.a * s.a"]
const SRC := ["vec3(0.0)", "c.rgb", "c.rgb * c.a", "c.rgb * (1.0 - c.a)"]
const DST := ["vec3(0.0)", "all", "all * c.rgb", "all * (1.0 - c.rgb)", "all * c.a", "all * (1.0 - c.a)"]
enum { ZERO, ONE, SRC_COLOR, ONE_MINUS_SRC_COLOR, SRC_ALPHA, ONE_MINUS_SRC_ALPHA } # of dst

enum { PLAIN, BUILDING, COVERED, GLOW } # ZheKind in zhe_api.h
# Buildings mark their part of the picture. Where such a mark lies in front of a unit, the unit's shape is drawn over it, once.
const MARK := "stencil_mode write, compare_always, 2;\n"
const SHAPE := """shader_type spatial;
render_mode unshaded, blend_mix, depth_draw_never, depth_test_inverted, %s;
stencil_mode read, write, compare_less, 1;
#include "res://parts.gdshaderinc"
void vertex() {
	tint = COLOR;
	vec3 at = VERTEX, n = NORMAL;
	place(INSTANCE_CUSTOM, skinned ? int(UV2.x + 0.5) : 0, at, n);
	VERTEX = at;
	NORMAL = n;
}
void fragment() {
	ALBEDO = tint.rgb;
	ALPHA = 0.5;
}
"""
const GLOWING := """shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, %s;
#include "res://parts.gdshaderinc"
void vertex() {
	tint = COLOR;
	vec3 at = VERTEX, n = NORMAL;
	place(INSTANCE_CUSTOM, skinned ? int(UV2.x + 0.5) : 0, at, n);
	VERTEX = mix(at, CAMERA_POSITION_WORLD, 0.0005); // just in front of the unit itself
	NORMAL = n;
}
void fragment() {
	ALBEDO = vec3(0.5, 0.2, 0.0) * (tint.a > 1.5 ? tint.a - 2.0 : tint.a); // 2 is added for infantry
	ALPHA = 1.0;
}
"""

static func code(s: Dictionary, fade: bool, kind := PLAIN) -> String:
	if kind >= COVERED:
		return (SHAPE if kind == COVERED else GLOWING) % ("cull_disabled" if s.two_sided else "cull_back")
	var passes: Array = s.passes
	var first: Dictionary = passes[0]
	var opaque: bool = first.dst == ZERO
	var modes := "cull_disabled" if s.two_sided else "cull_back"
	var lit := true
	var end := ""
	if opaque and not fade:
		modes += ", blend_mix, depth_draw_opaque"
	elif opaque:
		modes += ", blend_mix, depth_draw_always"
		end = "\tALPHA = tint.a;\n"
	elif first.dst == ONE:
		modes += ", blend_add, depth_draw_never"
		end = "\tALPHA = tint.a;\n"
		lit = false
	elif first.dst == SRC_COLOR:
		modes += ", blend_mul, depth_draw_never"
		lit = false
	elif first.dst == ONE_MINUS_SRC_COLOR: # one amount of cover for the three colours
		modes += ", blend_premul_alpha, depth_draw_never"
		end = "\tALPHA = dot(all, vec3(0.3333));\n"
		lit = false
	else:
		modes += ", blend_mix"
		end = "\tALPHA = %s * tint.a;\n" % ("cover" if first.dst == ONE_MINUS_SRC_ALPHA else "(1.0 - cover)")
	modes += ", ambient_light_disabled, specular_disabled" if lit else ", unshaded"
	var uniforms := ""
	var varyings := ""
	var points := ""
	var body := "\tvec4 t, s, c;\n\tvec3 all;\n\tfloat cover = 1.0;\n"
	for i in passes.size():
		var p: Dictionary = passes[i]
		uniforms += "uniform vec3 ambient%d;\nuniform vec3 diffuse%d;\nuniform vec3 emissive%d;\nuniform float opacity%d;\nuniform vec2 scale%d0;\nuniform vec2 scale%d1;\n" % [i, i, i, i, i, i]
		varyings += "varying vec4 lit%d;\nvarying vec4 at%d;\n" % [i, i]
		# Light on the points
		if p.lit:
			var ambient := "CUSTOM1.rgb" if p.ambient_from_mesh else "ambient%d" % i
			var diffuse := "CUSTOM1.rgb" if p.diffuse_from_mesh else "diffuse%d" % i
			if s.house == 1:
				ambient = "(tint.rgb == vec3(0.0) ? %s : tint.rgb)" % ambient
				diffuse = "(tint.rgb == vec3(0.0) ? %s : tint.rgb)" % diffuse
			points += "\tlit%d = clamp(vec4(emissive%d + %s * ambient_light + %s * direct_light, %s), 0.0, 1.0);\n" % [i, i, ambient, diffuse, "CUSTOM1.a" if p.diffuse_from_mesh else "opacity%d" % i]
		else:
			points += "\tlit%d = %s;\n" % [i, "CUSTOM1" if p.diffuse_from_mesh else "vec4(1.0)"]
		# Textures
		for k in 2:
			var stage: Dictionary = p.stages[k]
			var place: String = "%s * scale%d%d%s" % [SET[stage.uvs], i, k, " + slide" if stage.slides else ""] if stage.mapping == 0 else "%s * 0.5 + 0.5" % MAPPING[stage.mapping]
			points += "\tat%d.%s = %s;\n" % [i, ["xy", "zw"][k], place]
			if stage.texture:
				uniforms += "uniform sampler2D texture%d%d : filter_linear_mipmap_anisotropic, repeat_enable, hint_default_white;\n" % [i, k]
		var one: Dictionary = p.stages[0]
		body += "\tt = %s;\n" % ("texture(texture%d0, at%d.xy)" % [i, i] if one.texture else "vec4(1.0)")
		if one.texture.to_upper().begins_with("ZHCA"):
			body += "\tt = vec4(team_hue(t, tint.rgb), 1.0);\n"
		elif one.texture.to_upper().begins_with("ZHCD"):
			body += "\tt.rgb = team_palette(t.rgb, tint.rgb);\n"
		body += "\tc = clamp(%s, 0.0, 1.0);\n" % GRADIENT[p.gradient].replace("%d", str(i))
		if p.detail_color or p.detail_alpha:
			body += "\ts = texture(texture%d1, at%d.zw);\n\tc = clamp(vec4(%s, %s), 0.0, 1.0);\n" % [i, i, DETAIL_COLOR[p.detail_color], DETAIL_ALPHA[p.detail_alpha]]
		if i == 0:
			if p.alpha_test:
				body += "\tif (c.a < 0.3765) discard;\n"
			body += "\tcover = c.a;\n\tall = %s;\n" % ("c.rgb" if opaque or first.dst >= SRC_ALPHA or first.dst == SRC_COLOR else SRC[p.src])
		else:
			var over := "all = clamp(%s + %s, 0.0, 1.0);" % [SRC[p.src], DST[p.dst]]
			body += "\t%s%s\n" % ["if (c.a >= 0.3765) " if p.alpha_test else "", over]
	body += "\tall = mix(vec3(1.0), all, seen(world_at) * tint.a);\n" if first.dst == SRC_COLOR else "\tall *= seen(world_at);\n"
	return """shader_type spatial;
render_mode %s;
%s#define LIGHT_SET 1
#include "res://light.gdshaderinc"
#include "res://parts.gdshaderinc"
%s%svoid vertex() {
	tint = COLOR;
	float more = 1.0;
	if (tint.a > 1.5) {
		tint.a -= 2.0;
		more = infantry_light;
	}
	vec3 at = VERTEX, n = NORMAL, ambient_light, direct_light;
	place(INSTANCE_CUSTOM, skinned ? int(UV2.x + 0.5) : 0, at, n);
	shine(at, n, added_light(INSTANCE_CUSTOM), more, ambient_light, direct_light);
	vec2 slide = slide_of(INSTANCE_CUSTOM);
	vec2 facing = (mat3(VIEW_MATRIX) * n).xy;
	vec3 world_mirrored = reflect(normalize(at - CAMERA_POSITION_WORLD), n);
	vec2 mirrored = (mat3(VIEW_MATRIX) * world_mirrored).xy;
	world_at = at;
	in_lamp = facing_lamp(n);
	VERTEX = at;
	NORMAL = n;
%s}
void fragment() {
%s	ALBEDO = all;
%s}
%s""" % [modes, MARK if kind == BUILDING and opaque else "", uniforms, varyings, points, body, end, "#include \"res://lit.gdshaderinc\"\n" if lit else ""]

static func fill(m: ShaderMaterial, s: Dictionary, texture: Callable) -> void:
	for i: int in s.passes.size():
		var p: Dictionary = s.passes[i]
		for k in ["ambient", "diffuse", "emissive", "opacity"]:
			m.set_shader_parameter(k + str(i), p[k])
		for k in 2:
			var stage: Dictionary = p.stages[k]
			m.set_shader_parameter("scale%d%d" % [i, k], stage.scale)
			if stage.texture and texture.call(stage.texture):
				m.set_shader_parameter("texture%d%d" % [i, k], texture.call(stage.texture))
