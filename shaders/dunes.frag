#version 440
// Moving background "Sand dunes" (mockup Scenes-Fourth, option F, user
// 2026-12-31): four layers of dunes in the Color setting slide slowly
// sideways, nearer ones faster and fuller in colour, and now and then sand
// blows off a crest. Nothing here is light, so it is painted the same way in
// Dark and Light. Drawn by WaveBackground.qml (scene "dunes").

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;          // seconds, already multiplied by the motion speed
    vec2 resolution;
    vec4 waveColor;      // the Color setting
    vec4 topColor;
    vec4 bottomColor;
    float pixel;
    float lightMode;     // 1 in Light mode
};

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

// Height of dune layer k (0 far .. 3 near) at x, in screen y (0 top, 1 bottom).
float crest(float x, float k, float t) {
    float baseY = 0.50 + k * 0.12;
    float amp = 0.06 + k * 0.02;
    float ph = k * 1.9;
    float xx = x + t * (0.006 + k * 0.006);
    return baseY - amp * (0.65 * sin(xx * (2.4 - k * 0.25) + ph)
                        + 0.30 * sin(xx * (5.3 - k * 0.6) - ph * 1.7)
                        + 0.10 * sin(xx * 11.0 + ph * 3.1));
}

// Refined (mockup Scenes-Dunes-Refined, user 2026-12-31): each dune has a
// sunlit and a shadowed side from its slope, darkens toward its base, the
// far ones fade into a haze, the near two carry fine wind ripples, every
// crest has a soft line, sand streams off the near crests in fading trails,
// and a low sun disc (a flat shape, no glow) sits behind them.
void main() {
    vec2 uv = qt_TexCoord0;
    float aspect = resolution.x / max(resolution.y, 1.0);
    float x = uv.x * aspect;
    float y = uv.y;
    float px = 1.0 / max(resolution.y, 1.0);
    bool lightPage = lightMode > 0.5;
    vec3 sand = clamp(waveColor.rgb, 0.0, 1.0);
    vec3 sky = mix(topColor.rgb, bottomColor.rgb, y);
    if (!lightPage)
        sky *= 0.9;
    vec3 col = sky;
    // The sun: a flat disc in the accent, low behind the dunes.
    float sunDist = length(vec2(x - aspect * 0.78, y - 0.33));
    col = mix(col, sand, 0.25 * clamp((0.085 - sunDist) / (px * 2.0), 0.0, 1.0));
    for (int i = 0; i < 4; i++) {
        float k = float(i);
        float c = crest(x, k, time);
        float e = 0.001;
        float slope = (crest(x + e, k, time) - crest(x - e, k, time)) / (2.0 * e);
        float inside = smoothstep(c - px * 1.5, c + px * 1.5, y);
        float fill = lightPage ? 0.18 + k * 0.17 : 0.18 + k * 0.19;
        vec3 tone = mix(sky, lightPage ? sand * 0.9 : sand, fill);
        // Sunlit side (rising to the right) and shadowed lee side.
        float lit = clamp(-slope * 2.2, -1.0, 1.0);
        float below = clamp((y - c) * 4.0, 0.0, 1.0);
        tone *= 1.0 + lit * (lightPage ? 0.10 : 0.16) * (1.0 - below * 0.5);
        tone *= 1.0 - (lightPage ? 0.06 : 0.15) * clamp((y - c) * 3.0, 0.0, 1.0);
        // Fine wind ripples on the two nearest dunes.
        if (i >= 2) {
            float r = sin((y - c) * resolution.y * 0.55 + sin(x * 9.0 + k) * 3.0) * 0.5 + 0.5;
            float ripple = step(0.93, r) * clamp((y - c) * 20.0, 0.0, 1.0) * clamp(1.0 - (y - c) * 2.2, 0.0, 1.0);
            tone *= 1.0 - ripple * (lightPage ? 0.05 : 0.08);
        }
        // A soft line along the crest.
        float line = clamp(1.0 - abs(y - c - px * 1.2) / (px * 1.2), 0.0, 1.0);
        tone = mix(tone, lightPage ? sand : vec3(1.0), line * (lightPage ? 0.12 : 0.15));
        col = mix(col, tone, inside);
        // Sand streaming off the two near crests, in trails that thin out.
        if (i >= 2) {
            float above = c - y;
            if (above > 0.0 && above < 0.035) {
                float gust = pow(max(sin(time * 0.25 + k * 2.0 + floor(x * 3.0) * 1.3), 0.0), 4.0);
                float along = fract(x * 3.0 + time * 0.05);
                float trail = (1.0 - along) * (1.0 - above / 0.035);
                float grain = step(0.97, hash(vec2(floor((x - time * 0.08) * 260.0), floor(y * resolution.y * 0.5))));
                col = mix(col, sand, grain * trail * gust * 0.7);
            }
        }
        // A haze over the farther dunes, so they fade into the sky.
        if (i < 3)
            col = mix(col, sky, 0.14);
    }
    col += (hash(uv * resolution) - 0.5) / 255.0;
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0) * qt_Opacity;
}
