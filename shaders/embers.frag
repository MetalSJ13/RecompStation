#version 440
// Moving background "Rising embers" (mockup Scenes-Embers, user 2026-12-31):
// sparks drift up from an uneven, slowly breathing glow along the bottom,
// on gently swaying paths that lean with a slow breeze. Three layers: far
// embers small and dim, near ones larger and brighter. Each has a hot pale
// core, a halo in the Color setting and a short trail; they thin out, shrink
// and fade as they rise, and now and then one flares. In Light the added
// light is drawn as warm ink instead (see inLightMode). Drawn by
// WaveBackground.qml (scene "embers").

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

vec3 emberLayer(vec2 q, float cell, float radius, float rise, float strength, float seed, vec3 color) {
    // A slow breeze leans the whole layer.
    float breeze = sin(time * 0.07) * 0.06 + time * 0.004;
    vec2 moved = q + vec2(-breeze, time * rise);
    vec2 base = floor(moved / cell);
    vec3 sum = vec3(0.0);
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 id = base + vec2(float(i), float(j));
            float h = hash(id + seed);
            if (h > 0.6)
                continue;
            vec2 center = (id + vec2(0.2 + 0.6 * hash(id + seed + 1.7), 0.2 + 0.6 * hash(id + seed + 3.3))) * cell;
            float screenY = center.y - time * rise;
            // Sway along the way up.
            float phase = time * (0.5 + h * 0.6) + h * 6.2832;
            center.x += sin(phase) * cell * 0.12;
            vec2 d = moved - center;
            // Low down: dense, bright and large; higher: fewer, dimmer, smaller.
            float height = clamp(screenY, 0.0, 1.0);
            float life = pow(height, 1.4);
            if (hash(id + seed + 9.1) > 0.25 + 0.75 * life)
                continue;
            float r = radius * (0.6 + 0.5 * hash(id + seed + 5.1)) * (0.55 + 0.45 * life);
            // Core and halo.
            float dist = length(d);
            float core = exp(-dist * dist / (r * r * 0.35));
            float halo = exp(-dist * dist / (r * r * 9.0)) * 0.35;
            // A short trail below the ember, curving with the sway.
            vec2 t = d;
            t.x -= cos(phase) * 0.35 * max(t.y, 0.0);
            float along = clamp(t.y / (r * 7.0), 0.0, 1.0);
            float trail = (t.y > 0.0 ? 1.0 : 0.0) * exp(-t.x * t.x / (r * r * 0.25)) * (1.0 - along) * 0.45;
            // Flicker, and now and then a brief flare.
            float flicker = 0.75 + 0.25 * sin(time * (2.0 + h * 3.0) + h * 20.0);
            float flare = pow(max(sin(time * (0.3 + h * 0.4) + h * 31.0), 0.0), 40.0) * 1.6;
            vec3 hot = mix(color, vec3(1.0, 0.96, 0.85), 0.6);
            sum += (hot * core + color * (halo + trail * 0.6)) * flicker * (0.25 + 0.75 * life) * (1.0 + flare * core);
        }
    }
    return sum * strength;
}

// Light mode: the light added to the dark base becomes ink on the light page.
vec3 inLightMode(vec3 col, vec3 base, vec2 uv, float strength) {
    vec3 glow = max(col - base, vec3(0.0));
    float g = max(glow.r, max(glow.g, glow.b));
    vec3 hue = g > 0.0005 ? glow / g : waveColor.rgb;
    vec3 ink = mix(hue, waveColor.rgb, 0.6) * 0.75;
    vec3 bg = mix(topColor.rgb, bottomColor.rgb, uv.y);
    return mix(bg, ink, clamp(g * strength, 0.0, 0.85));
}

void main() {
    vec2 uv = qt_TexCoord0;
    float aspect = resolution.x / max(resolution.y, 1.0);
    vec2 q = vec2(uv.x * aspect, uv.y);
    vec3 color = clamp(waveColor.rgb, 0.0, 1.0);
    vec3 col = mix(topColor.rgb * 0.6, bottomColor.rgb * 0.5, uv.y);
    vec3 base = col;
    // An uneven glow along the bottom that breathes slowly.
    float fromBottom = 1.0 - uv.y;
    float unevenness = 0.65 + 0.35 * sin(q.x * 2.3 + time * 0.15) * sin(q.x * 0.9 - time * 0.1);
    float breathe = 0.85 + 0.15 * sin(time * 0.35);
    col += color * exp(-fromBottom * 4.0) * 0.32 * unevenness * breathe;
    // Far to near.
    col += emberLayer(q, 0.045, 0.0035, 0.030, 0.55, 3.0, color);
    col += emberLayer(q, 0.080, 0.0060, 0.050, 0.85, 17.0, color);
    col += emberLayer(q, 0.160, 0.0095, 0.075, 1.00, 41.0, color);
    if (lightMode > 0.5)
        col = inLightMode(col, base, uv, 1.5);
    col += (hash(uv * resolution) - 0.5) / 255.0;
    fragColor = vec4(min(col, vec3(1.0)), 1.0) * qt_Opacity;
}
