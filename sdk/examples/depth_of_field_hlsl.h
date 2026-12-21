/* depth_of_field_hlsl.h -- (14 Dec, Prishe build plan 4.10) the depth-of-field pass's shader, shared by the mod
 * (depth_of_field.cpp) and d3d8on11's test (kit/d3d8on11/test/t8.c, scene dof_pass), so the test runs the shader the
 * game gets. ps_4_0 (docs/SDK.md "Shader passes"): t0 the scene, t1 its depth (0..1), b0 the constants:
 *   c[0] = { n, f, focus distance, range }   n, f: the camera's near and far ([0x104568FC]+0x2DC, +0x2E0: B10b.md 1)
 *   c[1] = { most blur in pixels, auto focus (1: the depth at the picture's centre), 0, 0 }
 * Distance from depth: d = n f / (f - z (f - n)) (B10b.md 1, derived from the game's projection matrix, not measured).
 * The blur: a pixel's circle is (|d - focus| / range, at most 1) x the most blur; 24 taps on a golden-angle spiral
 * inside it; each tap counts by how far its own circle reaches the pixel (saturate(its circle - its offset + 1)), so a
 * sharp near object does not smear over a blurred background. The tap pattern and the weighting are choices. */
static const char k_dof_hlsl[] =
  "Texture2D src : register(t0); Texture2D<float> dep : register(t1); SamplerState smp : register(s0);\n"
  "cbuffer C : register(b0) { float4 c[64]; };\n"
  "float dist(float z) { float n = c[0].x, f = c[0].y; return n * f / max(f - z * (f - n), 1e-6); }\n"
  "float coc(float d, float focus) { return saturate(abs(d - focus) / max(c[0].w, 1e-4)) * c[1].x; }\n"
  "float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
  "  uint w, h; dep.GetDimensions(w, h); float2 dim = float2(w, h); float2 px = 1.0 / dim;\n"
  "  float focus = c[0].z;\n"
  "  if (c[1].y > 0.5) focus = dist(dep.Load(int3(w / 2, h / 2, 0)));\n"
  "  int2 me = int2(min(uv * dim, dim - 1));\n"
  "  float r = coc(dist(dep.Load(int3(me, 0))), focus);\n"
  "  float4 acc = src.Sample(smp, uv); float ws = 1;\n"
  "  if (r >= 0.5) {\n"
  "    for (int i = 1; i <= 24; i++) {\n"
  "      float a = i * 2.39996323; float2 o = float2(cos(a), sin(a)) * sqrt(i / 24.0) * r;\n"
  "      int2 q = int2(clamp(uv * dim + o, 0, dim - 1));\n"
  "      float sr = coc(dist(dep.Load(int3(q, 0))), focus);\n"
  "      float wt = saturate(sr - length(o) + 1);\n"
  "      acc += src.Sample(smp, uv + o * px) * wt; ws += wt;\n"
  "    }\n"
  "  }\n"
  "  return float4(acc.rgb / ws, 1);\n"
  "}\n";
