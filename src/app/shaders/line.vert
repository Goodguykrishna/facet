#version 440
layout(location = 0) in vec3 pos;
layout(std140, binding = 0) uniform buf { mat4 viewProj; vec4 color; };
void main() { gl_Position = viewProj * vec4(pos, 1.0); }
