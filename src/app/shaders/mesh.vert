#version 440
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 nrm;
layout(location = 2) in vec4 m0;  // per-instance model matrix columns
layout(location = 3) in vec4 m1;
layout(location = 4) in vec4 m2;
layout(location = 5) in vec4 m3;
layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(std140, binding = 0) uniform buf {
  mat4 viewProj;
  vec4 camPos;
  vec4 color;      // rgb + selected flag in w
  vec4 params;     // x: kind (0 metal, 1 gem, 2 clay), y: ior, z: dispersion, w: studio bg
};
void main() {
  mat4 model = mat4(m0, m1, m2, m3);
  vec4 w = model * vec4(pos, 1.0);
  vWorld = w.xyz;
  vNormal = mat3(model) * nrm;
  gl_Position = viewProj * w;
}
