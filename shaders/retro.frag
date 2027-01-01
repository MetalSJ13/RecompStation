#version 440
// Library "Still" background patterns, approved 2026-11-27 (design canvas
// "RecompStation retro backgrounds", option B): CRT glow, dithered sunset (removed
// 2026-12-31: backgrounds follow the accent), pixel starfield and circuit
// board. Drawn by RetroBackground.qml into a
// cached layer, so it runs only when the size, the colors or the pattern
// change, never while the Library scrolls.
//   pattern 0 = the gradient (dithered), 1 = CRT glow, 3 = pixel starfield,
//   4 = circuit board (2 was the dithered sunset), 5 = overworld map,
//   6 = attract mode, 7 = high scores.
// Sizes are in logical pixels (times `pixel`, the screen's pixel ratio), so
// the patterns look the same on every screen.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 resolution;     // rendered size in device pixels
    float pattern;
    float pixel;         // device pixels per logical pixel
    vec4 accent;
    vec4 topColor;
    vec4 bottomColor;
    vec4 midColor;
    float lightMode;     // 1 in Light mode
};

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// 4x4 ordered dither threshold, 0..1.
float bayer4(vec2 c) {
    const float m[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0,
                                  3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 i = ivec2(mod(c, 4.0));
    return (m[i.x + i.y * 4] + 0.5) / 16.0;
}

// Defined further down, with the game-screen patterns.
float artScale(vec2 logical);
vec3 tubeCorners(vec3 c, vec2 a, vec2 WH);

vec3 crtGlow(vec2 uv, vec2 p, float px, float aspect) {
    // The whole window is the screen of an old tube television: a soft glow
    // in the middle, corners that fall off like curved glass, fine
    // scanlines and a faint phosphor stripe. (A smaller tube drawn inside
    // the window looked like a frame around nothing; changed 2026-11-27.)
    vec2 c = (uv - 0.5) * vec2(aspect, 1.0);
    bool lightPage = lightMode > 0.5;
    // In Light the tube is lit from within with a faint accent tint, and its
    // corners, scanlines and phosphor stripes are much gentler: the full
    // darkening made a light page look grey and dirty (user, 2026-12-31).
    vec3 col = lightPage ? mix(bottomColor.rgb, accent.rgb, 0.07 * exp(-dot(c, c) * 2.5))
                         : bottomColor.rgb * 0.95 + accent.rgb * 0.20 * exp(-dot(c, c) * 2.2);
    vec2 halfSize = vec2(0.5 * aspect, 0.5);
    float r = 0.08;
    vec2 q = abs(c) - halfSize + r;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    col *= mix(lightPage ? 0.90 : 0.45, 1.0, smoothstep(0.0, 0.18, -d));
    float column = mod(floor(p.x / px), 3.0);
    vec3 phosphor = column < 1.0 ? vec3(1.06, 0.97, 0.97)
                  : column < 2.0 ? vec3(0.97, 1.06, 0.97) : vec3(0.97, 0.97, 1.06);
    col *= lightPage ? mix(vec3(1.0), phosphor, 0.3) : phosphor;
    // Scanlines every third art pixel (about six screen points at 1080p), as
    // High scores draws them, so they show on large screens too; then the
    // tube's rounded corners (user, 2027-01-01: make CRT glow pop like High
    // scores). A small preview gets an even tint instead of lines.
    vec2 logical = resolution / px;
    float ap = artScale(logical);
    vec2 a = floor(p / px / ap);
    if (ap >= 1.0)
        col *= mod(a.y, 3.0) < 1.0 ? (lightPage ? 0.97 : 0.75) : 1.0;
    else
        col *= lightPage ? 0.99 : 0.92;
    return tubeCorners(col, a, floor(logical / ap));
}

vec3 starLayer(vec2 p, float px, float size, float blocks, float seed) {
    vec2 lp = p / px;
    vec2 cellId = floor(lp / size);
    if (hash(cellId + seed) > 0.55)
        return vec3(0.0);
    vec2 pos = floor(vec2(hash(cellId + seed + 1.3), hash(cellId + seed + 2.7)) * (size - 8.0) + 4.0);
    vec2 d = floor(lp - cellId * size) - pos;
    if (d.x < 0.0 || d.y < 0.0 || d.x >= blocks || d.y >= blocks)
        return vec3(0.0);
    float brightness = 0.45 + 0.55 * hash(cellId + seed + 3.1);
    vec3 tint = hash(cellId + seed + 4.9) > 0.72 ? mix(accent.rgb, vec3(1.0), 0.35) : vec3(0.92, 0.94, 1.0);
    return tint * brightness;
}

vec3 pixelStarfield(vec2 uv, vec2 p, float px) {
    vec3 col = mix(topColor.rgb * 0.5, bottomColor.rgb * 0.45, uv.y);
    col += starLayer(p, px, 29.0, 1.0, 0.0) * 0.7;
    col += starLayer(p, px, 61.0, 2.0, 17.0);
    col += starLayer(p, px, 127.0, 3.0, 43.0);
    return col;
}

vec3 circuitBoard(vec2 uv, vec2 p, float px) {
    vec3 col = mix(topColor.rgb * 0.75, bottomColor.rgb, uv.y);
    float tile = 56.0;
    vec2 lp = p / px;
    vec2 id = floor(lp / tile);
    vec2 f = lp - (id + 0.5) * tile;          // logical pixels from the tile's center
    float right = step(0.45, hash(id + 0.3));
    float left = step(0.45, hash(id - vec2(1.0, 0.0) + 0.3));
    float down = step(0.5, hash(id + 0.7));
    float up = step(0.5, hash(id - vec2(0.0, 1.0) + 0.7));
    float w = 1.0;
    float trace = 0.0;
    if (right > 0.5 && f.x >= 0.0 && abs(f.y) <= w) trace = 1.0;
    if (left > 0.5 && f.x <= 0.0 && abs(f.y) <= w) trace = 1.0;
    if (down > 0.5 && f.y >= 0.0 && abs(f.x) <= w) trace = 1.0;
    if (up > 0.5 && f.y <= 0.0 && abs(f.x) <= w) trace = 1.0;
    float links = right + left + up + down;
    // A solder pad where a trace ends; now and then a chip.
    float pad = links == 1.0 ? 1.0 - step(4.0, length(f)) : 0.0;
    float chipBox = max(abs(f.x), abs(f.y));
    bool chip = hash(id + 5.1) > 0.93;
    col = mix(col, mix(col, accent.rgb, 0.45), trace * 0.75);
    col = mix(col, accent.rgb, pad * 0.6);
    if (chip && chipBox < 12.0)
        col = chipBox > 10.5 ? mix(col, accent.rgb, 0.45)
            : (lightMode > 0.5 ? bottomColor.rgb * 0.9 : bottomColor.rgb * 1.25);
    return col;
}

// ---- Game-screen patterns (approved 2027-01-01, design canvas board
// Still-Game-Screens, fourth pass): 5 = overworld map, 6 = attract mode,
// 7 = high scores. Generated by the RecompStation design tools; all art is
// original. Drawn in "art pixels" (a whole number of screen points, about
// two at 1080p) so the pixels stay crisp and the layout keeps its shape.
const int GLYPH_A[32] = int[32](476735,476688,1001009,1032734,476695,575039,462980,231490,576152,541200,585397,583347,476721,1001022,508430,1020036,575025,574788,574788,1016900,532610,0,478901,143492,476194,984110,72018,1033153,205342,1016900,476718,476719);
const int GLYPH_B[32] = int[32](17969,16942,17982,16927,17967,17969,4238,2636,21073,16927,17969,17969,17966,21073,1086,4228,17966,10801,4228,8735,4368,0,26158,4238,4383,1086,31810,1582,17966,8456,17966,1100);
const int SPR_DRONE[8] = int[8](60,66,153,165,153,66,60,24);
const int SPR_SAUCER[8] = int[8](0,60,126,255,171,126,36,66);
const int SPR_DART[8] = int[8](129,66,36,60,126,219,153,0);
const int SPR_SHIP[9] = int[9](256,896,896,1984,10184,12264,32764,32124,24588);
const int SPR_BOOM[13] = int[13](16781313,4198404,1070096,371008,458304,22806421,1834896,22806421,458304,371008,1070096,4198404,16781313);
const int SPR_FIG[13] = int[13](299520,2696256,21570696,21870216,24230088,2995776,28760904,196533081,31157640,28760904,28576584,33296328,268177401);

bool glyphBit(int code, int cx, int cy) {
    int bitsRow = cy < 4 ? (GLYPH_A[code] >> ((3 - cy) * 5)) : (GLYPH_B[code] >> ((6 - cy) * 5));
    return ((bitsRow >> (4 - cx)) & 1) == 1;
}
int charAt(ivec4 s, int i) {
    int word = i < 4 ? s.x : i < 8 ? s.y : i < 12 ? s.z : s.w;
    return (word >> (8 * (i - (i / 4) * 4))) & 255;
}
// Whether art pixel a is lit by text s (len characters) drawn at o, sc art pixels per dot.
bool textAt(ivec2 a, ivec2 o, int sc, ivec4 s, int len) {
    ivec2 d = a - o;
    if (d.x < 0 || d.y < 0 || d.y >= 7 * sc || d.x >= len * 6 * sc)
        return false;
    int ci = d.x / (6 * sc);
    int cx = (d.x - ci * 6 * sc) / sc;
    if (cx >= 5)
        return false;
    return glyphBit(charAt(s, ci), cx, d.y / sc);
}
// A one-bit sprite row set, w wide, sc art pixels per dot.
bool bitAt(int row, int w, int cx) { return ((row >> (w - 1 - cx)) & 1) == 1; }

float ahash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) {
    vec2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
    float a = ahash(i), b = ahash(i + vec2(1, 0)), c = ahash(i + vec2(0, 1)), d = ahash(i + vec2(1, 1));
    return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
}
float fbm3(vec2 p) { return vnoise(p) * 0.55 + vnoise(p * 2.1) * 0.3 + vnoise(p * 4.3) * 0.15; }


