// Nebula Pinball - portrait 3D pinball for M5Stack Cardputer / Cardputer ADV
// Hold the device vertically. Hold FIRE to charge, release to launch.
#include <M5Cardputer.h>
#include <Preferences.h>
#include <math.h>
#include <string.h>

static const int W = 135, H = 240, HUD = 22;
static uint16_t fb[W * H];
static uint16_t bgb[W * H];
static uint8_t floorMask[W * H];
static uint8_t *gMask = nullptr;

struct Col { int r, g, b; };
struct Tgt { uint16_t *p; uint8_t *a; int x0, y0, w, h; };
static Tgt TF = {fb, nullptr, 0, 0, W, H};
static Tgt TB = {bgb, nullptr, 0, 0, W, H};
static Tgt TR, TA;  // ramp overlay, apron overlay

static inline int cl(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static inline uint16_t rgb(int r, int g, int b) { r = cl(r); g = cl(g); b = cl(b); return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static inline void unp(uint16_t c, int &r, int &g, int &b) { r = (c >> 8) & 0xF8; g = (c >> 3) & 0xFC; b = (c << 3) & 0xF8; r |= r >> 5; g |= g >> 6; b |= b >> 5; }
static inline Col hexc(uint32_t h) { return {(int)((h >> 16) & 255), (int)((h >> 8) & 255), (int)(h & 255)}; }

static inline void bpx(Tgt &t, int x, int y, Col c, int al) {
  if (al <= 0) return;
  if (gMask && ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H || !gMask[y * W + x])) return;
  x -= t.x0; y -= t.y0;
  if ((unsigned)x >= (unsigned)t.w || (unsigned)y >= (unsigned)t.h) return;
  if (al > 255) al = 255;
  int i = y * t.w + x;
  if (t.a) {
    int da = t.a[i], wd = da * (255 - al) / 255, oa = al + wd;
    if (!oa) return;
    int dr, dg, db; unp(t.p[i], dr, dg, db);
    t.p[i] = rgb((c.r * al + dr * wd) / oa, (c.g * al + dg * wd) / oa, (c.b * al + db * wd) / oa);
    t.a[i] = oa; return;
  }
  if (al >= 255) { t.p[i] = rgb(c.r, c.g, c.b); return; }
  int dr, dg, db; unp(t.p[i], dr, dg, db);
  t.p[i] = rgb(dr + (c.r - dr) * al / 255, dg + (c.g - dg) * al / 255, db + (c.b - db) * al / 255);
}
static inline void addpx(Tgt &t, int x, int y, int r, int g, int b) {
  if ((unsigned)x >= (unsigned)t.w || (unsigned)y >= (unsigned)t.h) return;
  if (gMask && !gMask[y * W + x]) return;
  int i = y * t.w + x; int dr, dg, db; unp(t.p[i], dr, dg, db);
  t.p[i] = rgb(dr + r, dg + g, db + b);
}

// ---------- polygon fill with horizontal AA ----------
static void fillPoly(Tgt &t, const float *xs, const float *ys, int n, Col c, int al) {
  if (n < 3 || al <= 0) return;
  float ymin = 1e9, ymax = -1e9;
  for (int i = 0; i < n; i++) { if (ys[i] < ymin) ymin = ys[i]; if (ys[i] > ymax) ymax = ys[i]; }
  int y0 = (int)floorf(ymin), y1 = (int)ceilf(ymax);
  if (y0 < t.y0) y0 = t.y0; if (y1 > t.y0 + t.h) y1 = t.y0 + t.h;
  float xi[64];
  for (int y = y0; y < y1; y++) {
    float sy = y + 0.5f; int k = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      float ya = ys[j], yb = ys[i];
      if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
        if (k < 64) xi[k++] = xs[j] + (sy - ya) / (yb - ya) * (xs[i] - xs[j]);
      }
    }
    for (int a = 1; a < k; a++) { float v = xi[a]; int b = a - 1; while (b >= 0 && xi[b] > v) { xi[b + 1] = xi[b]; b--; } xi[b + 1] = v; }
    for (int s = 0; s + 1 < k; s += 2) {
      float xa = xi[s], xb = xi[s + 1];
      int px0 = (int)floorf(xa), px1 = (int)ceilf(xb);
      if (px0 < t.x0 - 1) px0 = t.x0 - 1; if (px1 > t.x0 + t.w + 1) px1 = t.x0 + t.w + 1;
      for (int px = px0; px < px1; px++) {
        float cov = fminf(px + 1, xb) - fmaxf(px, xa);
        if (cov <= 0) continue; if (cov > 1) cov = 1;
        bpx(t, px, y, c, (int)(al * cov));
      }
    }
  }
}
static void line(Tgt &t, float x0, float y0, float x1, float y1, Col c, int al, float w) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l < 0.01f) return;
  if (w < 1) { al = (int)(al * w); w = 1; }
  float nx = -dy / l * w * .5f, ny = dx / l * w * .5f;
  float xs[4] = {x0 + nx, x1 + nx, x1 - nx, x0 - nx}, ys[4] = {y0 + ny, y1 + ny, y1 - ny, y0 - ny};
  fillPoly(t, xs, ys, 4, c, al);
}
static void glow(Tgt &t, float cx, float cy, float rad, Col c, float inten) {
  if (rad <= 0.3f || inten <= 0.01f) return;
  if (inten > 1.5f) inten = 1.5f;
  int x0 = (int)(cx - rad), x1 = (int)(cx + rad) + 1, y0 = (int)(cy - rad), y1 = (int)(cy + rad) + 1;
  float ir = 1.f / rad;
  for (int y = y0; y <= y1; y++) {
    if ((unsigned)y >= (unsigned)t.h) continue;
    float dy = (y + .5f - cy) * ir;
    for (int x = x0; x <= x1; x++) {
      if ((unsigned)x >= (unsigned)t.w) continue;
      float dx = (x + .5f - cx) * ir, d2 = dx * dx + dy * dy;
      if (d2 >= 1) continue;
      float f = 1 - sqrtf(d2); f = f * f * inten;
      addpx(t, x, y, (int)(c.r * f), (int)(c.g * f), (int)(c.b * f));
    }
  }
}
static void soft(Tgt &t, float cx, float cy, float rad, Col c, float a) {  // linear alpha falloff blend
  int x0 = (int)(cx - rad), x1 = (int)(cx + rad) + 1, y0 = (int)(cy - rad), y1 = (int)(cy + rad) + 1;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    float dx = x + .5f - cx, dy = y + .5f - cy, d = sqrtf(dx * dx + dy * dy) / rad;
    if (d < 1) bpx(t, x, y, c, (int)(255 * a * (1 - d)));
  }
}

// ---------- 3x5 font ----------
static const char *GLc = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ !:-./,;x+";
static const uint16_t GLb[] = {0x7B6F,0x2C97,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7252,0x7BEF,0x7BCF,0x2BED,0x6BAE,0x3923,0x6B6E,0x79A7,0x79A4,0x396B,0x5BED,0x7497,0x126A,0x5BAD,0x4927,0x5FED,0x6B6D,0x2B6A,0x6BA4,0x2B73,0x6BAD,0x388E,0x7492,0x5B6F,0x5B6A,0x5BFD,0x5AAD,0x5A92,0x72A7,0x0000,0x2482,0x0410,0x01C0,0x0002,0x12A4,0x0014,0x0414,0x0AA8,0x05D0};
static uint16_t glyph(char ch) {
  if (ch >= 'a' && ch <= 'z' && ch != 'x') ch -= 32;
  const char *p = strchr(GLc, ch); return p ? GLb[p - GLc] : 0;
}
static void txt(Tgt &t, const char *s, float x, float y, int sc, Col c, int al = 0) {
  int n = strlen(s), w = n * 4 * sc - sc;
  if (al == 1) x -= w / 2.f; else if (al == 2) x -= w;
  int ix = (int)roundf(x), iy = (int)roundf(y);
  for (int k = 0; k < n; k++) {
    uint16_t g = glyph(s[k]);
    for (int i = 0; i < 15; i++) if (g & (1 << (14 - i)))
      for (int a = 0; a < sc; a++) for (int b = 0; b < sc; b++) bpx(t, ix + (i % 3) * sc + a, iy + (i / 3) * sc + b, c, 255);
    ix += 4 * sc;
  }
}
static void txtS(Tgt &t, const char *s, float x, float y, int sc, Col c, int al = 0) { txt(t, s, x + 1, y + 1, sc, {0, 0, 0}, al); txt(t, s, x, y, sc, c, al); }

