#version 450

layout(location = 0) out vec2 outUv;

void main()
{
    vec2 pos = vec2((gl_VertexIndex == 2) ? 3.0 : -1.0,
                    (gl_VertexIndex == 1) ? 3.0 : -1.0);
    gl_Position = vec4(pos, 0.0, 1.0);
    // Flip Y: OpenGL FBOs are bottom-up, Vulkan NDC is top-down.
    outUv = vec2(pos.x * 0.5 + 0.5, 0.5 - pos.y * 0.5);
}
