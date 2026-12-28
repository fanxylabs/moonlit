// Shaders of vf_fruc.c. They take seconds to compile, so vf_fruc_shaders.h has them ready:
// run vf_fruc_shaders.py after a change.

#ifdef SHADER_THUMB
// Average brightness of each cell, from 8x8 samples.
Texture2D<float> src : register(t0); RWTexture2D<float> dst : register(u0);
[numthreads(4, 4, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint w, h; src.GetDimensions(w, h); float2 cell = float2(w, h) / float2(64, 36); float sum = 0;
  for (uint y = 0; y < 8; y++) for (uint x = 0; x < 8; x++)
    sum += src[uint2((id.xy + (float2(x, y) + 0.5) / 8) * cell)];
  dst[id.xy] = sum / 64; }
#endif

cbuffer c : register(b0) {
    float2 frame, net, used;
    float scale, plane, kr, kb, low, range, crange, time, grid;
};
SamplerState smp : register(s0);

#ifdef SHADER_RGB
// Small RGB picture for the network, every value the average of what it covers. The border goes on
// into the rest of the area: a black edge there would look like something that stands still.
Texture2D<float> Y : register(t0); Texture2D<float2> C : register(t1);
RWTexture2D<float> dst : register(u0);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  float3 rgb; float2 p = min((id.xy + 0.5) / scale, frame - 0.5);
  int n = clamp(ceil(1 / scale), 1, 4); float y = 0; float2 c = 0;
  for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
    float2 q = (p + ((float2(i, j) + 0.5) / n - 0.5) / scale) / frame;
    y += Y.SampleLevel(smp, q, 0); c += C.SampleLevel(smp, q, 0); }
  y = (y / (n * n) - low) * range; c = (c / (n * n) - 128 / 255.0) * crange;
  rgb.r = y + 2 * (1 - kr) * c.y; rgb.b = y + 2 * (1 - kb) * c.x;
  rgb.g = (y - kr * rgb.r - kb * rgb.b) / (1 - kr - kb); rgb = saturate(rgb);
  for (int k = 0; k < 3; k++) dst[id.xy + uint2(0, k * net.y)] = rgb[k]; }
#endif

#ifdef SHADER_GREY
// The same in grey for the optical flow unit.
Texture2D<float> Y : register(t0); RWTexture2D<unorm float> dst : register(u0);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  float2 p = min((id.xy + 0.5) / scale, frame - 0.5);
  int n = clamp(ceil(0.5 / scale), 1, 4); float y = 0;
  for (int j = 0; j < n; j++) for (int i = 0; i < n; i++)
    y += Y.SampleLevel(smp, (p + ((float2(i, j) + 0.5) / n - 0.5) / scale) / frame, 0);
  dst[id.xy] = saturate((y / (n * n) - low) * range); }
#endif

#ifdef SHADER_MOTION
// Motion for the new picture from the vectors of the optical flow unit. These contradict
// each other where things move fast, so a picture made directly from them is torn. Coarse
// cells first choose the motion that explains a large area, then vote with their
// neighbours; small cells may only refine that. The last step joins everything softly.
// Settings found by comparing with real frames: 24 fps films, every second frame left out.
#define CELL 8        // a coarse cell has CELL x CELL vectors
#define CAP .15
#define AGREE .004
#define VOTE .02
#define FAR 48
#define STRAY .004
#define OTHER .001
#define SPAN 1.5
#define JOIN 100
#define SOFT 3
#define DISTANCE .002
#define WIDE 1
#define BEND 100
#define SAME 0.2       // motions closer than this count as one
// passes: 0 coarse pick, 1 2 coarse smoothing, 3 fine pick, 4 fine smoothing, 5 result
#define T time
Texture2D<float> A : register(t0), B : register(t1);
Texture2D<int2> F : register(t2), G : register(t3);
Texture2D<float4> M : register(t4);   // motion, cost, -
Texture2D<int2> P : register(t5), Q : register(t6);   // motion of the interval before, 0 if there is none
#if PASS == 5
RWTexture2D<float> dst : register(u0);
#else
RWTexture2D<float4> dst : register(u0);
#endif
static float2 size;
static int2 fine, coarse;
float2 fwd(float2 p) { return F[clamp(int2(p / grid), 0, fine - 1)] / 32.0; }
float2 bwd(float2 p) { return G[clamp(int2(p / grid), 0, fine - 1)] / 32.0; }
float diff(float2 p, float2 v, float mip) {
  float2 a = p - T * v, b = p + (1 - T) * v;
  // Nothing is known outside of the picture.
  if (any(a < 0) || any(b < 0) || any(a > size) || any(b > size)) return 0.03;
  return abs(A.SampleLevel(smp, a / size, mip) - B.SampleLevel(smp, b / size, mip)); }
