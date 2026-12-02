#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D tex;
uniform float active;

vec4 filter(vec4 c) { return c; }

void main()
{
	vec4 input = texture(tex, uv);
	color = filter(input) * active;
}