// The rounded corners of a picture tube, in art pixels: dark in Dark, a soft
// accent tint in Light. Shared by High scores and CRT glow.
vec3 tubeCorners(vec3 c, vec2 a, vec2 WH) {
    bool L = lightMode > 0.5;
    vec2 q = max(abs(a - WH * 0.5) - (WH * 0.5 - 60.0), 0.0);
    float rr = length(q);
    if (rr > 40.0)
        c = mix(c, L ? mix(topColor.rgb, accent.rgb, 0.15) : vec3(0.0),
                min(1.0, (rr - 40.0) / 14.0) * (L ? 0.6 : 0.7));
    return c;
}

vec3 overworldMap(ivec2 a, vec2 WH) {
    bool L = lightMode > 0.5;
    vec3 T = topColor.rgb, M = midColor.rgb, B = bottomColor.rgb, A = accent.rgb, W = vec3(1.0);
    float u = 8.0;
    ivec2 b = a / 8;
    vec3 sea = L ? mix(M, A, 0.05) : mix(B, A, 0.08);
    vec3 deep = L ? mix(M, A, 0.09) : mix(B, A, 0.03);
    vec3 landLo = L ? mix(M, A, 0.18) : mix(B, A, 0.26);
    vec3 landHi = L ? mix(M, A, 0.30) : mix(B, A, 0.40);
    vec3 shore = L ? mix(M, W, 0.6) : mix(B, A, 0.55);
    float n = fbm3(vec2(b) * 0.045 + vec2(3.1, 7.7));
    vec3 c;
    if (n < 0.5) {
        float t = min(1.0, (0.5 - n) * 4.0);
        c = mix(sea, deep, t > bayer4(vec2(b)) * 0.9 ? t : 0.0);
        if ((b.x + b.y * 3) % 17 == 0 && n < 0.42 && ahash(vec2(b)) > 0.75)
            c = mix(c, L ? W : A, L ? 0.35 : 0.22);
    } else if (n < 0.53) {
        c = shore;
    } else {
        c = n > 0.62 ? landHi : landLo;
    }
    if (n > 0.56 && ahash(vec2(b) * vec2(3.0, 7.0)) > 0.93)
        c = mix(c, L ? A : mix(A, W, 0.2), L ? 0.35 : 0.5);

    vec2 nodes[6] = vec2[6](vec2(0.12, 0.70), vec2(0.26, 0.52), vec2(0.42, 0.62),
                            vec2(0.55, 0.40), vec2(0.70, 0.50), vec2(0.84, 0.30));
    ivec2 cell = (a / 8) * 8;
    vec3 routeCol = L ? mix(M, A, 0.55) : mix(A, W, 0.25);
    // The dotted route: every third step left out.
    for (int k = 0; k < 5; ++k) {
        vec2 p0 = nodes[k] * WH, p1 = nodes[k + 1] * WH;
        float steps = floor(length(p1 - p0) / u + 0.5);
        vec2 dir = p1 - p0;
        float t0 = clamp(dot(vec2(cell) + 0.5 * u - p0, dir) / dot(dir, dir), 0.0, 1.0);
        for (int ds = -1; ds <= 1; ++ds) {
            float s = floor(t0 * steps + 0.5) + float(ds);
            if (s < 0.0 || s >= steps || mod(s, 3.0) == 2.0)
                continue;
            vec2 q = floor((p0 + dir * (s / steps)) / u + 0.5) * u;
            if (ivec2(q) == cell)
                c = routeCol;
        }
    }
    // The level spots: lit when cleared (1 to 3), a ring otherwise; a flag on the goal.
    for (int k = 0; k < 6; ++k) {
        ivec2 X = ivec2(floor(nodes[k] * WH / u + 0.5) * u);
        ivec2 d = (a - X);
        ivec2 g = ivec2(floor(vec2(d) / u));
        float r = length(vec2(g));
        if (abs(g.x) <= 3 && abs(g.y) <= 3 && r <= 3.3)
            c = r > 2.2 ? (L ? mix(M, A, 0.7) : A)
                : (k < 3 ? (L ? W : mix(A, W, 0.6)) : (L ? mix(M, A, 0.25) : mix(B, A, 0.3)));
        if (k == 5) {
            if (d.x >= 24 && d.x < 28 && d.y >= -64 && d.y < 0)
                c = L ? mix(M, A, 0.8) : W;
            if (d.x >= 28 && d.x < 60 && d.y >= -64 && d.y < -40)
                c = A;
        }
    }
    // The player, standing on spot 3 in their own colours, with a shadow.
    {
        ivec2 X = ivec2(floor(nodes[2] * WH / u + 0.5) * u);
        int q = 6;
        ivec2 sh = a - ivec2(X.x + 4 - 4 * q, X.y + 8);
        if (sh.x >= 0 && sh.x < 9 * q && sh.y >= 0 && sh.y < q)
            c = mix(c, vec3(0.0), L ? 0.15 : 0.35);
        ivec2 f = a - ivec2(X.x - 5 * q + 4, X.y - 13 * q + 8);
        if (f.x >= 0 && f.y >= 0 && f.x < 10 * q && f.y < 13 * q) {
            int sym = (SPR_FIG[f.y / q] >> ((9 - f.x / q) * 3)) & 7;
            vec3 pal[8] = vec3[8](vec3(0.0), vec3(22, 19, 28) / 255.0, vec3(92, 58, 34) / 255.0,
                                  vec3(242, 196, 156) / 255.0, vec3(22, 19, 28) / 255.0,
                                  vec3(246, 242, 232) / 255.0, vec3(120, 84, 52) / 255.0, vec3(70, 48, 32) / 255.0);
            if (sym != 0)
                c = pal[sym];
        }
    }
    // The spot numbers (the player's sits above them).
    vec3 numCol = L ? mix(M, A, 0.85) : mix(A, W, 0.55);

    { ivec2 X = ivec2(floor(nodes[0] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 8, X.y - 72), 5, ivec4(353703191,353703189,353703189,353703189), 1)) c = numCol; }
    { ivec2 X = ivec2(floor(nodes[1] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 8, X.y - 72), 5, ivec4(353703192,353703189,353703189,353703189), 1)) c = numCol; }
    { ivec2 X = ivec2(floor(nodes[2] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 56, X.y - 96), 5, ivec4(353703193,353703189,353703189,353703189), 1)) c = numCol; }
    { ivec2 X = ivec2(floor(nodes[3] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 8, X.y - 72), 5, ivec4(353703194,353703189,353703189,353703189), 1)) c = numCol; }
    { ivec2 X = ivec2(floor(nodes[4] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 8, X.y - 72), 5, ivec4(353703195,353703189,353703189,353703189), 1)) c = numCol; }
    { ivec2 X = ivec2(floor(nodes[5] * WH / u + 0.5) * u); if (textAt(a, ivec2(X.x - 8, X.y - 72), 5, ivec4(353703196,353703189,353703189,353703189), 1)) c = numCol; }
    return c;
}