// ---------- projection ----------
static float Fv[3], Uv[3], S, OX, OY;
static const float EYE[3] = {70, 330, 390}, TGTP[3] = {70, 140, 0};
struct V3 { float x, y, k; };
static void rawp(float x, float y, float z, float &sx, float &sy, float &zc) {
  float vx = x - EYE[0], vy = y - EYE[1], vz = z - EYE[2];
  zc = vx * Fv[0] + vy * Fv[1] + vz * Fv[2];
  float su = vy * Uv[1] + vz * Uv[2];
  sx = vx / zc; sy = -su / zc;
}
static inline V3 P(float x, float y, float z = 0) { float a, b, c; rawp(x, y, z, a, b, c); return {OX + S * a, OY + S * b, S / c}; }
static void initProj() {
  float d[3] = {TGTP[0] - EYE[0], TGTP[1] - EYE[1], TGTP[2] - EYE[2]};
  float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  for (int i = 0; i < 3; i++) Fv[i] = d[i] / l;
  Uv[0] = 0; Uv[1] = Fv[2]; Uv[2] = -Fv[1];
  float x[4], y[4], z;
  rawp(0, 0, 0, x[0], y[0], z); rawp(140, 0, 0, x[1], y[1], z); rawp(0, 282, 0, x[2], y[2], z); rawp(140, 282, 0, x[3], y[3], z);
  float top = fminf(y[0], y[1]), bot = fmaxf(y[2], y[3]), wb = x[3] - x[2];
  float avail = H - HUD - 1;
  S = fminf(avail / (bot - top), (W + 3) / wb);
  float cx, cy; rawp(70, 0, 0, cx, cy, z);
  OX = W / 2.f - S * cx; OY = HUD + 1 + (avail - (bot - top) * S) / 2 - S * top;
}
// world polygon fill
static void polyW(Tgt &t, const float (*pts)[2], int n, float z, Col c, int al) {
  float xs[64], ys[64];
  for (int i = 0; i < n && i < 64; i++) { V3 q = P(pts[i][0], pts[i][1], z); xs[i] = q.x; ys[i] = q.y; }
  fillPoly(t, xs, ys, n, c, al);
}
static void lineW(Tgt &t, float x0, float y0, float z0, float x1, float y1, float z1, Col c, int al, float w) {
  V3 a = P(x0, y0, z0), b = P(x1, y1, z1); line(t, a.x, a.y, b.x, b.y, c, al, w);
}
static void extrude(Tgt &t, const float (*pts)[2], int n, float h, Col side, Col top, int strokeOn = 0, Col st = {0, 0, 0}, float sw = .7f, float z0 = 0) {
  for (int i = 0; i < n; i++) {
    const float *a = pts[i], *b = pts[(i + 1) % n];
    V3 p1 = P(a[0], a[1], z0), p2 = P(b[0], b[1], z0), p3 = P(b[0], b[1], z0 + h), p4 = P(a[0], a[1], z0 + h);
    float xs[4] = {p1.x, p2.x, p3.x, p4.x}, ys[4] = {p1.y, p2.y, p3.y, p4.y};
    fillPoly(t, xs, ys, 4, side, 255);
  }
  polyW(t, pts, n, z0 + h, top, 255);
  if (strokeOn) for (int i = 0; i < n; i++) { const float *a = pts[i], *b = pts[(i + 1) % n]; lineW(t, a[0], a[1], z0 + h, b[0], b[1], z0 + h, st, 255, sw); }
}
static int circPts(float (*o)[2], float x, float y, float r, int n) { for (int i = 0; i < n; i++) { float t = i * 6.2831853f / n; o[i][0] = x + cosf(t) * r; o[i][1] = y + sinf(t) * r; } return n; }
static int arrowPts(float (*o)[2], float x, float y, float ang, float s) {
  const float p[4][2] = {{s, 0}, {-s * .7f, s * .75f}, {-s * .35f, 0}, {-s * .7f, -s * .75f}};
  float c = cosf(ang), si = sinf(ang);
  for (int i = 0; i < 4; i++) { o[i][0] = x + p[i][0] * c - p[i][1] * si; o[i][1] = y + p[i][0] * si + p[i][1] * c; }
  return 4;
}
static int starPts(float (*o)[2], float x, float y, float r) { for (int i = 0; i < 10; i++) { float t = i / 10.f * 6.2831853f - 1.5708f, rr = i % 2 ? r * .45f : r; o[i][0] = x + cosf(t) * rr; o[i][1] = y + sinf(t) * rr; } return 10; }
static void segPoly(float (*o)[2], float ax, float ay, float bx, float by, float w) {
  float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy), nx = -dy / l * w, ny = dx / l * w;
  o[0][0] = ax + nx; o[0][1] = ay + ny; o[1][0] = bx + nx; o[1][1] = by + ny; o[2][0] = bx - nx; o[2][1] = by - ny; o[3][0] = ax - nx; o[3][1] = ay - ny;
}
static uint32_t rs = 7;
static float rnd() { rs = (uint32_t)(((uint64_t)rs * 16807) % 2147483647); return rs / 2147483647.f; }
static float frand() { return (float)esp_random() / 4294967296.f; }
static Col hsl(float h, float s, float l) {
  h = fmodf(h, 360); if (h < 0) h += 360;
  float c = (1 - fabsf(2 * l - 1)) * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = l - c / 2, r, g, b;
  if (h < 60) { r = c; g = x; b = 0; } else if (h < 120) { r = x; g = c; b = 0; } else if (h < 180) { r = 0; g = c; b = x; }
  else if (h < 240) { r = 0; g = x; b = c; } else if (h < 300) { r = x; g = 0; b = c; } else { r = c; g = 0; b = x; }
  return {(int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255)};
}

// ---------- table geometry ----------
static const float BALLR = 4.2f, GRAV = 430, KZ = 1500;
struct Wall { float ax, ay, bx, by, h, e, rad, w; uint8_t outer, gate, oneWay, hide, post; int8_t sling; float nx, ny; };
static Wall WALLS[64]; static int NW = 0;
static void wall(float ax, float ay, float bx, float by, float h = 7, float w = 1) {
  Wall &q = WALLS[NW++]; memset(&q, 0, sizeof(q)); q.ax = ax; q.ay = ay; q.bx = bx; q.by = by; q.h = h; q.e = .45f; q.rad = 1; q.w = w; q.sling = -1;
}
static float ARC[29][2];
static const float SLINGS[2][3][2] = {{{28, 176}, {28, 198}, {40, 212}}, {{100, 176}, {100, 198}, {88, 212}}};
struct Post { float x, y, r; };
static const Post POSTS[] = {{85, 152, 2}, {99, 152, 2}, {16, 176, 2}, {112, 176, 2}};
static const int NPOST = 4;
struct Bump { float x, y; uint32_t c; };
static const Bump BUMPERS[3] = {{52, 80, 0xff4060}, {76, 80, 0xff9a30}, {64, 101, 0x40d0ff}};
static const float BRR = 7;
static const float ROLL[3][2] = {{48, 28}, {64, 28}, {80, 28}};
static const float DROPS[3][2] = {{54, 134}, {64, 134}, {74, 134}};
static const float HOLEX = 64, HOLEY = 166;
struct Flip { float px, py, rest, up, ang, w, len, r0, r1; int side; };
static Flip FL[2] = {{38, 240, .52f, -.45f, .52f, 0, 21, 3, 2, 0}, {90, 240, 3.14159f - .52f, 3.14159f + .45f, 3.14159f - .52f, 0, 21, 3, 2, 1}};
static const float PL_REST = 257;

// ramp (wire "WORMHOLE")
static const float RCP[][3] = {{92, 152, 0}, {92, 138, 3}, {92, 112, 7}, {89, 88, 10}, {80, 70, 12}, {64, 62, 11}, {48, 64, 9}, {36, 68, 8}, {26, 80, 8}, {22, 102, 7}, {22, 140, 5}, {22, 172, 3}};
static const int NRCP = 12;
static float RPX[260], RPY[260], RPZ[260], RPS[260], RPL; static int RPN = 0;
static float spinA = 0, spinV = 0, spinAcc = 0;
static const float ENTRY_X = 92, ENTRY_Y = 152;
static void buildRamp() {
  RPN = 0;
  for (int i = 0; i < NRCP - 1; i++) {
    const float *p0 = RCP[i > 0 ? i - 1 : 0], *p1 = RCP[i], *p2 = RCP[i + 1], *p3 = RCP[i + 2 < NRCP ? i + 2 : NRCP - 1];
    float seg = sqrtf(sq(p2[0] - p1[0]) + sq(p2[1] - p1[1]) + sq(p2[2] - p1[2]));
    int st = (int)ceilf(seg / 1.5f); if (st < 2) st = 2;
    for (int k = 0; k < st && RPN < 258; k++) {
      float t = (float)k / st, t2 = t * t, t3 = t2 * t; float o[3];
      for (int j = 0; j < 3; j++) o[j] = .5f * (2 * p1[j] + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3);
      RPX[RPN] = o[0]; RPY[RPN] = o[1]; RPZ[RPN] = o[2]; RPN++;
    }
  }
  RPX[RPN] = RCP[NRCP - 1][0]; RPY[RPN] = RCP[NRCP - 1][1]; RPZ[RPN] = RCP[NRCP - 1][2]; RPN++;
  RPS[0] = 0; for (int i = 1; i < RPN; i++) RPS[i] = RPS[i - 1] + sqrtf(sq(RPX[i] - RPX[i - 1]) + sq(RPY[i] - RPY[i - 1]) + sq(RPZ[i] - RPZ[i - 1]));
  RPL = RPS[RPN - 1];
}
static void rampAt(float s, float &x, float &y, float &z, int &idx) {
  int i = 0; while (i < RPN - 2 && RPS[i + 1] < s) i++;
  float d = RPS[i + 1] - RPS[i]; float f = d > 0 ? (s - RPS[i]) / d : 0;
  x = RPX[i] + (RPX[i + 1] - RPX[i]) * f; y = RPY[i] + (RPY[i + 1] - RPY[i]) * f; z = RPZ[i] + (RPZ[i + 1] - RPZ[i]) * f; idx = i;
}
static void dir2(int i, float &dx, float &dy) { if (i > RPN - 2) i = RPN - 2; dx = RPX[i + 1] - RPX[i]; dy = RPY[i + 1] - RPY[i]; float l = sqrtf(dx * dx + dy * dy); if (l < 1e-4f) l = 1; dx /= l; dy /= l; }

// lamps
static const float L_LANE[3][2] = {{48, 43}, {64, 43}, {80, 43}}, L_MULT[4][2] = {{52, 204}, {60, 204}, {68, 204}, {76, 204}};
static const float L_DROP[3][2] = {{54, 142}, {64, 142}, {74, 142}}, L_RAMP[2][2] = {{92, 170}, {92, 178}};
static const float L_INL[2][2] = {{22, 200}, {106, 200}}, L_OUTL[2][2] = {{10, 196}, {118, 196}};
static const float L_KICK[2] = {10, 226}, L_SAVE[2] = {64, 248}, L_JACK[2] = {64, 190};
static float RING[14][2]; static float GI[24][2]; static int NGI = 0;
struct Crack { float x[16], y[16], d[16]; };
static Crack CR[18];
struct Star { float x, y, b, p; };
static Star STARS[40]; static int NST = 0;

