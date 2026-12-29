// The light is in the colour already. As the original: a shadow darkens the finished picture by the same amount everywhere.
void light() {
	DIFFUSE_LIGHT += mix(texelFetch(lights, ivec2(7, LIGHT_SET), 0).rgb, vec3(1.0), mix(1.0, ATTENUATION, in_lamp));
}
