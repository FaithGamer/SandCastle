#version 330 core

// SmallFixesTest: the quad's colour comes only from a float array uniform (Material::SetFloatArray),
// times slot 0 of the batch (the renderer's white texture). Green when both work; black when either fails.

out vec4 oColor;

in vec4 vColor;
in vec2 vTexCoords;
in float vTexIndex;

uniform sampler2D uTextures[16];
uniform float uRgb[3];

void main()
{
    oColor = vec4(uRgb[0], uRgb[1], uRgb[2], 1.0) * texture(uTextures[0], vec2(0.5, 0.5));
}