// ---------- static rendering ----------
static void buildStatic() {
  // ===== background =====
  for (int y = 0; y < H; y++) { float t = (float)y / H; uint16_t c = rgb(5 - 3 * t, 3 - 1 * t, 15 - 7 * t); for (int x = 0; x < W; x++) bgb[y * W + x] = c; }
  soft(TB, 14, 40, 62, {150, 40, 180}, .6f); soft(TB, 122, 34, 52, {30, 90, 200}, .55f); soft(TB, 128, 200, 40, {200, 50, 120}, .25f); soft(TB, 6, 190, 40, {40, 120, 200}, .25f);
  rs = 7;
  for (int i = 0; i < 90; i++) { float x = rnd() * W, y = rnd() * H, b = rnd(); Col c = b > .9f ? Col{255, 255, 255} : b > .6f ? Col{150, 170, 190} : Col{70, 85, 100};
    bpx(TB, (int)x, (int)y, c, 220); if (b > .8f && NST < 40) STARS[NST++] = {x, y, b, rnd() * 6}; }
  // floor mask
  float fp[31][2]; for (int i = 0; i < 29; i++) { fp[i][0] = ARC[i][0]; fp[i][1] = ARC[i][1]; } fp[29][0] = 4; fp[29][1] = 294; fp[30][0] = 136; fp[30][1] = 294;
  memset(floorMask, 0, sizeof(floorMask));
  { float xs[31], ys[31]; for (int i = 0; i < 31; i++) { V3 q = P(fp[i][0], fp[i][1], 0); xs[i] = q.x; ys[i] = q.y; }
    Tgt tm = {fb, nullptr, 0, 0, W, H}; for (int i = 0; i < W * H; i++) fb[i] = 0; fillPoly(tm, xs, ys, 31, {255, 255, 255}, 255);
    for (int i = 0; i < W * H; i++) floorMask[i] = fb[i] ? 1 : 0; }
  float tp = P(64, 0).y, bp = P(64, 294).y;
  Col st[4] = {hexc(0x1d1656), hexc(0x121d6a), hexc(0x0c1650), hexc(0x070b2c)}; float sp[4] = {0, .35f, .7f, 1};
  for (int y = 0; y < H; y++) {
    float t = (y - tp) / (bp - tp); if (t < 0) t = 0; if (t > 1) t = 1; int k = 0; while (k < 2 && t > sp[k + 1]) k++;
    float f = (t - sp[k]) / (sp[k + 1] - sp[k]); uint16_t c = rgb(st[k].r + (st[k + 1].r - st[k].r) * f, st[k].g + (st[k + 1].g - st[k].g) * f, st[k].b + (st[k + 1].b - st[k].b) * f);
    for (int x = 0; x < W; x++) if (floorMask[y * W + x]) bgb[y * W + x] = c;
  }
  gMask = floorMask;
  V3 hc = P(HOLEX, HOLEY); soft(TB, hc.x, hc.y, 48, {70, 120, 255}, .55f);
  V3 tc = P(64, 70); soft(TB, tc.x, tc.y, 42, {170, 60, 230}, .4f);
  V3 l1 = P(20, 120), l2 = P(108, 120); soft(TB, l1.x, l1.y, 30, {40, 200, 255}, .18f); soft(TB, l2.x, l2.y, 30, {255, 120, 60}, .16f);
  for (int x = 8; x < 136; x += 12) lineW(TB, x, 0, 0, x, 294, 0, {120, 150, 255}, 18, .5f);
  for (int y = 6; y < 294; y += 12) lineW(TB, 0, y, 0, 140, y, 0, {120, 150, 255}, 18, .5f);
  for (int k = 0; k < 4; k++) { float cp[40][2]; circPts(cp, HOLEX, HOLEY, 16 + k * 7, 40); for (int i = 0; i < 40; i++) lineW(TB, cp[i][0], cp[i][1], 0, cp[(i + 1) % 40][0], cp[(i + 1) % 40][1], 0, {120, 170, 255}, (int)(255 * (.22f - k * .04f)), .6f); }
  for (int k = 0; k < 18; k++) {
    float x = HOLEX, y = HOLEY, a = k / 18.f * 6.2831853f + rnd() * .3f, d = 0; V3 q0 = P(x, y); float px = q0.x, py = q0.y;
    for (int s = 0; s < 16; s++) { a += (rnd() - .5f) * 1.2f; x += cosf(a) * 7; y += sinf(a) * 7; d += 7; V3 q = P(x, y); CR[k].x[s] = q.x; CR[k].y[s] = q.y; CR[k].d[s] = d; line(TB, px, py, q.x, q.y, {120, 160, 255}, 41, .55f); px = q.x; py = q.y; }
  }
  { const float a[4][2] = {{124, 80}, {136, 70}, {136, 294}, {124, 294}}; polyW(TB, a, 4, 0, {0, 0, 0}, 102); }
  { const float a[4][2] = {{4, 176}, {16, 176}, {16, 294}, {4, 294}}; polyW(TB, a, 4, 0, {0, 0, 0}, 77); }
  { const float a[4][2] = {{112, 176}, {124, 176}, {124, 294}, {112, 294}}; polyW(TB, a, 4, 0, {0, 0, 0}, 77); }
  gMask = nullptr;
  // lamp bases
  float pp[40][2]; int n;
  auto dim = [&](int n, Col c) { polyW(TB, pp, n, 0, c, 255); };
  for (int i = 0; i < 3; i++) { n = circPts(pp, L_LANE[i][0], L_LANE[i][1], 3, 16); dim(n, hexc(0x4a4010)); }
  for (int i = 0; i < 4; i++) { n = circPts(pp, L_MULT[i][0], L_MULT[i][1], 2.6f, 14); dim(n, hexc(0x3a2a08)); }
  for (int i = 0; i < 3; i++) { n = circPts(pp, L_DROP[i][0], L_DROP[i][1], 2.2f, 12); dim(n, hexc(0x3a1030)); }
  for (int i = 0; i < 2; i++) { n = arrowPts(pp, L_RAMP[i][0], L_RAMP[i][1], -1.5708f, 3.6f); dim(n, hexc(0x4a2a08)); }
  for (int i = 0; i < 2; i++) { n = circPts(pp, L_INL[i][0], L_INL[i][1], 2.4f, 12); dim(n, hexc(0x0c3a20)); n = circPts(pp, L_OUTL[i][0], L_OUTL[i][1], 2.4f, 12); dim(n, hexc(0x3a0c0c)); }
  n = arrowPts(pp, L_KICK[0], L_KICK[1], -1.5708f, 3.4f); dim(n, hexc(0x3a3008));
  for (int i = 0; i < 14; i++) { n = circPts(pp, RING[i][0], RING[i][1], 1.7f, 10); dim(n, hexc(0x0b2a48)); }
  n = starPts(pp, L_JACK[0], L_JACK[1], 5); dim(n, hexc(0x4a1030));
  n = circPts(pp, L_SAVE[0], L_SAVE[1], 3, 14); dim(n, hexc(0x4a0b0b));
  // black hole
  for (int y = (int)hc.y - 8; y <= hc.y + 8; y++) for (int x = (int)hc.x - 8; x <= hc.x + 8; x++) {
    float d = sqrtf(sq(x + .5f - hc.x) + sq(y + .5f - hc.y)) / 7; if (d >= 1) continue;
    if (d < .55f) bpx(TB, x, y, {0, 0, 0}, 255); else if (d < .75f) { float f = (d - .55f) / .2f; bpx(TB, x, y, {(int)(58 * f), (int)(16 * f), (int)(128 * f)}, 255); }
    else { float f = (1 - d) / .25f; bpx(TB, x, y, {58, 16, 128}, (int)(255 * f)); }
  }
  // walls sorted by y
  int ord[64]; for (int i = 0; i < NW; i++) ord[i] = i;
  for (int i = 1; i < NW; i++) { int v = ord[i], j = i - 1; while (j >= 0 && (WALLS[ord[j]].ay + WALLS[ord[j]].by) > (WALLS[v].ay + WALLS[v].by)) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = v; }
  for (int k = 0; k < NW; k++) { Wall &w = WALLS[ord[k]]; if (w.hide || w.sling >= 0) continue; float q[4][2]; segPoly(q, w.ax, w.ay, w.bx, w.by, w.w);
    if (w.outer) extrude(TB, q, 4, w.h, hexc(0x2b3168), hexc(0xa6b6ff)); else if (w.gate) extrude(TB, q, 4, w.h, hexc(0x555555), hexc(0xcccccc)); else extrude(TB, q, 4, w.h, hexc(0x262c58), hexc(0x8a9ae0)); }
  for (int i = 0; i < NPOST; i++) { n = circPts(pp, POSTS[i].x, POSTS[i].y, POSTS[i].r, 10); extrude(TB, pp, n, 7, hexc(0x3a2050), hexc(0xffd0ff), 1, hexc(0xff70d0), .4f); }
  for (int x = 56; x <= 72; x += 16) { n = circPts(pp, x, 22, 2, 10); extrude(TB, pp, n, 6, hexc(0x333a66), hexc(0xe8ecff)); }
  { const float fl[2][2] = {{40, 22}, {88, 22}}; const uint32_t fc[2] = {0xff3050, 0x3080ff};
    for (int i = 0; i < 2; i++) { n = circPts(pp, fl[i][0], fl[i][1], 3, 12); extrude(TB, pp, n, 5, hexc(0x222222), hexc(fc[i])); V3 t = P(fl[i][0], fl[i][1], 5); soft(TB, t.x - .5f, t.y - .7f, 2.4f * t.k, {255, 255, 255}, .8f); } }
  for (int i = 0; i < NGI; i++) { V3 q = P(GI[i][0], GI[i][1], 8); bpx(TB, (int)q.x, (int)q.y, hexc(0xffdca0), 255); }
  for (int s = 0; s < 2; s++) { extrude(TB, SLINGS[s], 3, 6, hexc(0x5a1424), hexc(0xf4f4fa)); lineW(TB, SLINGS[s][0][0], SLINGS[s][0][1], 6, SLINGS[s][2][0], SLINGS[s][2][1], 6, hexc(0xff3050), 255, 1.2f); }
  for (int i = 0; i < 3; i++) { const Bump &b = BUMPERS[i]; V3 sh = P(b.x + 1.5f, b.y + 1.5f);
    n = circPts(pp, b.x + 1.5f, b.y + 1.5f, BRR * 1.05f, 20); polyW(TB, pp, n, 0, {0, 0, 0}, 115); (void)sh;
    n = circPts(pp, b.x, b.y, BRR + 1, 22); extrude(TB, pp, n, 2, hexc(0x20243f), hexc(0x596090));
    n = circPts(pp, b.x, b.y, BRR, 22); extrude(TB, pp, n, 5, hexc(0x30365a), hexc(b.c), 0, {0, 0, 0}, .7f, 2);
    V3 t = P(b.x, b.y, 7); soft(TB, t.x - 1, t.y - 1, 5 * t.k, {255, 255, 255}, .75f); }
  { const float kb[4][2] = {{7, 246}, {13, 246}, {13, 250}, {7, 250}}; extrude(TB, kb, 4, 3, hexc(0x3a3a3a), hexc(0xc0a040)); }

  // ===== ramp: shadow into bg, structure into overlay =====
  const float hw = 5;
  for (int i = 0; i + 1 < RPN; i++) {  // shadow
    float dx, dy; dir2(i, dx, dy); float nx = -dy, ny = dx; float dx2, dy2; dir2(i + 1, dx2, dy2); float nx2 = -dy2, ny2 = dx2;
    float q[4][2] = {{RPX[i] + nx * hw + RPZ[i] * .15f + 1, RPY[i] + ny * hw + RPZ[i] * .25f + 1}, {RPX[i + 1] + nx2 * hw + RPZ[i + 1] * .15f + 1, RPY[i + 1] + ny2 * hw + RPZ[i + 1] * .25f + 1},
                     {RPX[i + 1] - nx2 * hw + RPZ[i + 1] * .15f + 1, RPY[i + 1] - ny2 * hw + RPZ[i + 1] * .25f + 1}, {RPX[i] - nx * hw + RPZ[i] * .15f + 1, RPY[i] - ny * hw + RPZ[i] * .25f + 1}};
    if (i % 2 == 0) polyW(TB, q, 4, 0, {0, 0, 10}, 50);
  }
  // overlay bbox
  float mnx = 1e9, mny = 1e9, mxx = -1e9, mxy = -1e9;
  for (int i = 0; i < RPN; i++) for (int s = -1; s <= 1; s += 2) for (int zz = 0; zz <= 1; zz++) { V3 q = P(RPX[i] + s * 7, RPY[i], zz ? RPZ[i] + 5 : 0); mnx = fminf(mnx, q.x); mny = fminf(mny, q.y); mxx = fmaxf(mxx, q.x); mxy = fmaxf(mxy, q.y); }
  TR.x0 = (int)mnx - 2; TR.y0 = (int)mny - 2; TR.w = (int)(mxx - mnx) + 5; TR.h = (int)(mxy - mny) + 5;
  if (TR.x0 < 0) { TR.w += TR.x0; TR.x0 = 0; } if (TR.y0 < 0) { TR.h += TR.y0; TR.y0 = 0; }
  if (TR.x0 + TR.w > W) TR.w = W - TR.x0; if (TR.y0 + TR.h > H) TR.h = H - TR.y0;
  TR.p = (uint16_t *)calloc(TR.w * TR.h, 2); TR.a = (uint8_t *)calloc(TR.w * TR.h, 1); if (!TR.p || !TR.a) { TR.w = TR.h = 0; }
  // supports
  for (float s = 10; s < RPL - 6; s += 22) { float x, y, z; int id; rampAt(s, x, y, z, id); if (z < 3) continue; float dx, dy; dir2(id, dx, dy);
    for (int sg = -1; sg <= 1; sg += 2) { float px = x - dy * hw * sg, py = y + dx * hw * sg; lineW(TR, px, py, 0, px, py, z, hexc(0x4a5070), 255, .9f); lineW(TR, px, py, 0, px, py, z, {255, 255, 255}, 90, .3f); } }
  // rails
  static float Lb[260][3], Rb[260][3], Lu[260][3], Ru[260][3];
  for (int i = 0; i < RPN; i++) { float dx, dy; dir2(i, dx, dy); float nx = -dy, ny = dx;
    Lb[i][0] = RPX[i] + nx * 3.2f; Lb[i][1] = RPY[i] + ny * 3.2f; Lb[i][2] = RPZ[i]; Rb[i][0] = RPX[i] - nx * 3.2f; Rb[i][1] = RPY[i] - ny * 3.2f; Rb[i][2] = RPZ[i];
    Lu[i][0] = RPX[i] + nx * hw; Lu[i][1] = RPY[i] + ny * hw; Lu[i][2] = RPZ[i] + 4; Ru[i][0] = RPX[i] - nx * hw; Ru[i][1] = RPY[i] - ny * hw; Ru[i][2] = RPZ[i] + 4; }
  for (int i = 0; i < RPN; i += 5) { Col c = {150, 160, 190}; lineW(TR, Lu[i][0], Lu[i][1], Lu[i][2], Lb[i][0], Lb[i][1], Lb[i][2], c, 200, .45f); lineW(TR, Lb[i][0], Lb[i][1], Lb[i][2], Rb[i][0], Rb[i][1], Rb[i][2], c, 200, .45f); lineW(TR, Rb[i][0], Rb[i][1], Rb[i][2], Ru[i][0], Ru[i][1], Ru[i][2], c, 200, .45f); }
  for (int i = 0; i + 1 < RPN; i++) {
    lineW(TR, Lb[i][0], Lb[i][1], Lb[i][2], Lb[i + 1][0], Lb[i + 1][1], Lb[i + 1][2], hexc(0xe6ebf5), 255, .75f);
    lineW(TR, Rb[i][0], Rb[i][1], Rb[i][2], Rb[i + 1][0], Rb[i + 1][1], Rb[i + 1][2], hexc(0xe6ebf5), 255, .75f);
    lineW(TR, Lu[i][0], Lu[i][1], Lu[i][2], Lu[i + 1][0], Lu[i + 1][1], Lu[i + 1][2], hexc(0xc8d0e4), 255, .6f);
    lineW(TR, Ru[i][0], Ru[i][1], Ru[i][2], Ru[i + 1][0], Ru[i + 1][1], Ru[i + 1][2], hexc(0xc8d0e4), 255, .6f);
    lineW(TR, Lu[i][0], Lu[i][1], Lu[i][2], Lu[i + 1][0], Lu[i + 1][1], Lu[i + 1][2], {255, 160, 60}, 230, .3f);
    lineW(TR, Ru[i][0], Ru[i][1], Ru[i][2], Ru[i + 1][0], Ru[i + 1][1], Ru[i + 1][2], {255, 160, 60}, 230, .3f);
  }
  { const float lip[4][3] = {{Lu[0][0], Lu[0][1] + 2, 0}, {Ru[0][0], Ru[0][1] + 2, 0}, {Ru[0][0], Ru[0][1], 2.5f}, {Lu[0][0], Lu[0][1], 2.5f}};
    float xs[4], ys[4]; for (int i = 0; i < 4; i++) { V3 q = P(lip[i][0], lip[i][1], lip[i][2]); xs[i] = q.x; ys[i] = q.y; } fillPoly(TR, xs, ys, 4, hexc(0x9aa3bd), 255); }

  // ===== apron overlay =====
  int ay0 = (int)P(4, 250, 4).y - 2; TA.x0 = 0; TA.y0 = ay0; TA.w = W; TA.h = H - ay0;
  TA.p = (uint16_t *)calloc(TA.w * TA.h, 2); TA.a = (uint8_t *)calloc(TA.w * TA.h, 1); if (!TA.p || !TA.a) { TA.w = TA.h = 0; }
  const float apL[4][2] = {{4, 250}, {44, 258}, {54, 294}, {4, 294}}, apR[4][2] = {{124, 250}, {84, 258}, {74, 294}, {124, 294}};
  extrude(TA, apL, 4, 4, hexc(0x0b0e22), hexc(0x1a2048), 1, hexc(0x6878d0)); extrude(TA, apR, 4, 4, hexc(0x0b0e22), hexc(0x1a2048), 1, hexc(0x6878d0));
  V3 lp = P(26, 262, 4); txtS(TA, "POWER", lp.x, lp.y - 2, 1, hexc(0x7f8fd8), 1);
}
static void blitOver(Tgt &o) {
  if (!o.w || !o.p) return;
  for (int y = 0; y < o.h; y++) { int Y = y + o.y0; if ((unsigned)Y >= (unsigned)H) continue;
    for (int x = 0; x < o.w; x++) { int i = y * o.w + x; int a = o.a[i]; if (!a) continue; int X = x + o.x0; if ((unsigned)X >= (unsigned)W) continue;
      if (a >= 250) fb[Y * W + X] = o.p[i]; else { int r, g, b; unp(o.p[i], r, g, b); bpx(TF, X, Y, {r, g, b}, a); } } }
}

