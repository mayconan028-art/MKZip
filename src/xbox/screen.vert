#version 450
// Fullscreen quad for the software UI: position in clip space (-1..1) and
// the texture coordinate of the 1280x720 canvas (location 2 is TEXCOORD0).
layout(location = 0) in vec2 a_position;
layout(location = 2) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;

void main()
{
    gl_Position = vec4(a_position, 0.0, 1.0);
    v_uv = a_uv;
}
