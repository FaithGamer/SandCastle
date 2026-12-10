#version 330 core

//PostOffTest's Scene-stage pass: greyscale, blended in by uIntensity. At 0 it leaves
//the image as it is, so the renderer skips it there (Renderer2D::AddPostProcessMaterial).
out vec4 oColor;
in vec2 vTexCoords;

uniform sampler2D uTextures[16];
uniform float uIntensity;

void main()
{
	vec4 color = texture(uTextures[0], vTexCoords);
	float grey = dot(color.rgb, vec3(0.299, 0.587, 0.114));
	oColor = vec4(mix(color.rgb, vec3(grey), uIntensity), color.a);
}
