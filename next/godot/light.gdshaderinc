// Light and fog of war as in the original: worked out for the points of a mesh, limited to full brightness, on colours as
// stored in the textures (see view.gd). LIGHT_SET must be defined before: 0 for the ground, 1 for objects.
global uniform sampler2D fog : filter_linear, repeat_disable;
global uniform vec4 fog_area; // 1 / size of the fog's picture, how far it goes beyond the map
global uniform sampler2D lights : filter_nearest, repeat_disable; // a row for each set: ambient, then colour and direction of each lamp, what a shadow leaves
global uniform sampler2D flashes : filter_nearest, repeat_disable; // place and inner radius, colour and outer radius of each explosion
global uniform int flash_count;
varying vec3 world_at;
varying float in_lamp; // 0 where the surface faces away from the first lamp, so its own shadow does not flicker there

float seen(vec3 at) {
	vec2 uv = (vec2(at.x, -at.z) + fog_area.z) * fog_area.xy;
	return texture(fog, uv).r; // its outermost squares are the land beyond the map: black, unless a script lights it
}
// added: on the ambient light and on every lamp (selection, damage). more: times the lamps, up to full brightness (infantry).
void shine(vec3 at, vec3 n, vec3 added, float more, out vec3 ambient, out vec3 direct) {
	ambient = texelFetch(lights, ivec2(0, LIGHT_SET), 0).rgb + added;
	direct = vec3(0.0);
	for (int i = 0; i < 3; i++) {
		vec3 color = texelFetch(lights, ivec2(1 + i * 2, LIGHT_SET), 0).rgb;
		if (more != 1.0) color = min(color * more, vec3(1.0));
		color += added;
		if (max(color.r, max(color.g, color.b)) < 0.05) continue; // the original leaves out lamps that are almost black, also after a dark tint (EMP)
		direct += color * clamp(-dot(n, texelFetch(lights, ivec2(2 + i * 2, LIGHT_SET), 0).xyz), 0.0, 1.0);
	}
	for (int i = 0; i < flash_count; i++) {
		vec4 from = texelFetch(flashes, ivec2(i, 0), 0), color = texelFetch(flashes, ivec2(i, 1), 0);
		vec3 toward = from.xyz - at;
		float far = length(toward);
		if (far < color.w) {
			vec3 c = color.rgb * clamp(1.0 - (far - from.w) / (color.w - from.w), 0.0, 1.0);
			ambient += c;
			direct += c * max(dot(n, toward / max(far, 0.001)), 0.0);
		}
	}
	ambient = clamp(ambient, 0.0, 1.0);
}
float facing_lamp(vec3 n) { return smoothstep(0.0, 0.1, -dot(n, texelFetch(lights, ivec2(2, LIGHT_SET), 0).xyz)); }
