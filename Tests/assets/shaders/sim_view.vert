#version 330 core

// Item #53 (SimTextureTest.h): a quad shader that passes the world position on, so the
// fragment shader can look the heat grid up over its world rect.
layout(location = 0) in vec3 iVertexPos;
layout(location = 1) in vec2 iUv;
layout(location = 2) in vec4 iColor;
layout(location = 3) in float iTexIndex;

out vec2 vWorld;

layout(std140) uniform scene
{
    mat4 uCamProjView;
    float uCamZoom;
    float uCamAspectRatio;
    vec2 uWinSize;
    vec2 uTargetSize;
    int uCropMask;
    float uReduction;
};

void main()
{
    vWorld = iVertexPos.xy;
    vec3 pos = iVertexPos.xyz * uReduction * uCamZoom;
    gl_Position = uCamProjView * vec4(pos, 1.0);
}
