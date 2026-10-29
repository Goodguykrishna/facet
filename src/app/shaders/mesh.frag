#version 440
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
  mat4 viewProj;
  vec4 camPos;
  vec4 color;
  vec4 params;
};

// Procedural jewellery studio (Z up): soft grey dome, two big softboxes, a top strip, dark floor.
vec3 studio(vec3 d) {
  float up = d.z;
  vec3 c = mix(vec3(0.06), vec3(0.55), smoothstep(-0.4, 0.9, up));
  float az = atan(d.y, d.x);
  float box1 = smoothstep(0.30, 0.22, abs(az - 0.9)) * smoothstep(-0.1, 0.15, up) * smoothstep(0.85, 0.6, up);
  float box2 = smoothstep(0.30, 0.22, abs(az + 2.3)) * smoothstep(-0.1, 0.15, up) * smoothstep(0.85, 0.6, up);
  float strip = smoothstep(0.06, 0.02, abs(d.x)) * smoothstep(0.7, 0.95, up);
  float rim = smoothstep(0.25, 0.18, abs(az - 2.6)) * smoothstep(0.0, 0.25, up) * smoothstep(0.5, 0.3, up);
  return c + vec3(3.2) * box1 + vec3(2.4) * box2 + vec3(4.0) * strip + vec3(1.6) * rim;
}
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

void main() {
  vec3 N = normalize(vNormal);
  vec3 V = normalize(camPos.xyz - vWorld);
  if (dot(N, V) < 0.0) N = -N;
  float kind = params.x;
  vec3 col;
  if (kind < 0.5) {                       // polished metal
    vec3 F0 = color.rgb;
    float ndv = max(dot(N, V), 0.0);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - ndv, 5.0);
    vec3 R = reflect(-V, N);
    vec3 env = 0.7 * studio(R) + 0.3 * studio(normalize(R + N * 0.35));  // slight blur
    col = F * env;
  } else if (kind < 1.5) {                // faceted gem: reflection + dispersed refraction
    float ior = params.y, disp = params.z;
    float ndv = max(dot(N, V), 0.0);
    float f0 = pow((ior - 1.0) / (ior + 1.0), 2.0);
    float F = f0 + (1.0 - f0) * pow(1.0 - ndv, 5.0);
    vec3 R = reflect(-V, N);
    vec3 refl = studio(R);
    // fake internal bounce: refract in, mirror about facet, refract out per channel
    vec3 tr;
    for (int ch = 0; ch < 3; ch++) {
      float e = ior + (float(ch) - 1.0) * disp * 4.0;
      vec3 T = refract(-V, N, 1.0 / e);
      vec3 B = reflect(T, normalize(N * 0.35 + vec3(sin(dot(N, vec3(13.1, 7.7, 3.3))), cos(dot(N, vec3(5.3, 11.9, 2.1))), 0.6)));
      tr[ch] = studio(normalize(B))[ch];
    }
    vec3 body = color.rgb;
    col = F * refl + (1.0 - F) * tr * body * 1.15;
  } else if (kind > 2.5) {                // cutter tool: matte red so it reads as "not metal"
    float l = 0.35 + 0.65 * max(dot(N, normalize(vec3(0.4, -0.6, 0.8))), 0.0);
    col = vec3(0.78, 0.16, 0.14) * l;
  } else {                                // clay: form check
    float l = 0.25 + 0.75 * max(dot(N, normalize(vec3(0.4, -0.6, 0.8))), 0.0);
    col = vec3(0.72, 0.70, 0.66) * l + 0.08 * studio(reflect(-V, N));
  }
  if (color.w > 1.5) col = mix(col, vec3(0.25, 0.95, 1.0), 0.25 + 0.6 * pow(1.0 - max(dot(N, V), 0.0), 1.5));  // pointed at in Dynamic Commands: cyan
  else if (color.w > 0.5) col = mix(col, vec3(1.0, 0.63, 0.16), 0.55 * pow(1.0 - max(dot(N, V), 0.0), 1.6));  // Blender: selected objects edge orange  // selection: rim glow, keeps the material readable
  fragColor = vec4(aces(col * 1.1), 1.0);
}