// ---------- game state ----------
enum { ST_ATTRACT, ST_PLAY, ST_OVER };
struct Game {
  int state = ST_ATTRACT; uint32_t score = 0; int ballNo = 1, mult = 1; uint8_t lanes[3] = {0}; bool jack = false, kick = true; float save = 0; int skill = 0; bool skillOn = false;
  char msg[24] = ""; float msgT = 0; int mission = 0, mc = 12; float t = 0, charge = 0, plY = PL_REST; bool launched = false, paused = false, saveRe = false; float serveT = 0, stuckT = 0, holeCD = 0, rampCD = 0;
  float bf[3] = {0}, sf[2] = {0}, slCD[2] = {0}; uint8_t inRoll[3] = {0}, inIn[2] = {0}, inOut[2] = {0}, drops[3] = {1, 1, 1}; float dropH[3] = {6, 6, 6}, dropT = 0;
  float lastRampT = -9; bool hadRamp = false; float show = 0; Col showCol = {255, 255, 255}; float flash[2] = {0}, shake = 0, inl[2] = {0}, rampFlash = 0, kickF = 0;
} G;
struct Ball { float x = 130, y = PL_REST - BALLR, z = 0, vx = 0, vy = 0; int mode = 0; float cap = 0; bool live = true; float s = 0, v = 0, dropZ = 0; } B; // mode 0 table 1 ramp 2 cap
static uint32_t hiScore = 0; Preferences prefs;
struct Mission { const char *k; int c; const char *t; };
static const Mission MISSIONS[6] = {{"bump", 12, "BUMPERS"}, {"ramp", 3, "RAMPS"}, {"drop", 3, "DROPS"}, {"hole", 1, ""}, {"spin", 15, "SPINS"}, {"lane", 3, "LANES"}};

// ---------- sound ----------
static bool muted = false;
struct Note { float f; int ms; uint32_t at; };
static Note nq[16]; static int nqn = 0;
static void tone(float f, int ms, int delay = 0) { if (muted) return; if (!delay) { M5.Speaker.tone(f, ms); return; } if (nqn < 16) nq[nqn++] = {f, ms, millis() + delay}; }
static void soundTick() { uint32_t m = millis(); for (int i = 0; i < nqn;) { if ((int32_t)(m - nq[i].at) >= 0) { if (!muted) M5.Speaker.tone(nq[i].f, nq[i].ms); nq[i] = nq[--nqn]; } else i++; } }
static void sndMission() { tone(660, 110); tone(880, 110, 110); tone(1320, 180, 220); }
static void sndJack() { const float f[6] = {523, 659, 784, 1046, 784, 1046}; for (int i = 0; i < 6; i++) tone(f[i], 120, i * 90); }

// ---------- particles / trail ----------
struct Part { float x, y, vx, vy, l; Col c; };
static Part parts[120]; static int np = 0;
static void sparks(float x, float y, float z, int n, Col c, float sp) {
  V3 q = P(x, y, z);
  for (int i = 0; i < n; i++) { float a = frand() * 6.2831853f, v = (.3f + frand()) * sp; Part p = {q.x, q.y, cosf(a) * v, sinf(a) * v - 10, .35f + frand() * .35f, c};
    if (np < 120) parts[np++] = p; else parts[(int)(frand() * 119)] = p; }
}
static float trail[8][3]; static int ntr = 0;

static void addScore(uint32_t p) { G.score += p * G.mult; }
static void say(const char *s, float t = 1.6f) { strncpy(G.msg, s, 23); G.msg[23] = 0; G.msgT = t; }
static void lightShow(Col c, float t) { G.show = t; G.showCol = c; G.flash[0] = G.flash[1] = .4f; }
static void progress(const char *k) {
  if (strcmp(MISSIONS[G.mission].k, k)) return;
  if (--G.mc <= 0) { addScore(10000); say("MISSION OK"); lightShow(hexc(0xff60e0), 1.2f); sndMission(); G.mission = (G.mission + 1) % 6; G.mc = MISSIONS[G.mission].c; }
}
static void serve() { B = Ball(); B.y = G.plY - BALLR; G.launched = false; G.skill = (int)(frand() * 3) % 3; G.skillOn = true; memset(G.inRoll, 0, 3); ntr = 0; }
static void newGame() {
  G.state = ST_PLAY; G.score = 0; G.ballNo = 1; G.mult = 1; memset(G.lanes, 0, 3); G.jack = false; G.kick = true; G.save = 0; G.mission = 0; G.mc = MISSIONS[0].c; G.charge = 0; G.plY = PL_REST;
  for (int i = 0; i < 3; i++) { G.drops[i] = 1; G.dropH[i] = 6; } G.dropT = 0; G.hadRamp = false;
  serve(); say("BALL 1"); tone(440, 100); tone(660, 150, 100); lightShow(hexc(0x80c0ff), .8f);
}

