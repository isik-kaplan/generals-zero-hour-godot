// Matrices of this step and the previous one, 3 pixels each. phase says how far between them the picture is.
global uniform float phase;
// The two take turns, parts_turn says which one holds this step: giving the materials another texture in every picture would cost much more.
global uniform sampler2D parts_first : filter_nearest, repeat_disable;
global uniform sampler2D parts_second : filter_nearest, repeat_disable;
global uniform int parts_turn;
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

vec4 part(int turn, int i) {
	ivec2 at = ivec2(i % 1536, i / 1536);
	return turn == 0 ? texelFetch(parts_first, at, 0) : texelFetch(parts_second, at, 0);
}

void place(vec4 custom, int bone, inout vec3 at, inout vec3 normal) {
	int now = (int(custom.x + 0.5) + bone) * 3;
	vec4 a = part(parts_turn, now);
	vec4 b = part(parts_turn, now + 1);
	vec4 c = part(parts_turn, now + 2);
	if (custom.y > -0.5) {
		int before = (int(custom.y + 0.5) + bone) * 3;
		a = mix(part(1 - parts_turn, before), a, phase);
		b = mix(part(1 - parts_turn, before + 1), b, phase);
		c = mix(part(1 - parts_turn, before + 2), c, phase);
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
