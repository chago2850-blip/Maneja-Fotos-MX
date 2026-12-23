#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
layout(location = 0) in vec2 v;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;  // parte de la textura que se usa: x, y, ancho, alto
    vec4 datos; // x: opacidad, y: 1 si la textura es opaca y está en sRGB
};
layout(binding = 1) uniform sampler2D imagen;
void main()
{
    // Borde suavizado: sin esto, las capas giradas muestran escalones.
    vec2 orilla = min(v, 1.0 - v) / max(fwidth(v), vec2(1e-6));
    float cubre = clamp(min(orilla.x, orilla.y) + 0.5, 0.0, 1.0);
    vec4 c = texture(imagen, zona.xy + v * zona.zw);
    if (datos.y > 0.5)
        c = vec4(mix(c.rgb / 12.92, pow((c.rgb + 0.055) / 1.055, vec3(2.4)), step(0.04045, c.rgb)), 1.0);
    // El resto ya llega en luz lineal y con alfa premultiplicado.
    color = c * (datos.x * cubre);
    if (datos.z > 4.5 && datos.z < 5.5) color = vec4(1.0, 0.0, 0.0, 1.0);
    if (datos.z > 5.5 && datos.z < 6.5) color = texture(imagen, v);
    if (datos.z > 6.5) color = vec4(cubre, datos.x, datos.y, 1.0);
}