float cost(float2 p, float2 v, float span, float mip) {
  float c = 0;
  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) c += min(diff(p + float2(x, y) * span, v, mip), CAP);
  return c / 25; }
float agree(float2 p, float2 v) {   // does the flow at one of the ends say the same?
  return min(min(length(fwd(p - T * v) - v), length(-bwd(p + (1 - T) * v) - v)), 16); }
static const float2 dir[8] = {float2(1,0), float2(-1,0), float2(0,1), float2(0,-1), float2(1,1), float2(-1,1), float2(1,-1), float2(-1,-1)};
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  fine = int2(net); coarse = (fine + CELL - 1) / CELL; size = net * grid;
  int2 i = id.xy;
#if PASS == 0
  if (any(i >= coarse)) return;
  float cell = grid * CELL; float2 p = (i + 0.5) * cell, v = 0; float mip = log2(cell) - 1;
  float best = cost(p, 0, cell * WIDE, mip) + AGREE * agree(p, 0);
  float far = 0;
  #define TRY(u) { float2 q = u; float c = cost(p, q, cell * WIDE, mip) + AGREE * agree(p, q) + far; if (c < best) { best = c; v = q; } }
  float2 f = fwd(p), b = -bwd(p);
  TRY(f) TRY(b) f = fwd(p - T * f); TRY(f) b = -bwd(p + (1 - T) * b); TRY(b)
  [loop] for (int r = 1; r <= 4; r++) [loop] for (int d = 0; d < 8; d++) {
    float2 o = p + dir[d] * r * r * cell; far = DISTANCE * r;
    TRY(fwd(o - T * v)) TRY(-bwd(o + (1 - T) * v)) }
  dst[i] = float4(v, best, 0);
#elif PASS == 1 || PASS == 2
  if (any(i >= coarse)) return;
  // Neighbours vote: each may offer its motion, far opinions cost something.
  float cell = grid * CELL; float2 p = (i + 0.5) * cell; float mip = log2(cell) - 1; float4 n[9]; int k = 0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) n[k++] = M[clamp(i + int2(x, y), 0, coarse - 1)];
  float best = 1e9; float2 v = 0;
  [loop] for (k = 0; k < 9; k++) {
    float s = 0; for (int j = 0; j < 9; j++) s += min(length(n[j].xy - n[k].xy), FAR);
    float c = cost(p, n[k].xy, cell * WIDE, mip) + AGREE * agree(p, n[k].xy) + VOTE * s / 9;
    if (c < best) { best = c; v = n[k].xy; } }
  dst[i] = float4(v, best, 0);
#elif PASS == 3
  if (any(i >= fine)) return;
  float2 p = (i + 0.5) * grid; int2 ci = i / CELL; float mip = log2(grid) - .5; float best = 1e9; float2 v = 0, m = 0; int k;
  float2 n[9]; k = 0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { n[k] = M[clamp(ci + int2(x, y), 0, coarse - 1)].xy; k++; }
  // Every motion has to be near to one of the coarse ones around.
  #define NEAR(q, d) { d = 1e9; for (int j = 0; j < 9; j++) d = min(d, length(n[j] - q)); }
  #define TRY(u, e) { float2 q = u; float dn; NEAR(q, dn) float c = cost(p, q, grid * SPAN, mip) + AGREE * agree(p, q) + STRAY * min(dn, 24) + e; if (c < best) { best = c; v = q; } }
  [loop] for (k = 0; k < 9; k++) {
    float2 u = n[k];
    if (k != 4 && length(u - n[4]) < SAME) continue;   // nothing new
    TRY(u, (k == 4 ? 0 : OTHER)) TRY(fwd(p - T * u), OTHER) TRY(-bwd(p + (1 - T) * u), OTHER) }
  dst[i] = float4(v, best, 0);