vec3 attractMode(ivec2 a, vec2 WH) {
    bool L = lightMode > 0.5;
    vec3 T = topColor.rgb, M = midColor.rgb, B = bottomColor.rgb, A = accent.rgb, W = vec3(1.0);
    float fy = float(a.y) / WH.y;
    vec3 c = L ? mix(T, M, fy) : mix(T, B, fy);
    // Stars: one in some cells of a 24-pixel grid, 2 or 4 pixels square.
    {
        ivec2 cell = a / 24;
        vec2 cf = vec2(cell);
        if (ahash(cf + 0.37) > 0.55) {
            ivec2 pos = cell * 24 + ivec2(floor(vec2(ahash(cf + 1.3), ahash(cf + 2.7)) * 20.0));
            int s = ahash(cf + 3.1) > 0.85 ? 4 : 2;
            ivec2 d = a - pos;
            if (d.x >= 0 && d.y >= 0 && d.x < s && d.y < s)
                c = mix(c, L ? A : mix(W, A, ahash(cf + 4.9) > 0.7 ? 0.5 : 0.05),
                        L ? 0.18 : 0.35 + 0.4 * ahash(cf + 5.3));
        }
    }
    int sc = 5, cols = 9;
    float gx = WH.x * 0.22, gw = WH.x * 0.56;
    for (int r = 0; r < 3; ++r) {
        int y0 = int(floor(WH.y * 0.22 + float(r) * WH.y * 0.13 + 0.5));
        if (a.y < y0 || a.y >= y0 + 8 * sc)
            continue;
        for (int col = 0; col < 9; ++col) {
            if (r == 2 && col == 4)
                continue;
            float off = r == 1 ? gw / float(cols) / 2.0 - 20.0 : 0.0;
            int x0 = int(floor(gx + float(col) * gw / float(cols) + off + 0.5));
            ivec2 d = a - ivec2(x0, y0);
            if (d.x < 0 || d.x >= 8 * sc)
                continue;
            int row = r == 0 ? SPR_DRONE[d.y / sc] : r == 1 ? SPR_SAUCER[d.y / sc] : SPR_DART[d.y / sc];
            if (bitAt(row, 8, d.x / sc))
                c = mix(c, L ? A : mix(A, W, r == 0 ? 0.35 : 0.1), L ? 0.45 : 0.85);
        }
    }
    // The enemy your shot just hit, exploding, with flying debris.
    {
        ivec2 o = ivec2(int(floor(gx + 4.0 * gw / float(cols) + 0.5)) - 12,
                        int(floor(WH.y * 0.22 + 2.0 * WH.y * 0.13 + 0.5)) - 12);
        vec3 c3 = L ? mix(A, W, 0.55) : W, c2 = L ? A : mix(A, W, 0.55), c1 = L ? mix(M, A, 0.55) : A;
        ivec2 d = a - o;
        if (d.x >= 0 && d.y >= 0 && d.x < 65 && d.y < 65) {
            int lv = (SPR_BOOM[d.y / 5] >> ((12 - d.x / 5) * 2)) & 3;
            if (lv > 0)
                c = lv == 3 ? c3 : lv == 2 ? c2 : c1;
        }
        ivec2 debris[6] = ivec2[6](ivec2(-3, -2), ivec2(15, -1), ivec2(-2, 14), ivec2(16, 13), ivec2(6, -4), ivec2(6, 17));
        for (int i = 0; i < 6; ++i) {
            ivec2 e = a - (o + debris[i] * 5);
            if (e.x >= 0 && e.y >= 0 && e.x < 5 && e.y < 5)
                c = c1;
        }
    }
    // Your ship and its shot.
    {
        ivec2 o = ivec2(int(floor(WH.x * 0.47 + 0.5)), int(floor(WH.y * 0.78 + 0.5)));
        ivec2 d = a - o;
        if (d.x >= 0 && d.y >= 0 && d.x < 75 && d.y < 45 && bitAt(SPR_SHIP[d.y / 5], 15, d.x / 5))
            c = mix(c, L ? A : mix(A, W, 0.5), L ? 0.6 : 0.95);
        for (int k = 0; k < 3; ++k) {
            ivec2 s = a - ivec2(o.x + 30, int(floor(WH.y * 0.72 + 0.5)) - k * 44);
            if (s.x >= 0 && s.x < 4 && s.y >= 0 && s.y < 12)
                c = mix(c, L ? A : W, L ? 0.5 : 0.8);
        }
    }
    // Ground line and spare ships.
    if (a.y >= int(WH.y) - 30 && a.y < int(WH.y) - 28)
        c = mix(c, A, L ? 0.4 : 0.7);
    for (int l = 0; l < 3; ++l) {
        ivec2 d = a - ivec2(24 + l * 40, int(WH.y) - 24);
        if (d.x >= 0 && d.y >= 0 && d.x < 30 && d.y < 18 && bitAt(SPR_SHIP[d.y / 2], 15, d.x / 2))
            c = mix(c, L ? A : mix(A, W, 0.3), L ? 0.5 : 0.8);
    }
    vec3 tc = L ? mix(M, A, 0.75) : mix(A, W, 0.4);
    vec3 nc = L ? mix(M, A, 0.5) : mix(B, W, 0.7);
    int cx = int(WH.x * 0.5);

    if (textAt(a, ivec2(30, 20), 4, ivec4(219155474,201395733,353698573,353703189), 10)) c = tc;
    if (textAt(a, ivec2(30, 54), 4, ivec4(404362774,353703446,353703189,353703189), 6)) c = nc;
    if (textAt(a, ivec2(cx - 118, 20), 4, ivec4(84149765,201395733,353698573,353703189), 10)) c = tc;
    if (textAt(a, ivec2(cx - 70, 54), 4, ivec4(438181654,353703451,353703189,353703189), 6)) c = nc;
    return c;
}


