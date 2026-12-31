#version 440
// Moving background "Falling petals" (mockup Scenes-Replacements, option B,
// user 2026-12-31): petals in the Color setting drift down the screen,
// swaying side to side and tumbling as they fall. Three layers: far petals
// small and faint, near ones larger. The petals are painted over the page
// (not added as light), so they read the same in Dark and Light. Drawn by
// WaveBackground.qml (scene "petals").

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

// Coverage (0..1) of one layer of petals at q, and the petal's shade in a.
float petalLayer(vec2 q, float cell, float size, float fall, float seed, float px, out float shade) {
    shade = 0.0;
    vec2 moved = q - vec2(time * fall * 0.25, time * fall);
    vec2 base = floor(moved / cell);
    float cover = 0.0;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 id = base + vec2(float(i), float(j));
            float h = hash(id + seed);
            if (h > 0.55)
                continue;
            vec2 center = (id + vec2(0.2 + 0.6 * hash(id + seed + 1.7), 0.2 + 0.6 * hash(id + seed + 3.3))) * cell;
            // Sway side to side as it falls.
            center.x += sin(time * (0.6 + h) + h * 6.2832) * cell * 0.18;
            vec2 d = moved - center;
            // Spin in the plane, and tumble (the petal narrows and widens).
            float spin = time * (0.5 + h * 0.9) + h * 9.0;
            float c = cos(spin), s = sin(spin);
            d = vec2(c * d.x - s * d.y, s * d.x + c * d.y);
            float tumble = 0.35 + 0.65 * abs(cos(time * (0.8 + h) + h * 4.0));
            float r = size * (0.7 + 0.5 * hash(id + seed + 5.1));
            // A petal: an ellipse a little pointed at one end.
            vec2 e = d / vec2(r * tumble, r * 0.62);
            e.x *= 1.0 + 0.25 * step(0.0, d.x);
            float dist = length(e);
            float edge = px / max(r * 0.62, 1e-4) * 1.5;
            float a = 1.0 - smoothstep(1.0 - edge, 1.0 + edge, dist);
            if (a > cover) {
                cover = a;
                shade = hash(id + seed + 7.9);
            }
        }
    }
    return cover;
}

void main() {
    vec2 uv = qt_TexCoord0;
    float aspect = resolution.x / max(resolution.y, 1.0);
    vec2 q = vec2(uv.x * aspect, uv.y);
    float px = 1.0 / max(resolution.y, 1.0);
    bool lightPage = lightMode > 0.5;
    vec3 col = lightPage ? mix(topColor.rgb, bottomColor.rgb, uv.y)
                         : mix(topColor.rgb * 0.85, bottomColor.rgb, uv.y);
    vec3 petal = clamp(waveColor.rgb, 0.0, 1.0);
    // Far to near: smaller, fainter and slower far away.
    float layers[3] = float[3](0.0, 1.0, 2.0);
    for (int k = 0; k < 3; k++) {
        float l = layers[k];
        float shade;
        float a = petalLayer(q, 0.20 - l * 0.035, 0.010 + l * 0.006, 0.035 + l * 0.025, 13.0 + l * 7.0, px, shade);
        float strength = 0.35 + l * 0.28;
        // Each petal a slightly lighter or deeper shade of the colour.
        vec3 tone = lightPage ? mix(petal * 0.82, petal, shade)
                              : mix(petal, mix(petal, vec3(1.0), 0.35), shade);
        col = mix(col, tone, a * strength);
    }
    col += (hash(uv * resolution) - 0.5) / 255.0;
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0) * qt_Opacity;
}