// ---------- input ----------
static bool kL = false, kR = false, kF = false; static int orient = 0; // 0 = CW, 1 = CCW
static const char MAPK[2][3] = {{';', '.', ','}, {'.', ';', '/'}};  // [0]: fire = ',' (key pointing down when held this way)
static int portraitRot = -1;
static void applyOrient() {
  if (portraitRot < 0) {  // find a rotation that gives a 135x240 portrait screen
    portraitRot = 3;  // on Cardputer rotation 0 is upright landscape; 3 = device turned clockwise
    M5.Display.setRotation(portraitRot);
    if (M5.Display.width() > M5.Display.height()) { portraitRot = 0; M5.Display.setRotation(0); if (M5.Display.width() > M5.Display.height()) portraitRot = 1; }
  }
  M5.Display.setRotation(orient == 0 ? portraitRot : (portraitRot + 2) & 3);
}

// ---------- physics ----------
static float wn[2];
static float collideSegRaw(float ax, float ay, float bx, float by, float rad, float e, bool oneWay = false) {
  float dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy;
  float t = ((B.x - ax) * dx + (B.y - ay) * dy) / L2; t = t < 0 ? 0 : t > 1 ? 1 : t;
  float px = ax + dx * t, py = ay + dy * t, nx = B.x - px, ny = B.y - py, d = sqrtf(nx * nx + ny * ny), R = BALLR + rad;
  if (d >= R || d == 0) return 0;
  if (oneWay) { float side = (B.x - ax) * dy - (B.y - ay) * dx, vel = B.vx * dy - B.vy * dx; if (side < 0 || vel > 0) return 0; }
  nx /= d; ny /= d; B.x = px + nx * R; B.y = py + ny * R;
  float vn = B.vx * nx + B.vy * ny; if (vn < 0) { B.vx -= (1 + e) * vn * nx; B.vy -= (1 + e) * vn * ny; }
  wn[0] = nx; wn[1] = ny; return vn < 0 ? -vn : .001f;
}
static bool collideCirc(float cx, float cy, float r, float e, float &nx, float &ny) {
  nx = B.x - cx; ny = B.y - cy; float d = sqrtf(nx * nx + ny * ny), R = BALLR + r; if (d >= R || d == 0) return false;
  nx /= d; ny /= d; B.x = cx + nx * R; B.y = cy + ny * R; float vn = B.vx * nx + B.vy * ny; if (vn < 0) { B.vx -= (1 + e) * vn * nx; B.vy -= (1 + e) * vn * ny; } return true;
}
static void collideFlipper(Flip &f) {
  float dx = cosf(f.ang) * f.len, dy = sinf(f.ang) * f.len;
  float t = ((B.x - f.px) * dx + (B.y - f.py) * dy) / (f.len * f.len); t = t < 0 ? 0 : t > 1 ? 1 : t;
  float cx = f.px + dx * t, cy = f.py + dy * t, nx = B.x - cx, ny = B.y - cy, d = sqrtf(nx * nx + ny * ny), R = BALLR + f.r0 + (f.r1 - f.r0) * t;
  if (d >= R || d == 0) return; nx /= d; ny /= d; B.x = cx + nx * R; B.y = cy + ny * R;
  float rx = cx - f.px, ry = cy - f.py, fvx = -f.w * ry, fvy = f.w * rx;
  float vn = (B.vx - fvx) * nx + (B.vy - fvy) * ny;
  if (vn < 0) { float j = -1.28f * vn; B.vx += j * nx; B.vy += j * ny; if (fabsf(f.w) > 5 && j > 250) sparks(cx, cy, 3, 4, {255, 255, 255}, 35); }
}
static void rampDone() {
  addScore(5000); tone(880, 80); tone(1320, 120, 80); G.rampFlash = 1; progress("ramp");
  sparks(RPX[RPN - 1], RPY[RPN - 1], 4, 14, hexc(0xffb060), 50);
  if (G.jack) { G.jack = false; addScore(25000); say("JACKPOT!", 2.2f); sndJack(); lightShow(hexc(0xffd040), 2); G.shake = .4f; }
  else if (G.hadRamp && G.t - G.lastRampT < 5) { addScore(10000); say("COMBO!"); lightShow(hexc(0xffa040), 1.2f); sndMission(); }
  else say("WORMHOLE", 1.1f);
  G.hadRamp = true; G.lastRampT = G.t;
}
static void step(float h) {
  for (int s = 0; s < 2; s++) { Flip &f = FL[s]; bool pr = (s ? kR : kL) && G.state == ST_PLAY; float tg = pr ? f.up : f.rest; float sp = (pr ? 26 : 17) * h, old = f.ang;
    if (fabsf(tg - f.ang) <= sp) f.ang = tg; else f.ang += (tg > f.ang ? 1 : -1) * sp; f.w = (f.ang - old) / h; }
  if (G.holeCD > 0) G.holeCD -= h; if (G.rampCD > 0) G.rampCD -= h;
  if (B.mode == 2) { B.cap -= h; if (B.cap <= 0) { B.mode = 0; B.x = HOLEX + (frand() - .5f) * 2; B.y = HOLEY - 6; B.vx = (frand() - .5f) * 80; B.vy = -400; G.holeCD = .7f; tone(150, 200); sparks(HOLEX, HOLEY, 2, 18, hexc(0xc080ff), 60); G.shake = .15f; } return; }
  if (B.mode == 1) {
    float x, y, z; int i; rampAt(B.s, x, y, z, i); float ds = RPS[i + 1] - RPS[i]; if (ds <= 0) ds = 1;
    float a = GRAV * (RPY[i + 1] - RPY[i]) / ds - KZ * (RPZ[i + 1] - RPZ[i]) / ds; B.v += a * h; B.v *= 1 - .18f * h; B.s += B.v * h;
    if (B.s <= 0) { B.mode = 0; B.x = ENTRY_X; B.y = ENTRY_Y + 1.5f; B.vx = 0; B.vy = fabsf(B.v) * .9f; B.z = 0; G.rampCD = .3f; return; }
    if (B.s >= RPL) { float dx, dy; dir2(RPN - 2, dx, dy); B.mode = 0; B.x = RPX[RPN - 1]; B.y = RPY[RPN - 1]; B.vx = dx * B.v; B.vy = dy * B.v; B.dropZ = RPZ[RPN - 1]; rampDone(); return; }
    rampAt(B.s, B.x, B.y, B.z, i); return;
  }
  float py0 = B.y;
  B.vy += GRAV * h; float damp = 1 - .12f * h; B.vx *= damp; B.vy *= damp; B.x += B.vx * h; B.y += B.vy * h;
  for (int k = 0; k < NW; k++) { Wall &w = WALLS[k]; float imp = collideSegRaw(w.ax, w.ay, w.bx, w.by, w.rad, w.e, w.oneWay); if (!imp) continue;
    if (w.sling >= 0 && imp > 25) { int i = w.sling; if (G.slCD[i] <= 0) { B.vx += wn[0] * 175; B.vy += wn[1] * 175; G.sf[i] = .15f; G.slCD[i] = .12f; addScore(10); tone(500, 50); progress("sling"); sparks(B.x - wn[0] * 4, B.y - wn[1] * 4, 4, 8, hexc(0xffe080), 45); } } }
  for (int i = 0; i < 3; i++) { if (!G.drops[i]) continue; float imp = collideSegRaw(DROPS[i][0] - 4, DROPS[i][1], DROPS[i][0] + 4, DROPS[i][1], 1.5f, .4f);
    if (imp > 30) { G.drops[i] = 0; addScore(1500); tone(220, 110); sparks(DROPS[i][0], DROPS[i][1], 4, 10, hexc(0xff60c0), 40); progress("drop");
      if (!G.drops[0] && !G.drops[1] && !G.drops[2]) { addScore(5000); G.jack = true; G.kick = true; say("JACKPOT LIT", 2); lightShow(hexc(0xff40a0), 1.4f); G.dropT = 2; } } }
  float nx, ny;
  for (int i = 0; i < NPOST; i++) collideCirc(POSTS[i].x, POSTS[i].y, POSTS[i].r, .5f, nx, ny);
  if (B.x > 124) { if (B.y + BALLR > G.plY) { B.y = G.plY - BALLR; if (B.vy > 0) B.vy = -B.vy * .2f; if (fabsf(B.vy) < 8) B.vy = 0; } }
  for (int i = 0; i < 3; i++) { if (collideCirc(BUMPERS[i].x, BUMPERS[i].y, BRR, .5f, nx, ny)) { float vn = B.vx * nx + B.vy * ny; if (vn < 250) { B.vx += nx * (250 - vn); B.vy += ny * (250 - vn); }
      if (G.bf[i] < .05f) { addScore(100); tone(900, 60); progress("bump"); sparks(BUMPERS[i].x + nx * BRR, BUMPERS[i].y + ny * BRR, 5, 10, hexc(BUMPERS[i].c), 55); if (G.shake < .08f) G.shake = .08f; }
      G.bf[i] = .16f; G.skillOn = false; } }
  for (int s = 0; s < 2; s++) collideFlipper(FL[s]);
  for (int i = 0; i < 3; i++) { float d = hypotf(B.x - ROLL[i][0], B.y - ROLL[i][1]);
    if (d < 6 && !G.inRoll[i]) { G.inRoll[i] = 1; tone(1400, 40); addScore(500);
      if (G.skillOn && G.skill == i) { addScore(5000); say("SKILL SHOT!"); sndMission(); lightShow(hexc(0xffe040), 1); }
      G.skillOn = false; if (!G.lanes[i]) { G.lanes[i] = 1; progress("lane"); }
      if (G.lanes[0] && G.lanes[1] && G.lanes[2]) { memset(G.lanes, 0, 3); if (G.mult < 5) { G.mult++; char b[24]; snprintf(b, 24, "%dX MULTIPLIER", G.mult); say(b); lightShow(hexc(0xffa020), 1); } else { addScore(5000); say("MAX BONUS"); } }
    } else if (d > 9) G.inRoll[i] = 0; }
  const float inP[2][2] = {{22, 196}, {106, 196}}, outP[2][2] = {{10, 196}, {118, 196}};
  for (int i = 0; i < 2; i++) { float d = hypotf(B.x - inP[i][0], B.y - inP[i][1]); if (d < 5 && !G.inIn[i]) { G.inIn[i] = 1; addScore(1000); G.inl[i] = 1.5f; tone(1400, 40); } else if (d > 8) G.inIn[i] = 0;
    d = hypotf(B.x - outP[i][0], B.y - outP[i][1]); if (d < 5 && !G.inOut[i]) { G.inOut[i] = 1; addScore(2000); } else if (d > 8) G.inOut[i] = 0; }
  if (G.kick && B.x < 16 && B.y > 232 && B.y < 250) { B.x = 10; B.vx = 6; B.vy = -650; G.kick = false; G.kickF = .5f; tone(120, 200); say("KICKBACK"); sparks(10, 244, 2, 16, hexc(0xffe060), 60); G.shake = .2f; }
  if (G.rampCD <= 0 && B.vy < 0 && py0 > ENTRY_Y && B.y <= ENTRY_Y && fabsf(B.x - ENTRY_X) < 6) { B.mode = 1; B.s = .5f; B.v = fmaxf(0, -B.vy * .97f); spinV = fminf(60, B.v * .09f); tone(300, 250); G.skillOn = false; return; }
  if (G.holeCD <= 0 && hypotf(B.x - HOLEX, B.y - HOLEY) < 4.5f && hypotf(B.vx, B.vy) < 650) { B.mode = 2; B.cap = 1.4f; B.x = HOLEX; B.y = HOLEY; B.vx = B.vy = 0; tone(300, 500);
    addScore(2500); say("BLACK HOLE"); G.skillOn = false; progress("hole"); lightShow(hexc(0xa060ff), 1); }
  float sp = hypotf(B.vx, B.vy); if (sp > 950) { B.vx *= 950 / sp; B.vy *= 950 / sp; }
  if (!isfinite(B.x) || !isfinite(B.y) || B.x < 0 || B.x > 140 || B.y < -10) serve();
}
static bool inLaneResting() { return B.mode == 0 && B.x > 124 && B.y > G.plY - BALLR - 2 && B.live; }

