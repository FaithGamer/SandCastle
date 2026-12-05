#version 330 core

// Item #53 (SimTextureTest.h): draws a compute texture (the heat grid) bound with
// Material::SetTexture: green = heat, over the world rect uSimRect; black outside it.
out vec4 oColor;

in vec2 vWorld;

uniform sampler2D uHeat;  // a compute texture (Material::SetTexture)
uniform vec4 uSimRect;    // (left, bottom, 1 / width, 1 / height) of the world rect it covers

void main()
{
    vec2 uv = (vWorld - uSimRect.xy) * uSimRect.zw;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0)
    {
        oColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    float heat = texture(uHeat, uv).r;
    oColor = vec4(0.0, clamp(heat, 0.0, 1.0), 0.0, 1.0);
}
