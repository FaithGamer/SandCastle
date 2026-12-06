#version 330 core

//Heat haze compositor (HeatHazeTest, Renderer2D::BindLayerBelow).
//uTextures[0]: the haze layer itself; its alpha is the haze's strength.
//uTextures[2]: the frame composited so far (every layer below), bound by BindLayerBelow.
out vec4 oColor;
in vec2 vTexCoords;

uniform sampler2D uTextures[16];
uniform float uTime;
//Bend, in screen pixels at full strength.
uniform float uStrength;

void main()
{
	float s = texture(uTextures[0], vTexCoords).a;
	if (s <= 0.0)
		discard;
	vec2 belowSize = vec2(textureSize(uTextures[2], 0));
	vec2 px = gl_FragCoord.xy;
	vec2 bend = vec2(sin(px.y * 0.045 - uTime * 7.0), cos(px.x * 0.03 - uTime * 5.0) * 0.5);
	vec3 below = texture(uTextures[2], (px + bend * uStrength * s) / belowSize).rgb;
	//Premultiplied: the bent image, in proportion to the haze's strength.
	oColor = vec4(below * s, s);
}