static bool fPrev = false, lPrev = false, rPrev = false, chargeLock = false; static float acc = 0;
static void update(float dt) {
  G.t += dt; if (G.msgT > 0) G.msgT -= dt;
  for (int i = 0; i < 3; i++) G.bf[i] = fmaxf(0, G.bf[i] - dt);
  for (int i = 0; i < 2; i++) { G.sf[i] = fmaxf(0, G.sf[i] - dt); G.slCD[i] -= dt; G.flash[i] = fmaxf(0, G.flash[i] - dt); G.inl[i] = fmaxf(0, G.inl[i] - dt); }
  G.rampFlash = fmaxf(0, G.rampFlash - dt); G.show = fmaxf(0, G.show - dt); G.shake = fmaxf(0, G.shake - dt); G.kickF = fmaxf(0, G.kickF - dt);
  if (G.show > 0 && frand() < dt * 6) G.flash[(int)(frand() * 2) & 1] = .15f;
  if (G.dropT > 0) { G.dropT -= dt; if (G.dropT <= 0) { bool ov = false; for (int i = 0; i < 3; i++) if (fabsf(B.x - DROPS[i][0]) < 9 && fabsf(B.y - DROPS[i][1]) < 7) ov = true; if (ov) G.dropT = .3f; else for (int i = 0; i < 3; i++) G.drops[i] = 1; } }
  for (int i = 0; i < 3; i++) { float t = G.drops[i] ? 6 : 0; G.dropH[i] += (t - G.dropH[i]) * fminf(1, dt * 18); }
  spinA += spinV * dt; spinAcc += spinV * dt; while (spinAcc > 3.14159f) { spinAcc -= 3.14159f; if (G.state == ST_PLAY) { addScore(100); tone(2200, 15); progress("spin"); } }
  spinV *= powf(.25f, dt); if (spinV < .6f) spinV = 0;
  for (int i = np - 1; i >= 0; i--) { Part &p = parts[i]; p.l -= dt; if (p.l <= 0) { parts[i] = parts[--np]; continue; } p.vy += 60 * dt; p.x += p.vx * dt; p.y += p.vy * dt; p.vx *= 1 - 2 * dt; p.vy *= 1 - 2 * dt; }
  if (B.dropZ > 0) B.dropZ = fmaxf(0, B.dropZ - dt * 30);
  bool F = kF;
  if (G.state != ST_PLAY) { if (F && !fPrev) { newGame(); chargeLock = true; } fPrev = F; lPrev = kL; rPrev = kR; for (int s = 0; s < 2; s++) { FL[s].ang = FL[s].rest; FL[s].w = 0; } return; }
  if (G.paused) { fPrev = F; return; }
  if (kL && !lPrev) { tone(140, 40); uint8_t t = G.lanes[0]; G.lanes[0] = G.lanes[1]; G.lanes[1] = G.lanes[2]; G.lanes[2] = t; }
  if (kR && !rPrev) { tone(140, 40); uint8_t t = G.lanes[2]; G.lanes[2] = G.lanes[1]; G.lanes[1] = G.lanes[0]; G.lanes[0] = t; }
  lPrev = kL; rPrev = kR;
  if (!F) chargeLock = false;
  if (F && !chargeLock && inLaneResting()) { float old = G.charge; G.charge = fminf(1, G.charge + dt / 1.1f); if ((int)(G.charge * 12) != (int)(old * 12)) tone(200 + G.charge * 500, 25); }
  if (!F && fPrev && G.charge > 0) { if (inLaneResting()) { B.vy = -(300 + G.charge * 600) - frand() * 8; tone(200 + G.charge * 400, 180); sparks(130, G.plY, 2, 8, {255, 255, 255}, 30); if (!G.launched) { G.launched = true; G.save = 6; } } G.charge = 0; }
  if (!F && G.charge > 0 && !inLaneResting()) G.charge = 0;
  fPrev = F; G.plY = PL_REST + G.charge * 10;
  if (G.save > 0 && B.x < 124) G.save -= dt;
  if (B.live) {
    acc += dt; const float h = 1.f / 720; int n = 0; while (acc >= h && n < 40) { step(h); acc -= h; n++; } if (n >= 40) acc = 0;
    float sp = hypotf(B.vx, B.vy);
    if (B.mode == 0 && B.x < 124 && sp < 10) G.stuckT += dt; else G.stuckT = 0;
    if (G.stuckT > 2.5f) { B.vy = -220; B.vx = (frand() - .5f) * 120; G.stuckT = 0; }
    if (B.mode == 0 && B.y > 296) { B.live = false;
      if (G.save > 0) { say("BALL SAVED"); G.serveT = .8f; G.saveRe = true; }
      else { tone(400, 500); G.ballNo++; if (G.ballNo > 3) { G.state = ST_OVER; if (G.score > hiScore) { hiScore = G.score; prefs.putUInt("hi", hiScore); } say("GAME OVER", 3); }
        else { char b[12]; snprintf(b, 12, "BALL %d", G.ballNo); say(b); G.serveT = 1.2f; G.saveRe = false; } } }
  } else if (G.serveT > 0) { G.serveT -= dt; if (G.serveT <= 0) { int km = G.saveRe ? G.mult : 1; serve(); G.mult = km; if (G.saveRe) { G.launched = true; G.save = 0; } } }
}