#elif PASS == 4
  if (any(i >= fine)) return;
  float4 n[25]; int k = 0;
  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) n[k++] = M[clamp(i + int2(x, y), 0, fine - 1)];
  float spread = 0; for (k = 0; k < 25; k++) spread = max(spread, length(n[k].xy - n[12].xy));
  if (spread < SAME) { dst[i] = n[12]; return; }
  // vector median, good matches count more
  float best = 1e9; float4 v = n[12];
  [loop] for (k = 0; k < 25; k++) { float s = 0; for (int j = 0; j < 25; j++) s += min(length(n[j].xy - n[k].xy), FAR) / (n[j].z + .01); if (s < best) { best = s; v = n[k]; } }
  dst[i] = v;
#else
  if (any(i >= fine)) return;
  float2 p = (i + 0.5) * grid; float2 v = 0; float w = 0; float4 m = M[i];
  [loop] for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
    float4 q = M[clamp(i + int2(x, y), 0, fine - 1)]; float g = exp(-(x * x + y * y) / SOFT) / (1 + dot(q.xy - m.xy, q.xy - m.xy) / JOIN);
    v += q.xy * g; w += g; }
  v /= w;
  // Movement gets faster and slower: a curve through three pictures instead of a line.
  float2 bend = 0; float bw = 0; uint pw, ph; P.GetDimensions(pw, ph);
  if (pw > 0) [loop] for (int y2 = -2; y2 <= 2; y2++) [loop] for (int x2 = -2; x2 <= 2; x2++) {
    float2 at = p - T * v + float2(x2, y2) * grid * 2; int2 c = clamp(int2(at / grid), 0, fine - 1);
    float2 v0 = -Q[c] / 32.0; float2 back = P[clamp(int2((at - v0) / grid), 0, fine - 1)] / 32.0; float2 a = v - v0;
    float ok = 1 / (1 + dot(back - v0, back - v0) / 4) / (1 + dot(fwd(at) - v, fwd(at) - v) / 4) * exp(-dot(a, a) / (BEND * (4 + dot(v, v))));
    bend += a * ok; bw += 1; }
  if (bw > 0) bend *= .5 * T * (1 - T) / bw;
  float r[5] = {-v.x * T + bend.x, -v.y * T + bend.y, v.x * (1 - T) + bend.x, v.y * (1 - T) + bend.y, 0};
  // Last: the hardest border around here, in pixels of the film. Only a jump between close
  // cells counts, not the even change of a zoom or turn.
  [loop] for (int j = 0; j < 49; j++) {
    int2 c = i + int2(j % 7 - 3, j / 7 - 3) * 2;
    float2 here = M[clamp(c, 0, fine - 1)].xy;
    r[4] = max(r[4], max(length(M[clamp(c + int2(2, 0), 0, fine - 1)].xy - here), length(M[clamp(c + int2(0, 2), 0, fine - 1)].xy - here)) / (grid * scale)); }
  [loop] for (int k = 0; k < 5; k++) dst[i + int2(0, k * fine.y)] = r[k] / (k < 4 ? grid : 1);
#endif
}
#endif

