#version 440
// Fades a scrolling Library view out over its last few pixels, so rows
// dissolve into the background just above the floating hint bar instead of
// running behind it (mockup Hint-Bar-Floating, option C, user 2027-01-02).
// Used as a layer effect: source is the view, drawn into a texture.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The fade's height as a fraction of the view's height (0 turns it off).
    float fadeFraction;
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    vec4 color = texture(source, qt_TexCoord0);
    float fade = fadeFraction > 0.0
        ? smoothstep(0.0, 1.0, clamp((1.0 - qt_TexCoord0.y) / fadeFraction, 0.0, 1.0))
        : 1.0;
    fragColor = color * fade * qt_Opacity;
}