// ---------- dynamic rendering ----------
static bool blink(float r) { return ((int)(G.t * r)) % 2 == 0; }
static float pp[40][2];
static void lamp(int n, Col c, float gr = 7, float a = .85f) { polyW(TF, pp, n, 0, c, 255); float sx = 0, sy = 0; for (int i = 0; i < n; i++) { sx += pp[i][0]; sy += pp[i][1]; } V3 q = P(sx / n, sy / n); glow(TF, q.x, q.y, gr, c, a); }
static void drawFlipper(Flip &f) {
  float pts[18][2]; float dx = cosf(f.ang), dy = sinf(f.ang); int k = 0;
  for (int i = 0; i <= 8; i++) { float a = f.ang + 1.5708f + i / 8.f * 3.14159f; pts[k][0] = f.px + cosf(a) * f.r0; pts[k][1] = f.py + sinf(a) * f.r0; k++; }
  float tx = f.px + dx * f.len, ty = f.py + dy * f.len;
  for (int i = 0; i <= 8; i++) { float a = f.ang - 1.5708f + i / 8.f * 3.14159f; pts[k][0] = tx + cosf(a) * f.r1; pts[k][1] = ty + sinf(a) * f.r1; k++; }
  float sh[18][2]; for (int i = 0; i < 18; i++) { sh[i][0] = pts[i][0] + 1.2f; sh[i][1] = pts[i][1] + 1.5f; } polyW(TF, sh, 18, 0, {0, 0, 0}, 115);
  extrude(TF, pts, 18, 5, hexc(0x5a0f22), hexc(0xf2f4fa), 1, hexc(0xe8204a), 1);
  V3 pv = P(f.px, f.py, 5.2f); glow(TF, pv.x, pv.y, 1.6f, {200, 16, 46}, 1.2f);
  if (fabsf(f.w) > 3) { V3 q = P(tx, ty, 5); glow(TF, q.x, q.y, 6, hexc(0xff6080), .5f); }
}
static void drawBall() {
  if (!B.live) return;
  float z = B.mode == 1 ? B.z : B.dropZ, shz = B.mode == 1 ? B.z : 0;
  V3 sh = P(B.x + 1.6f + z * .15f, B.y + 2 + z * .25f, shz);
  { float e[16][2]; for (int i = 0; i < 16; i++) { float t = i / 16.f * 6.2831853f; e[i][0] = sh.x + cosf(t) * BALLR * sh.k * 1.05f; e[i][1] = sh.y + sinf(t) * BALLR * sh.k * .85f; }
    float xs[16], ys[16]; for (int i = 0; i < 16; i++) { xs[i] = e[i][0]; ys[i] = e[i][1]; } fillPoly(TF, xs, ys, 16, {0, 0, 0}, 128); }
  float zz = z + BALLR; float alpha = 1; if (B.mode == 2) { zz = BALLR * fmaxf(.2f, B.cap / 1.4f) - 1; alpha = .4f + .6f * fminf(1, B.cap / 1.4f); }
  V3 p = P(B.x, B.y, zz); float r = BALLR * p.k;
  bool warm = G.bf[0] > 0 || G.bf[1] > 0 || G.bf[2] > 0 || G.sf[0] > 0 || G.sf[1] > 0 || G.show > 0;
  Col wc = G.show > 0 ? G.showCol : Col{255, 170, 80};
  const float Lx = -.45f, Ly = -.55f, Lz = .70f;
  for (int y = (int)(p.y - r - 1); y <= (int)(p.y + r + 1); y++) for (int x = (int)(p.x - r - 1); x <= (int)(p.x + r + 1); x++) {
    float dx = (x + .5f - p.x) / r, dy = (y + .5f - p.y) / r, d2 = dx * dx + dy * dy; if (d2 >= 1.15f) continue;
    float d = sqrtf(d2); float cov = fminf(1, fmaxf(0, (1 - d) * r + .5f)); if (cov <= 0) continue;
    float nz = sqrtf(fmaxf(0, 1 - fminf(d2, 1)));
    float dif = fmaxf(0, dx * Lx + dy * Ly + nz * Lz);
    float hx = Lx, hy = Ly, hz = Lz + 1; float hl = sqrtf(hx * hx + hy * hy + hz * hz); float spc = fmaxf(0, (dx * hx + dy * hy + nz * hz) / hl); spc = powf(spc, 24);
    float base = 18 + dif * 150; float rim = (1 - nz);
    float R = base + spc * 255, Gc = base + 6 + spc * 255, Bc = base + 16 + spc * 255;
    if (dy > 0) { R += 80 * dy * rim * 1.2f; Gc += 140 * dy * rim * 1.2f; Bc += 255 * dy * rim * 1.2f; }
    if (warm && dy < 0 && dx < 0) { float f = rim * .8f; R += wc.r * f; Gc += wc.g * f; Bc += wc.b * f; }
    if (B.mode == 1 && dy < 0 && dx > 0) { float f = rim * .7f; R += 255 * f; Gc += 160 * f; Bc += 60 * f; }
    bpx(TF, x, y, {(int)R, (int)Gc, (int)Bc}, (int)(255 * cov * alpha));
  }
  if (ntr < 8) { trail[ntr][0] = p.x; trail[ntr][1] = p.y; trail[ntr][2] = r; ntr++; } else { memmove(trail[0], trail[1], sizeof(float) * 3 * 7); trail[7][0] = p.x; trail[7][1] = p.y; trail[7][2] = r; }
}
static void drawTrail() {
  float sp = B.mode == 1 ? fabsf(B.v) : hypotf(B.vx, B.vy); if (sp < 260 || !B.live) { if (ntr > 0) ntr--; }
  for (int i = 0; i < ntr - 1; i++) { float a = (i + 1.f) / ntr; glow(TF, trail[i][0], trail[i][1], trail[i][2] * 1.6f, {140, 190, 255}, a * .3f * fminf(1, sp / 600)); }
}
static void drawPlunger() {
  float y = G.plY; V3 a = P(127, y, 2), b = P(133, y, 2); float k = a.k; const float bot = 290;
  float px = 0, py = 0; for (int i = 0; i <= 8; i++) { float yy = y + 1 + (bot - y - 1) * i / 8; V3 q = P(i % 2 ? 133 : 127, yy, 2); if (i) line(TF, px, py, q.x, q.y, hexc(0x9aa6c0), 255, .7f); px = q.x; py = q.y; }
  { float xs[4] = {a.x, b.x, b.x, a.x}, ys[4] = {a.y - k, b.y - k, b.y + k, a.y + k}; fillPoly(TF, xs, ys, 4, hexc(0xc0c8d8), 255); }
  { float xs[4] = {a.x, b.x, b.x, a.x}, ys[4] = {a.y - 2 * k, b.y - 2 * k, b.y - .6f * k, a.y - .6f * k}; fillPoly(TF, xs, ys, 4, hexc(0xe02040), 255); }
  if (G.charge > 0) { V3 q = P(130, y, 2); glow(TF, q.x, q.y, 8, hsl(120 - G.charge * 120, 1, .55f), .5f + G.charge * .5f); }
}
static void drawSpinner() {
  float x = ENTRY_X, y = ENTRY_Y - 3, zc = 6, cs = cosf(spinA), sn = sinf(spinA); float d1 = 2.8f * cs, d2 = 2.8f * sn;
  lineW(TF, x - 5.5f, y, 0, x - 5.5f, y, zc + 1, hexc(0x6a7090), 255, .6f); lineW(TF, x - 5.5f, y, zc + 1, x + 5.5f, y, zc + 1, hexc(0x6a7090), 255, .6f); lineW(TF, x + 5.5f, y, zc + 1, x + 5.5f, y, 0, hexc(0x6a7090), 255, .6f);
  V3 q[4] = {P(x - 4.5f, y + d1, zc + d2), P(x + 4.5f, y + d1, zc + d2), P(x + 4.5f, y - d1, zc - d2), P(x - 4.5f, y - d1, zc - d2)};
  float xs[4], ys[4]; for (int i = 0; i < 4; i++) { xs[i] = q[i].x; ys[i] = q[i].y; } float l = fabsf(sn);
  fillPoly(TF, xs, ys, 4, {(int)(150 + l * 100), (int)(155 + l * 100), (int)(170 + l * 85)}, 255);
  if (spinV > 4) { V3 c = P(x, y, zc); glow(TF, c.x, c.y, 7, {255, 160, 60}, fminf(.8f, spinV / 40)); }
}
static void drawDrops() {
  for (int i = 0; i < 3; i++) { float h = G.dropH[i]; const float bx[4][2] = {{DROPS[i][0] - 4, DROPS[i][1] - 1.3f}, {DROPS[i][0] + 4, DROPS[i][1] - 1.3f}, {DROPS[i][0] + 4, DROPS[i][1] + 1.3f}, {DROPS[i][0] - 4, DROPS[i][1] + 1.3f}};
    extrude(TF, bx, 4, fmaxf(.3f, h), hexc(0x801850), h > 2 ? hexc(0xff80d0) : hexc(0x3a1030), 1, hexc(0xffd0f0), .4f);
    if (h > 2 && blink(2 + i) && G.show <= 0) { V3 q = P(DROPS[i][0], DROPS[i][1] + 1.3f, h * .6f); glow(TF, q.x, q.y, 5, hexc(0xff40b0), .35f); } }
}
static void drawRampLights() {
  bool lit = G.jack; float sp = lit ? 55 : 22, gap = lit ? 7 : 13; float off = fmodf(G.t * sp, gap);
  Col c = lit ? (blink(8) ? Col{255, 255, 255} : hexc(0xffd040)) : Col{255, 160, 60};
  for (float s = off; s < RPL; s += gap) { float x, y, z; int id; rampAt(s, x, y, z, id); V3 q = P(x, y, z + 4.2f); bpx(TF, (int)q.x, (int)q.y, c, 255); glow(TF, q.x, q.y, 3.5f + G.rampFlash * 4, c, .5f + G.rampFlash * .5f); }
}
static void box(const char *s, float y, Col c) {
  int sc = strlen(s) > 9 ? 1 : 2; int w = strlen(s) * 4 * sc + 8; int x0 = W / 2 - w / 2;
  for (int yy = (int)y - 4; yy < y + 5 * sc + 4; yy++) for (int x = x0; x < x0 + w; x++) bpx(TF, x, yy, {0, 0, 10}, 184);
  for (int x = x0; x < x0 + w; x++) { bpx(TF, x, (int)y - 4, c, 255); bpx(TF, x, (int)(y + 5 * sc + 3), c, 255); }
  txtS(TF, s, W / 2, y, sc, c, 1);
}
static void render() {
  bool att = G.state != ST_PLAY; float T = G.t;
  memcpy(fb, bgb, sizeof(fb));
  for (int i = 0; i < NST; i++) { float a = .5f + .5f * sinf(T * 2 + STARS[i].p); glow(TF, STARS[i].x, STARS[i].y, 1.6f, {207, 224, 255}, a * .6f); }
  // crack pulse
  { float wave = T * (att ? 60 : 40); V3 q0 = P(HOLEX, HOLEY);
    for (int k = 0; k < 18; k++) { float px = q0.x, py = q0.y; for (int s = 0; s < 16; s++) { float ph = fmodf(CR[k].d[s] - wave, 140); if (ph < 0) ph += 140; float a = powf(fmaxf(0, cosf(ph / 140 * 6.2831853f)), 6) * .9f;
        if (a > .05f) { float dx = CR[k].x[s] - px, dy = CR[k].y[s] - py; int n = (int)(fmaxf(fabsf(dx), fabsf(dy))) + 1; for (int j = 0; j <= n; j++) { float t = (float)j / n; int x = (int)(px + dx * t), y = (int)(py + dy * t); addpx(TF, x, y, (int)(120 * a), (int)(190 * a), (int)(255 * a)); } }
        px = CR[k].x[s]; py = CR[k].y[s]; } } }
  bool showOn = G.show > 0 && blink(10); int n;
  int chase = att ? (int)(T * 14) : (int)(T * (G.jack ? 18 : 8));
  for (int i = 0; i < 14; i++) { bool on = showOn || (((i - chase) % 14 + 14) % 14) < 4; if (on) { n = circPts(pp, RING[i][0], RING[i][1], 1.7f, 10); lamp(n, showOn ? G.showCol : hsl(T * 80 + i * 26, 1, .65f), 5); } }
  { V3 q = P(HOLEX, HOLEY); bool cap = B.mode == 2; float rot = T * (cap ? 9 : 3);
    for (int k = 0; k < 3; k++) { Col c = hsl(270 + k * 30, 1, .6f + k * .08f); float rr = 5.6f + k * .9f; float a0 = rot + k * 2.1f; float ppx = 0, ppy = 0;
      for (int j = 0; j <= 10; j++) { float a = a0 + j * .22f; float x = q.x + cosf(a) * rr, y = q.y + sinf(a) * rr * .82f; if (j) line(TF, ppx, ppy, x, y, c, cap ? 240 : 140, .8f); ppx = x; ppy = y; } }
    glow(TF, q.x, q.y, cap ? 16 : 10, {150, 80, 255}, cap ? .8f : .35f + .15f * sinf(T * 3)); }
  for (int i = 0; i < 3; i++) if (showOn || (att ? ((int)(T * 6) % 3 == i) : (G.lanes[i] || (G.skillOn && G.skill == i && blink(8))))) { n = circPts(pp, L_LANE[i][0], L_LANE[i][1], 3, 14); lamp(n, hexc(0xffe040)); }
  for (int i = 0; i < 4; i++) if (showOn || (att ? ((int)(T * 5) % 4 == i) : G.mult >= i + 2)) { n = circPts(pp, L_MULT[i][0], L_MULT[i][1], 2.6f, 12); lamp(n, hexc(0xffa020), 5); }
  for (int i = 0; i < 3; i++) if (showOn || (att ? blink(3) : !G.drops[i])) { n = circPts(pp, L_DROP[i][0], L_DROP[i][1], 2.2f, 12); lamp(n, hexc(0xff50c0), 5); }
  for (int k = 0; k < 2; k++) if (showOn || (G.jack && blink(8)) || (!att && ((int)(T * (G.jack ? 10 : 4)) % 2 == k)) || (att && blink(2))) { n = arrowPts(pp, L_RAMP[k][0], L_RAMP[k][1], -1.5708f, 3.6f); lamp(n, G.jack ? hexc(0xffd040) : hexc(0xff9a40), 6); }
  for (int i = 0; i < 2; i++) { if ((G.inl[i] > 0 && blink(6)) || showOn) { n = circPts(pp, L_INL[i][0], L_INL[i][1], 2.4f, 12); lamp(n, hexc(0x40ff90), 5); } if (showOn) { n = circPts(pp, L_OUTL[i][0], L_OUTL[i][1], 2.4f, 12); lamp(n, hexc(0xff4040), 5); } }
  if ((G.kick && !att) || G.kickF > 0) { n = arrowPts(pp, L_KICK[0], L_KICK[1], -1.5708f, 3.4f); lamp(n, hexc(0xffe040), 6); }
  if ((G.jack && blink(5)) || showOn || (att && blink(1))) { n = starPts(pp, L_JACK[0], L_JACK[1], 5); lamp(n, hexc(0xff4090), 10); }
  if ((G.save > 0 && blink(G.save < 2 ? 10 : 4)) || (att && blink(1))) { n = circPts(pp, L_SAVE[0], L_SAVE[1], 3, 14); lamp(n, hexc(0xff3030), 8); }
  for (int i = 0; i < 3; i++) { bool on = G.bf[i] > 0 || showOn || (att && ((int)(T * 3) % 3 == i)); V3 t = P(BUMPERS[i].x, BUMPERS[i].y, 7); Col c = hexc(BUMPERS[i].c);
    if (on) { glow(TF, t.x, t.y, BRR * t.k * 2.6f, c, .95f); glow(TF, t.x, t.y, BRR * t.k * 1.1f, {255, 255, 255}, .6f); } else glow(TF, t.x, t.y, BRR * t.k * 1.5f, c, .22f); }
  for (int s = 0; s < 2; s++) if (G.sf[s] > 0) { V3 a = P(SLINGS[s][0][0], SLINGS[s][0][1], 6), b = P(SLINGS[s][2][0], SLINGS[s][2][1], 6); line(TF, a.x, a.y, b.x, b.y, hexc(0xfff6a0), 255, 1.4f); glow(TF, (a.x + b.x) / 2, (a.y + b.y) / 2, 13, hexc(0xffd040), .9f); }
  for (int i = 0; i < NGI; i++) { V3 q = P(GI[i][0], GI[i][1], 8); float base = .28f + .12f * sinf(T * 2 + i * .7f); glow(TF, q.x, q.y, showOn ? 7 : 4, showOn ? G.showCol : hexc(0xffcf90), showOn ? .8f : base); }
  { const float fl[2][2] = {{40, 22}, {88, 22}}; const uint32_t fc[2] = {0xff3050, 0x3080ff};
    for (int i = 0; i < 2; i++) { V3 q = P(fl[i][0], fl[i][1], 5); float f = G.flash[i]; glow(TF, q.x, q.y, 3 + f * 60, hexc(fc[i]), .4f + f * 2); if (f > 0) glow(TF, q.x, q.y, 4, {255, 255, 255}, f * 3); } }
  drawDrops(); drawPlunger(); drawSpinner();
  bool behind = B.live && B.mode == 0 && B.y > 252 && B.x < 124;
  drawFlipper(FL[0]); drawFlipper(FL[1]);
  if (behind) drawBall();
  blitOver(TA);
  if (behind) { drawFlipper(FL[0]); drawFlipper(FL[1]); }
  if (!behind && B.mode != 1) drawBall();
  blitOver(TR); drawRampLights();
  if (B.mode == 1) drawBall();
  drawTrail();
  for (int i = 0; i < 12; i++) { float x0 = 8 + i * 3.4f, y0 = 266 + i * .75f; const float q[4][2] = {{x0, y0}, {x0 + 2.6f, y0 + .55f}, {x0 + 2.6f, y0 + 4.6f}, {x0, y0 + 4}}; bool on = G.charge > i / 12.f + .001f; float hue = 120 - i * 10;
    if (on) { Col c = hsl(hue, 1, (i == 11 && blink(10)) ? .82f : .58f); polyW(TF, q, 4, 4.2f, c, 255); V3 g = P(x0 + 1.3f, y0 + 2.3f, 4.2f); glow(TF, g.x, g.y, 6, hsl(hue, 1, .55f), .8f); } else polyW(TF, q, 4, 4.2f, hexc(0x232a52), 255); }
  { V3 q = P(102, 266, 4); txt(TF, "BALL", q.x, q.y - 3, 1, hexc(0x7f8fd8), 1); char b[4]; snprintf(b, 4, "%d", G.ballNo > 3 ? 3 : G.ballNo); txt(TF, att ? "-" : b, q.x, q.y + 3, 1, hexc(0xffe040), 1); }
  for (int i = 0; i < np; i++) { float a = fminf(1, parts[i].l * 3); bpx(TF, (int)parts[i].x, (int)parts[i].y, parts[i].c, (int)(255 * a)); glow(TF, parts[i].x, parts[i].y, 2.2f, parts[i].c, a * .5f); }
  // HUD
  for (int y = 0; y < HUD; y++) { float t = (float)y / HUD; uint16_t c = rgb(20 - 15 * t, 25 - 19 * t, 54 - 41 * t); for (int x = 0; x < W; x++) fb[y * W + x] = c; }
  { Col c = (G.show > 0 && blink(10)) ? G.showCol : hexc(0x3346a0); for (int x = 0; x < W; x++) bpx(TF, x, HUD - 1, c, 255); }
  char sc[16]; snprintf(sc, 16, "%lu", (unsigned long)(G.state == ST_ATTRACT ? hiScore : G.score));
  txt(TF, sc, W - 3, 2, 2, hexc(0xbff0ff), 2);
  if (G.state == ST_ATTRACT) txt(TF, "HI", 3, 3, 1, hexc(0x7f8fd8)); else { char m[6]; snprintf(m, 6, "x%d", G.mult); txt(TF, m, 3, 3, 1, G.mult > 1 ? hexc(0xffa020) : hexc(0x7f8fd8)); }
  char ml[28];
  if (att) { if (G.state == ST_OVER) snprintf(ml, 28, "HI %lu", (unsigned long)hiScore); else strcpy(ml, "NEBULA PINBALL"); }
  else if (!strcmp(MISSIONS[G.mission].k, "hole")) strcpy(ml, "ENTER BLACK HOLE"); else snprintf(ml, 28, "%s LEFT %d", MISSIONS[G.mission].t, G.mc);
  txt(TF, ml, W / 2, 15, 1, hexc(0xff9ae0), 1);
  if (G.state == ST_ATTRACT) { box("NEBULA", 82, hexc(0x9fb4ff)); if (blink(2)) { char b[20]; snprintf(b, 20, "HOLD FIRE: %c", MAPK[orient][2]); txtS(TF, b, W / 2, 104, 1, {255, 255, 255}, 1); } txtS(TF, "R: ROTATE  M: MUTE", W / 2, 116, 1, hexc(0x8090c0), 1); }
  if (G.state == ST_OVER) { box("GAME OVER", 82, hexc(0xff5070)); if (blink(2)) txtS(TF, "FIRE = NEW GAME", W / 2, 104, 1, {255, 255, 255}, 1); }
  if (G.state == ST_PLAY && G.msgT > 0 && (G.msgT > 1 || blink(8))) box(G.msg, 92, hexc(0xffe040));
  if (G.paused) box("PAUSED", 92, {255, 255, 255});
}