#ifdef SHADER_BEND
// The network assumes even movement between two pictures. With the interval before, it
// becomes a curve.
Texture2D<float> F : register(t0), L : register(t1); RWTexture2D<float> dst : register(u0);
float at(Texture2D<float> t, float2 q, int k) { q = clamp(q, 0.5, used - 0.5); return t.SampleLevel(smp, (q + float2(0, k * net.y)) / (net * float2(1, 5)), 0); }
// What a place adds is the same for all 25 pixels around it, so a group makes it once.
#define GROUP 16
#define SIDE (GROUP + 12)
groupshared float2 part[SIDE * SIDE];
[numthreads(GROUP, GROUP, 1)] void main(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint3 here : SV_GroupThreadID, uint index : SV_GroupIndex) {
  if (plane > 0) [loop] for (uint n = index; n < SIDE * SIDE; n += GROUP * GROUP) {
    float2 q = int2(group.xy * GROUP) + int2(n % SIDE, n / SIDE) - 6 + 0.5, fa = float2(at(F, q, 0), at(F, q, 1)), v = float2(at(F, q, 2), at(F, q, 3)) - fa;
    q += fa; q -= float2(at(L, q, 2), at(L, q, 3));
    float2 a = v - (float2(at(L, q, 2), at(L, q, 3)) - float2(at(L, q, 0), at(L, q, 1)));
    part[n] = a * exp(-dot(a, a) / (4 * (4 + dot(v, v)))) / 25; }
  GroupMemoryBarrierWithGroupSync();
  if (any(id.xy >= uint2(net))) return;
  float2 p = id.xy + 0.5, bend = 0; float r[5]; int k;
  for (k = 0; k < 5; k++) r[k] = at(F, p, k);
  if (plane > 0) for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) bend += part[(here.y + y * 3) * SIDE + here.x + x * 3];
  bend *= 0.5 * time * (1 - time) * 0.5;
  r[0] += bend.x; r[1] += bend.y; r[2] += bend.x; r[3] += bend.y;
  for (k = 0; k < 5; k++) dst[id.xy + uint2(0, k * net.y)] = r[k]; }
#endif

#if defined(SHADER_WARP) || defined(SHADER_GAIN)
// Both neighbours moved along the motion, at full size. The bicubic filter keeps
// fine detail that a linear one would soften.
#define FROM 2          // borders from here on, in pixels
#define DETAIL 0.5
#define TO 5            // fully handled as one
#define PART 16         // the strength of the detail is measured in squares of this size
#define ALIKE (4 / 255.0)
Texture2D<TYPE> A : register(t0), B : register(t1); Texture2D<float> F : register(t2);
Texture2D<float> LA : register(t3), LB : register(t4);   // brightness, for both planes
Texture2D<float> S : register(t5);   // strength of the fine detail
#ifdef SHADER_GAIN
RWTexture2D<float> dst : register(u0);
#else
RWTexture2D<unorm TYPE> dst : register(u0);
#endif
float net_at(float2 q, int k) { return F.SampleLevel(smp, (q + float2(0, k * net.y)) / (net * float2(1, 5)), 0); }
TYPE cubic(Texture2D<TYPE> t, float2 p, float2 size) {
  float2 c = floor(p - 0.5) + 0.5, f = p - c;
  float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f);
  float2 w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w = w1 + w2;
  float2 x[3] = {(c - 1) / size, (c + w2 / w) / size, (c + 2) / size}; float2 g[3] = {w0, w, w3};
  TYPE r = 0;
  for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++)
    r += t.SampleLevel(smp, float2(x[i].x, x[j].y), 0) * (g[i].x * g[j].y);
  return r; }
TYPE soft(Texture2D<TYPE> t, float2 p, float2 size, float far) {
  TYPE r = 0;
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++)
    r += t.SampleLevel(smp, (p + far * float2(i, j)) / size, 0) * ((2 - abs(i)) * (2 - abs(j)) / 16.0);
  return r; }
// Both sides moved to the same place. Shapes and fine detail are mixed on their own. Where the
// shapes are alike, both sides count by their distance in time, which leaves the least noise;
// elsewhere something is hidden in one of them, and the network knows in which.
struct Sides { TYPE shape, a, b; float m; };
Sides sides(float2 p, float2 fa, float2 fb, float2 size, float m) {
  Sides s; TYPE la = soft(A, p + fa, size, 1), lb = soft(B, p + fb, size, 1); float d = dot(la - lb, la - lb) / (ALIKE * ALIKE);
  s.m = lerp(m, 1 - time, exp(-d)); s.shape = lerp(lb, la, s.m);
  s.a = cubic(A, p + fa, size) - la; s.b = cubic(B, p + fb, size) - lb;
  return s; }
