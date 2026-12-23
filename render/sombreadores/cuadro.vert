#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
layout(location = 0) in vec2 posicion;
layout(location = 0) out vec2 v;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;
    vec4 datos;
    vec4 medida; // xy: margen alrededor del cuadro, en fracciones
};
void main()
{
    v = posicion * (1.0 + 2.0 * medida.xy) - medida.xy;
    gl_Position = matriz * vec4(v, 0.0, 1.0);
}