// ---------- setup / loop ----------
static uint32_t lastUs;
void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5.Speaker.setVolume(90);
  prefs.begin("nebpin", false); hiScore = prefs.getUInt("hi", 0); orient = prefs.getUChar("ori", 0) ? 1 : 0;
  applyOrient(); M5.Display.setSwapBytes(true); M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextColor(TFT_WHITE); M5.Display.drawString("Loading...", 30, 110);
  initProj();
  for (int i = 0; i <= 28; i++) { float t = i / 28.f * 3.14159265f; ARC[i][0] = 70 + 66 * cosf(t); ARC[i][1] = 70 - 66 * sinf(t); }
  for (int i = 0; i < 28; i++) { wall(ARC[i][0], ARC[i][1], ARC[i + 1][0], ARC[i + 1][1], 9, 2); WALLS[NW - 1].outer = 1; }
  wall(4, 70, 4, 294, 9, 2); WALLS[NW - 1].outer = 1; wall(136, 70, 136, 294, 9, 2); WALLS[NW - 1].outer = 1;
  wall(124, 92, 124, 294, 6);
  wall(124, 92, 136, 80, 3); WALLS[NW - 1].oneWay = 1; WALLS[NW - 1].gate = 1;
  wall(16, 176, 16, 214, 6); wall(16, 214, 36, 238, 6); wall(112, 176, 112, 214, 6); wall(112, 214, 92, 238, 6);
  for (int s = 0; s < 2; s++) { wall(SLINGS[s][0][0], SLINGS[s][0][1], SLINGS[s][2][0], SLINGS[s][2][1], 6); WALLS[NW - 1].e = .5f; WALLS[NW - 1].sling = s;
    wall(SLINGS[s][0][0], SLINGS[s][0][1], SLINGS[s][1][0], SLINGS[s][1][1]); WALLS[NW - 1].hide = 1; wall(SLINGS[s][1][0], SLINGS[s][1][1], SLINGS[s][2][0], SLINGS[s][2][1]); WALLS[NW - 1].hide = 1; }
  for (int x = 40; x <= 88; x += 16) { wall(x, 22, x, 34, 5); WALLS[NW - 1].rad = 1.6f; WALLS[NW - 1].post = 1; }
  for (int i = 0; i < 14; i++) { float t = i / 14.f * 6.2831853f; RING[i][0] = 64 + cosf(t) * 11; RING[i][1] = 166 + sinf(t) * 11; }
  NGI = 0; for (int i = 2; i < 27; i += 3) { GI[NGI][0] = 70 + 62 * cosf(i / 28.f * 3.14159f); GI[NGI][1] = 70 - 62 * sinf(i / 28.f * 3.14159f); NGI++; }
  for (int y = 96; y <= 176; y += 20) { GI[NGI][0] = 7; GI[NGI][1] = y; NGI++; } for (int y = 100; y <= 150; y += 25) { GI[NGI][0] = 121; GI[NGI][1] = y; NGI++; }
  buildRamp();
  buildStatic();
  serve();
  lastUs = micros();
}
void loop() {
  M5Cardputer.update();
  auto &kb = M5Cardputer.Keyboard;
  static bool rPrevK = false, mPrevK = false, ePrevK = false;
  bool rk = kb.isKeyPressed('r'), mk = kb.isKeyPressed('m'), ek = kb.keysState().enter;
  if (rk && !rPrevK) { orient ^= 1; applyOrient(); prefs.putUChar("ori", orient); }
  if (mk && !mPrevK) { muted = !muted; if (muted) M5.Speaker.stop(); }
  if (ek && !ePrevK && G.state == ST_PLAY) G.paused = !G.paused;
  rPrevK = rk; mPrevK = mk; ePrevK = ek;
  kL = kb.isKeyPressed(MAPK[orient][0]); kR = kb.isKeyPressed(MAPK[orient][1]); kF = kb.isKeyPressed(MAPK[orient][2]) || kb.keysState().space || M5.BtnA.isPressed();
  uint32_t now = micros(); float dt = (now - lastUs) / 1e6f; lastUs = now; if (dt > .05f) dt = .05f;
  update(dt); soundTick();
  render();
  float sk = G.shake > 0 ? G.shake * 8 : 0; int ox = sk ? (int)((frand() - .5f) * sk) : 0, oy = sk ? (int)((frand() - .5f) * sk) : 0;
  M5.Display.startWrite();
  if (ox || oy) { M5.Display.setClipRect(0, HUD, W, H - HUD); M5.Display.pushImage(ox, oy, W, H, fb); M5.Display.clearClipRect(); M5.Display.pushImage(0, 0, W, HUD, fb); }
  else M5.Display.pushImage(0, 0, W, H, fb);
  M5.Display.endWrite();
}
