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
    float amp = 0.045 + k * 0.012;
    float ph = k * 1.9;
    float drift = t * (0.006 + k * 0.006);
    float xx = x + drift;
    return baseY - amp * (0.65 * sin(xx * (2.4 - k * 0.25) + ph)
                        + 0.30 * sin(xx * (5.3 - k * 0.6) - ph * 1.7)
                        + 0.10 * sin(xx * 11.0 + ph * 3.1));
}

void main() {
    vec2 uv = qt_TexCoord0;
    float aspect = resolution.x / max(resolution.y, 1.0);
    float x = uv.x * aspect;
    float y = uv.y;
    float px = 1.0 / max(resolution.y, 1.0);
    bool lightPage = lightMode > 0.5;
    vec3 sand = clamp(waveColor.rgb, 0.0, 1.0);
    vec3 col = lightPage ? mix(topColor.rgb, bottomColor.rgb, y)
                         : mix(topColor.rgb * 0.9, bottomColor.rgb, y);
    vec3 sky = col;
    for (int i = 0; i < 4; i++) {
        float k = float(i);
        float c = crest(x, k, time);
        float inside = smoothstep(c - px * 1.5, c + px * 1.5, y);
        // Nearer dunes are fuller in colour; each darkens a little lower down.
        float fill = lightPage ? 0.16 + k * 0.15 : 0.16 + k * 0.17;
        vec3 tone = mix(sky, lightPage ? sand * 0.9 : sand, fill);
        tone *= mix(1.0, lightPage ? 0.94 : 0.85, clamp((y - c) * 3.0, 0.0, 1.0));
        col = mix(col, tone, inside);
        // Now and then sand blows off a crest (the two nearer layers).
        if (i >= 2) {
            float above = c - y;
            if (above > 0.0 && above < 0.03) {
                float gust = pow(max(sin(time * 0.25 + k * 2.0 + floor(x * 3.0) * 1.3), 0.0), 6.0);
                float streak = hash(vec2(floor((x - time * 0.08) * 220.0), floor(y * 400.0)));
                float grains = step(0.985, streak) * (1.0 - above / 0.03) * gust;
                col = mix(col, tone, grains * 0.8);
            }
        }
    }
    col += (hash(uv * resolution) - 0.5) / 255.0;
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0) * qt_Opacity;
}
