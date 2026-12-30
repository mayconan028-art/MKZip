#version 450
// The canvas texture, point-sampled so each UI pixel lands on one screen
// pixel at 720p.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_screen;

void main()
{
    o_color = texture(u_screen, v_uv);
}