#endif

#ifdef SHADER_GAIN
// The two sides never fit exactly, and grain does not fit at all, so mixed detail is weaker
// than that of the film. This measures by how much.
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  float film = 0, both = 0;
  [loop] for (int i = 0; i < 16; i++) {
    float2 p = min(id.xy * PART + int2(i % 4, i / 4) * (PART / 4) + PART / 8 + 0.5, frame - 0.5), q = clamp(p * scale, 0.5, used - 0.5);
    float2 fa = float2(net_at(q, 0), net_at(q, 1)) / scale, fb = float2(net_at(q, 2), net_at(q, 3)) / scale;
    Sides s = sides(p, fa, fb, frame, grid > 0 ? 1 - time : saturate(net_at(q, 4)));
    float h = lerp(s.b, s.a, s.m); film += lerp(s.b * s.b, s.a * s.a, s.m); both += h * h; }
  float noise = 5 / (255.0 * 255);
  dst[id.xy] = clamp(sqrt((film + noise) / (both + noise)), 1, 1.6); }
#endif

#ifdef SHADER_WARP
float light(Texture2D<float> t, float2 p) { return t.SampleLevel(smp, p / frame, 0); }
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  // Chroma samples lie on the left column of their four pixels.
  float2 size = frame, p = id.xy + 0.5; float k = 1;
  if (plane > 0) { size = frame / 2; k = 0.5; }
  if (any(p >= size)) return;
  float2 l = plane > 0 ? id.xy * 2 + float2(0.5, 1) : p, q = clamp(l * scale, 0.5, used - 0.5);
  float2 fa = float2(net_at(q, 0), net_at(q, 1)) / scale * k, fb = float2(net_at(q, 2), net_at(q, 3)) / scale * k;
  float m = grid > 0 ? 1 - time : saturate(net_at(q, 4));
  // Only for the optical flow unit, whose motion has hard borders. There, a value between
  // two motions would fetch something unrelated. Several are tried, and the one counts that
  // finds the same in both pictures.
  float border = grid > 0 ? saturate((net_at(q, 4) - FROM) / (TO - FROM)) : 0; TYPE mixed = 0;
  [branch] if (border > 0) {
    TYPE sum = 0; float w = 0, top = 0; float2 ta = 0, tb = 0;
    [loop] for (int j = 0; j < 25; j++) {
      int2 c = int2(q) + int2(j % 5 - 2, j / 5 - 2) * 3; float2 o = (c + 0.5 - q) / 3;
      float g = 1 - dot(o, o) / 6.25, d = 0;   // reaches 0 before the next cell takes over
      if (g <= 0) continue;
      c = clamp(c, 0, int2(net) - 1);
      float2 va = float2(F[c], F[c + int2(0, net.y)]) / scale, vb = float2(F[c + int2(0, 2 * net.y)], F[c + int2(0, 3 * net.y)]) / scale;
      for (int n = 0; n < 9; n++) { float2 e = l + float2(n % 3 - 1, n / 3 - 1) * 2; d += abs(light(LA, e + va) - light(LB, e + vb)); }
      g *= g * (exp(-d / 9 / 0.06) + 1e-4);
      sum += g * lerp(B.SampleLevel(smp, (p + vb * k) / size, 0), A.SampleLevel(smp, (p + va * k) / size, 0), m); w += g;
      if (g > top) { top = g; ta = va * k; tb = vb * k; } }
    // The average is soft: the fine detail comes from the best one.
    TYPE da = cubic(A, p + ta, size) - soft(A, p + ta, size, 2), db = cubic(B, p + tb, size) - soft(B, p + tb, size, 2);
    mixed = sum / w + DETAIL * lerp(db, da, m); }
  Sides s = sides(p, fa, fb, size, m);
  uint sw, sh; S.GetDimensions(sw, sh);
  float strength = S.SampleLevel(smp, l / (PART * float2(sw, sh)), 0);
  dst[id.xy] = saturate(lerp(s.shape + lerp(s.b, s.a, s.m) * strength, mixed, border)); }
#endif
