#pragma once

// Vertex Shader OpenGL ES 3.0 standar untuk quad fullscreen / viewport
static const char* kVertexShaderES3 = R"(#version 300 es
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_texCoord;

out vec2 v_texCoord;

void main() {
    gl_Position = vec4(a_position, 0.0, 1.0);
    v_texCoord = a_texCoord;
}
)";

// Fragment Shader OpenGL ES 3.0 dengan 8 mode filter tekstur & CRT/LCD
static const char* kFragmentShaderES3 = R"(#version 300 es
precision highp float;

in vec2 v_texCoord;
out vec4 fragColor;

uniform sampler2D u_texture;
uniform int u_filterMode;      // 0..7 sesuai TextureFilterMode
uniform vec2 u_textureSize;    // Resolusi internal PS1 (misal 320x240)
uniform vec2 u_outputSize;     // Resolusi viewport layar HP

// Sharp Bilinear: menjaga ketajaman piksel tanpa efek shimmering saat di-scale
vec4 sampleSharpBilinear(vec2 uv) {
    vec2 texel = uv * u_textureSize;
    vec2 texelFloor = floor(texel);
    vec2 frac = texel - texelFloor;
    vec2 scale = max(u_outputSize / u_textureSize, vec2(1.0));
    vec2 sharpFrac = clamp((frac - 0.5) * scale + 0.5, 0.0, 1.0);
    vec2 finalUv = (texelFloor + sharpFrac) / u_textureSize;
    return texture(u_texture, finalUv);
}

// Edge-Aware Smoothing (xBRZ-style ringan untuk Mali-G52)
vec4 sampleEdgeSmooth(vec2 uv, float strength) {
    vec2 dx = vec2(1.0 / u_textureSize.x, 0.0) * strength;
    vec2 dy = vec2(0.0, 1.0 / u_textureSize.y) * strength;

    vec4 c  = texture(u_texture, uv);
    vec4 n  = texture(u_texture, uv - dy);
    vec4 s  = texture(u_texture, uv + dy);
    vec4 w  = texture(u_texture, uv - dx);
    vec4 e  = texture(u_texture, uv + dx);
    vec4 nw = texture(u_texture, uv - dx - dy);
    vec4 ne = texture(u_texture, uv + dx - dy);
    vec4 sw = texture(u_texture, uv - dx + dy);
    vec4 se = texture(u_texture, uv + dx + dy);

    float wDiag1 = 1.0 / (1.0 + distance(nw.rgb, se.rgb) * 12.0);
    float wDiag2 = 1.0 / (1.0 + distance(ne.rgb, sw.rgb) * 12.0);
    float wOrtho = 1.0 / (1.0 + (distance(n.rgb, s.rgb) + distance(w.rgb, e.rgb)) * 6.0);

    vec4 blended = c * 2.0
                 + (nw + se) * (0.5 * wDiag1)
                 + (ne + sw) * (0.5 * wDiag2)
                 + (n + s + w + e) * (0.35 * wOrtho);
    float totalWeight = 2.0 + wDiag1 + wDiag2 + 1.4 * wOrtho;
    return blended / totalWeight;
}

// CRT Scanlines Arcade 90-an
vec4 applyCRT(vec2 uv) {
    vec4 base = sampleSharpBilinear(uv);
    float scanline = sin(uv.y * u_textureSize.y * 3.14159265 * 2.0);
    float mask = mix(0.76, 1.0, 0.5 + 0.5 * scanline);
    return vec4(base.rgb * mask, base.a);
}

// LCD Handheld Pixel Grid
vec4 applyLCDGrid(vec2 uv) {
    vec4 base = texture(u_texture, uv);
    vec2 grid = abs(fract(uv * u_textureSize) - 0.5);
    float border = smoothstep(0.42, 0.5, max(grid.x, grid.y));
    return vec4(base.rgb * mix(1.0, 0.72, border), base.a);
}

void main() {
    if (u_filterMode == 2) {
        fragColor = sampleSharpBilinear(v_texCoord);
    } else if (u_filterMode == 3) {
        fragColor = sampleEdgeSmooth(v_texCoord, 0.55); // xBRZ 2x
    } else if (u_filterMode == 4) {
        fragColor = sampleEdgeSmooth(v_texCoord, 0.85); // xBRZ 4x
    } else if (u_filterMode == 5) {
        fragColor = applyCRT(v_texCoord);              // CRT Scanlines
    } else if (u_filterMode == 6) {
        fragColor = applyLCDGrid(v_texCoord);          // LCD Grid
    } else if (u_filterMode == 7) {
        fragColor = sampleSharpBilinear(v_texCoord);   // Enhanced 3D 2x
    } else {
        // Mode 0 (Nearest) & Mode 1 (Bilinear) diatur lewat GL_TEXTURE_MAG_FILTER
        fragColor = texture(u_texture, v_texCoord);
    }
}
)";
