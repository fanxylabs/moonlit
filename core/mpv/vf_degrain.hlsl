// Shaders of vf_degrain.c, compiled by vf_fruc_shaders.py.

cbuffer c : register(b0) {
    float2 frame;       // of the brightness at half size, the unit of all motion
    float level;        // of the small pictures: 0 is half the size, 1 a quarter ...
    float first;        // there is no coarser level
    float num;          // pictures before and after
    float strong;
    float unit;         // from the values of the film to those of P010
    float pad;
};
SamplerState smp : register(s0);

#ifdef SHADER_HALF
Texture2D<float> src : register(t0); RWTexture2D<float> dst : register(u0);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint w, h; dst.GetDimensions(w, h); dst[id.xy] = src.SampleLevel(smp, (id.xy + 0.5) / float2(w, h), 0); }
#endif

#ifdef SHADER_SEARCH
// Where a block of 4x4 pixels comes from in the other picture. Looks at 8x8 pixels, which
// makes it steady in spite of the grain. Prefers what the larger block around it found:
// in a flat place it would otherwise follow the grain instead of the picture.
Texture2D<float> A : register(t0), B : register(t1); Texture2D<float2> P : register(t2);
RWTexture2D<float2> dst : register(u0);
static float a[64]; static float2 mid, size;
float cost(float2 v, float2 guess, uint step) {
  float s = 0;
  [loop] for (uint i = 0; i < 64; i += step) {
    uint k = step == 2 ? i + (i / 8 & 1) : i;   // every second one, like a chessboard
    s += abs(a[k] - B.SampleLevel(smp, (mid + float2(k % 8, k / 8) - 3.5 + v) / size, level)); }
  return s * step / 64 + 0.0008 * min(length(v - guess), 4); }
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint w, h, n; A.GetDimensions(level, w, h, n); size = float2(w, h); mid = id.xy * 4.0 + 2;
  for (uint i = 0; i < 64; i++) a[i] = A.Load(int3(clamp(int2(mid) - 4 + int2(i % 8, i / 8), 0, int2(size) - 1), level));
  float2 best = 0, guess = 0; float low = cost(0, 0, 1);
  if (first > 0) {
    [loop] for (int y = -5; y <= 5; y++) [loop] for (int x = -5; x <= 5; x++) { float e = cost(float2(x, y), 0, 1); if (e < low) low = e, best = float2(x, y); }
  } else {
    uint pw, ph; P.GetDimensions(pw, ph); int2 top = int2(pw, ph) - 1, at = id.xy / 2, side = int2(id.xy & 1) * 2 - 1;
    guess = P[min(at, top)] * 2; low = cost(0, guess, 1);
    int2 near[5] = {int2(0, 0), int2(side.x, 0), int2(0, side.y), side, -side};
    [loop] for (int k = 0; k < 5; k++) { float2 v = P[clamp(at + near[k], 0, top)] * 2; float e = cost(v, guess, 1); if (e < low) low = e, best = v; }
    float2 from = best;
    [loop] for (int y = -1; y <= 1; y++) [loop] for (int x = -1; x <= 1; x++) { float2 v = from + float2(x, y); float e = cost(v, guess, 1); if (e < low) low = e, best = v; }
  }
  if (level == 0) {
    low = cost(best, guess, 2);
    [loop] for (float d = 0.5; d > 0.1; d /= 2) { float2 from = best;
      [loop] for (int y = -1; y <= 1; y++) [loop] for (int x = -1; x <= 1; x++) { float2 v = from + float2(x, y) * d; float e = cost(v, guess, 2); if (e < low) low = e, best = v; } }
  }
  dst[id.xy] = best; }
#endif

#ifdef SHADER_TRUST
// How much of each other picture may go into this one. Grain is as often brighter as
// darker, so a difference that stays in the average of a small area is a real one.
Texture2D<float> A : register(t0), B[4] : register(t1); Texture2D<float2> V[4] : register(t5);
RWTexture2D<unorm float4> dst : register(u0);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  float a[25]; float4 res = 0; float2 p = id.xy + 0.5;
  float all = strong > 0 ? 0.020 : 0.012, lean = strong > 0 ? 0.006 : 0.004;
  for (int k = 0; k < 25; k++) a[k] = A.SampleLevel(smp, (p + float2(k % 5, k / 5) - 2) / frame, 0);
  [unroll] for (int i = 0; i < 4; i++) if (i < num) {
    float2 v = V[i][id.xy / 4]; float d = 0, s = 0;
    for (int k = 0; k < 25; k++) { float x = a[k] - B[i].SampleLevel(smp, (p + float2(k % 5, k / 5) - 2 + v) / frame, 0); d += abs(x); s += x; }
    res[i] = saturate(2 - d / 25 / all) * saturate(2 - abs(s) / 25 / lean); }
  dst[id.xy] = res; }
#endif

#ifdef SHADER_JOIN
Texture2D<TYPE> A : register(t0), B[4] : register(t1); Texture2D<float2> V[4] : register(t5); Texture2D<float4> W : register(t9);
RWTexture2D<unorm TYPE> dst : register(u0);
float most(float x) { return x; } float most(float2 x) { return max(x.x, x.y); }
TYPE cubic(Texture2D<TYPE> t, float2 p, float2 size) {
  float2 b = floor(p - 0.5) + 0.5, f = p - b;
  float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  float2 w = w1 + w2, m = (b + w2 / w) / size, l = (b - 1) / size, r = (b + 2) / size;
  return (t.SampleLevel(smp, float2(m.x, l.y), 0) * w0.y + t.SampleLevel(smp, float2(m.x, r.y), 0) * w3.y + t.SampleLevel(smp, m, 0) * w.y) * w.x
       + t.SampleLevel(smp, float2(l.x, m.y), 0) * w0.x * w.y + t.SampleLevel(smp, float2(r.x, m.y), 0) * w3.x * w.y
       + t.SampleLevel(smp, m, 0) * (1 - (w0.y + w3.y + w.y) * w.x - (w0.x + w3.x) * w.y); }
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint w, h; A.GetDimensions(w, h); float2 size = float2(w, h), p = id.xy + 0.5; float s = PLANE ? 1 : 2;
  float4 trust = W.SampleLevel(smp, p / s / frame, 0); TYPE own = A[id.xy], sum = own; float all = 1;
  float limit = strong > 0 ? 0.10 : 0.06;
  [unroll] for (int i = 0; i < 4; i++) if (i < num && trust[i] > 0) {
    TYPE b = cubic(B[i], p + V[i][id.xy / (4 * s)] * s, size), d = abs(b - own);
    float t = trust[i] * saturate(2 - most(d) / limit); sum += b * t; all += t; }
  dst[id.xy] = sum / all * unit; }
#endif