vec3 highScores(ivec2 a, vec2 WH) {
    bool L = lightMode > 0.5;
    vec3 T = topColor.rgb, M = midColor.rgb, B = bottomColor.rgb, A = accent.rgb, W = vec3(1.0);
    vec2 f = vec2(a) / WH;
    vec3 c = L ? mix(T, M, f.y) : mix(T, B, f.y);
    vec2 cc = f - 0.5;
    c = mix(c, A, (L ? 0.05 : 0.10) * exp(-dot(cc, cc) * 4.0));
    if (a.y % 3 == 0)
        c = L ? mix(c, A, 0.03) : mix(c, vec3(0.0), 0.25);
    vec3 head = L ? mix(M, A, 0.85) : mix(A, W, 0.3);
    vec3 rowc = L ? mix(M, A, 0.55) : mix(A, W, 0.05);
    vec3 dim = L ? mix(M, A, 0.35) : mix(B, A, 0.55);
    int cx = int(WH.x * 0.5);
    int x0 = cx - 170;

    if (textAt(a, ivec2(cx - 165, 40), 5, ivec4(84149765,201395733,353239821,353703189), 11)) c = head;
    if (textAt(a, ivec2(x0, 112), 2, ivec4(134938637,353703189,353703189,353703189), 4)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 112), 2, ivec4(50987019,353703189,353703189,353703189), 4)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 112), 2, ivec4(218890510,353703171,353703189,353703189), 5)) c = dim;
    if (textAt(a, ivec2(x0 + 0, 136), 3, ivec4(353308183,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 90, 136), 3, ivec4(352518400,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 200, 136), 3, ivec4(438181654,353703451,353703189,353703189), 6)) c = rowc;
    if (textAt(a, ivec2(x0 + 0, 170), 3, ivec4(352455448,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 90, 170), 3, ivec4(353436429,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 200, 170), 3, ivec4(404561430,353703446,353703189,353703189), 6)) c = rowc;
    if (textAt(a, ivec2(x0 + 0, 204), 3, ivec4(352455961,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 90, 204), 3, ivec4(352714760,353703189,353703189,353703189), 3)) c = rowc;
    if (textAt(a, ivec2(x0 + 200, 204), 3, ivec4(521805078,353703446,353703189,353703189), 6)) c = rowc;
    if (textAt(a, ivec2(x0 + 0, 238), 3, ivec4(352653082,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 238), 3, ivec4(352323082,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 238), 3, ivec4(420944918,353703451,353703189,353703189), 6)) c = dim;
    if (textAt(a, ivec2(x0 + 0, 272), 3, ivec4(352653083,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 272), 3, ivec4(352453395,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 272), 3, ivec4(504896278,353703446,353703189,353703189), 6)) c = dim;
    if (textAt(a, ivec2(x0 + 0, 306), 3, ivec4(352653084,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 306), 3, ivec4(353504263,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 306), 3, ivec4(387586582,353703446,353703189,353703189), 6)) c = dim;
    if (textAt(a, ivec2(x0 + 0, 340), 3, ivec4(352653085,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 340), 3, ivec4(353108745,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 340), 3, ivec4(471603478,353703451,353703189,353703189), 6)) c = dim;
    if (textAt(a, ivec2(x0 + 0, 374), 3, ivec4(352653086,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 90, 374), 3, ivec4(352976910,353703189,353703189,353703189), 3)) c = dim;
    if (textAt(a, ivec2(x0 + 200, 374), 3, ivec4(522131478,353703446,353703189,353703189), 6)) c = dim;
    if (textAt(a, ivec2(x0 - 30, 238), 3, ivec4(353703188,353703189,353703189,353703189), 1)) c = head;
    if (textAt(a, ivec2(cx - 99, int(WH.y) - 50), 3, ivec4(51251974,18157325,353043980,353703189), 11)) c = head;
    return tubeCorners(c, vec2(a), WH);
}

