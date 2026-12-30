// Matrices of this step and the previous one, 3 pixels each. phase says how far between them the picture is.
global uniform float phase;
// The two take turns, parts_turn says which one holds this step: giving the materials another texture in every picture would cost much more.
global uniform sampler2D parts_first : filter_nearest, repeat_disable;
global uniform sampler2D parts_second : filter_nearest, repeat_disable;
global uniform int parts_turn;
uniform sampler2D albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D mask : filter_linear_mipmap_anisotropic, repeat_enable;
uniform bool skinned = false;
varying vec4 tint;

// Gives the parts of the texture that are not solid the hue of the team, and keeps their brightness.
vec3 team_hue(vec4 c) {
	if (c.a > 0.99) return c.rgb;
	float high = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
	float team_high = max(tint.r, max(tint.g, tint.b)), team_low = min(tint.r, min(tint.g, tint.b));
	float strength = (high - low) / max(high, 0.001) * (team_high - team_low) / max(team_high, 0.001);
	return high * mix(vec3(1.0), (tint.rgb - team_low) / max(team_high - team_low, 0.001), strength);
}

vec4 part(int turn, int i) {
	ivec2 at = ivec2(i % 1536, i / 1536);
	return turn == 0 ? texelFetch(parts_first, at, 0) : texelFetch(parts_second, at, 0);
}

void vertex() {
	tint = vec4(pow(COLOR.rgb, vec3(2.2)), COLOR.a);
	int bone = skinned ? int(UV2.x + 0.5) : 0;
	int slide = int(INSTANCE_CUSTOM.z + 0.5); // of the texture: treads, conveyor belts
	UV += vec2(float(slide & 4095), float(slide >> 12)) / 4096.0;
	int now = (int(INSTANCE_CUSTOM.x + 0.5) + bone) * 3;
	vec4 a = part(parts_turn, now);
	vec4 b = part(parts_turn, now + 1);
	vec4 c = part(parts_turn, now + 2);
	if (INSTANCE_CUSTOM.y > -0.5) {
		int before = (int(INSTANCE_CUSTOM.y + 0.5) + bone) * 3;
		a = mix(part(1 - parts_turn, before), a, phase);
		b = mix(part(1 - parts_turn, before + 1), b, phase);
		c = mix(part(1 - parts_turn, before + 2), c, phase);
	}
	vec4 v = vec4(VERTEX, 1.0);
	VERTEX = vec3(dot(a, v), dot(b, v), dot(c, v));
#ifdef LIT
	world_at = VERTEX;
	int added = int(INSTANCE_CUSTOM.w + 0.5);
	extra_light = added == 0x808080 ? vec3(0.0) : vec3(float(added >> 16), float((added >> 8) & 255), float(added & 255)) / 63.75 - 2.0;
#endif
	NORMAL = normalize(vec3(dot(a.xyz, NORMAL), dot(b.xyz, NORMAL), dot(c.xyz, NORMAL)));
}
