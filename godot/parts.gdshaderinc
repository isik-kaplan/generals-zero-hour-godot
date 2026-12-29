// Matrices of this step and the previous one, 3 pixels each. phase says how far between them the picture is.
global uniform float phase;
global uniform sampler2D parts_now : filter_nearest, repeat_disable;
global uniform sampler2D parts_before : filter_nearest, repeat_disable;
global uniform float infantry_light;
uniform bool skinned = false;
varying vec4 tint;

// Gives the parts of the texture that are not solid the hue of the team, and keeps their brightness.
vec3 team_hue(vec4 c, vec3 team) {
	if (c.a > 0.998 || team == vec3(0.0)) return c.rgb;
	float high = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b));
	float team_high = max(team.r, max(team.g, team.b)), team_low = min(team.r, min(team.g, team.b));
	float strength = (high - low) / max(high, 0.001) * (team_high - team_low) / max(team_high, 0.001);
	return high * mix(vec3(1.0), (team - team_low) / max(team_high - team_low, 0.001), strength);
}
vec3 team_palette(vec3 c, vec3 team) { return team == vec3(0.0) ? c : team * max(c.r, max(c.g, c.b)); }

ivec2 part_pixel(int i) { return ivec2(i % 1536, i / 1536); }

void place(vec4 custom, int bone, inout vec3 at, inout vec3 normal) {
	int now = (int(custom.x + 0.5) + bone) * 3;
	vec4 a = texelFetch(parts_now, part_pixel(now), 0);
	vec4 b = texelFetch(parts_now, part_pixel(now + 1), 0);
	vec4 c = texelFetch(parts_now, part_pixel(now + 2), 0);
	if (custom.y > -0.5) {
		int before = (int(custom.y + 0.5) + bone) * 3;
		a = mix(texelFetch(parts_before, part_pixel(before), 0), a, phase);
		b = mix(texelFetch(parts_before, part_pixel(before + 1), 0), b, phase);
		c = mix(texelFetch(parts_before, part_pixel(before + 2), 0), c, phase);
	}
	vec4 v = vec4(at, 1.0);
	at = vec3(dot(a, v), dot(b, v), dot(c, v));
	normal = normalize(vec3(dot(a.xyz, normal), dot(b.xyz, normal), dot(c.xyz, normal)));
}
vec2 slide_of(vec4 custom) { // of the texture: treads, conveyor belts
	int slide = int(custom.z + 0.5);
	return vec2(float(slide & 4095), float(slide >> 12)) / 4096.0;
}
vec3 added_light(vec4 custom) {
	int added = int(custom.w + 0.5);
	return added == 0x808080 ? vec3(0.0) : vec3(float(added >> 16), float((added >> 8) & 255), float(added & 255)) / 63.75 - 2.0;
}