// Art pixels: a whole number of screen points (about two at 1080p) on a full
// window, so the pixels stay crisp. A small preview (Settings tiles and the
// live preview) shows the same picture shrunk from a 540-pixel-tall canvas,
// averaged from several samples per point so text and sprites stay legible
// (the first build used 1 point per art pixel there, and the layout, made for
// a full window, overlapped itself: user, 2027-01-01).
float artScale(vec2 logical) {
    return logical.y >= 540.0 ? max(1.0, floor(logical.y / 500.0 + 0.5)) : logical.y / 540.0;
}
vec3 gameScreenAt(int k, ivec2 a, vec2 WH) {
    return k == 5 ? overworldMap(a, WH) : k == 6 ? attractMode(a, WH) : highScores(a, WH);
}
vec3 gameScreen(int k, vec2 p, float px) {
    vec2 lp = p / px;
    vec2 logical = resolution / px;
    float ap = artScale(logical);
    vec2 WH = floor(logical / ap);
    if (ap >= 1.0)
        return gameScreenAt(k, ivec2(floor(lp / ap)), WH);
    vec3 sum = vec3(0.0);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            sum += gameScreenAt(k, ivec2(floor((lp + (vec2(i, j) + 0.5) / 4.0) / ap)), WH);
    return sum / 16.0;
}

