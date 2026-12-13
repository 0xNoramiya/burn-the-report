#version 440
// SPDX-License-Identifier: MIT
// Window/level on the GPU: the texture holds modality values (HU for CT) as floats, and this is
// DICOM PS3.3 C.11.2.1.2, the linear VOI LUT. Dragging the window changes two uniforms only.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float windowWidth;
    float windowLevel;
    float invert;
    vec2 pan;   // image offset, in image widths and heights
    vec2 fit;   // the part of the item the image covers at zoom 1, per axis
    float zoom;
};
layout(binding = 1) uniform sampler2D slice;

void main() {
    vec2 p = (uv - 0.5) / (fit * zoom) + 0.5 - pan;
    vec3 rgb = vec3(0.0);
    if (p.x >= 0.0 && p.y >= 0.0 && p.x <= 1.0 && p.y <= 1.0) {
        float x = texture(slice, p).r;
        float y = clamp((x - (windowLevel - 0.5)) / max(windowWidth - 1.0, 1.0) + 0.5, 0.0, 1.0);
        if (invert > 0.5) y = 1.0 - y;
        rgb = vec3(y);
    }
    fragColor = vec4(rgb, 1.0) * qt_Opacity;
}
