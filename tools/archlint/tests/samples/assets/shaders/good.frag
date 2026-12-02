#version 330 core
// A comment may say active, filter or input.
in vec2 uv;
out vec4 color;
uniform sampler2D tex;
uniform float live;

void main()
{
	vec4 c = texture(tex, uv);
	color = c * live;
}