void main() {
    vec2 uv = qt_TexCoord0;
    vec2 p = uv * resolution;
    float px = max(pixel, 1.0);
    float aspect = resolution.x / max(resolution.y, 1.0);
    int k = int(pattern + 0.5);
    // Pattern 0, the plain gradient: three stops, as the Library drew it in
    // QML, then dithered by a fraction of one colour step so the 8-bit
    // screen shows a smooth fade instead of bands (user, 2026-12-31).
    vec3 col = uv.y < 0.52 ? mix(topColor.rgb, midColor.rgb, uv.y / 0.52)
                           : mix(midColor.rgb, bottomColor.rgb, (uv.y - 0.52) / 0.48);
    if (k == 1)
        col = crtGlow(uv, p, px, aspect);
    else if (k == 3)
        col = pixelStarfield(uv, p, px);
    else if (k == 4)
        col = circuitBoard(uv, p, px);
    else if (k >= 5 && k <= 7)
        col = gameScreen(k, p, px);
    if (k == 0) {
        // Triangular noise of about one step (1/255), fixed to the pixel.
        vec2 cell = floor(p);
        float n = hash(cell) + hash(cell + vec2(17.3, 41.9)) - 1.0;
        col += n / 255.0;
    }
    fragColor = vec4(col, 1.0) * qt_Opacity;
}
