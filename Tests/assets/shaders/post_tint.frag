#version 330 core

//PostOffTest's Frame-stage pass: a red tint over the whole frame (UI included),
//blended in by uIntensity. At 0 it leaves the image as it is.
out vec4 oColor;
in vec2 vTexCoords;

uniform sampler2D uTextures[16];
uniform float uIntensity;

void main()
{
	vec4 color = texture(uTextures[0], vTexCoords);
	vec3 tinted = color.rgb * vec3(1.0, 0.45, 0.45);
	oColor = vec4(mix(color.rgb, tinted, uIntensity), color.a);
}
