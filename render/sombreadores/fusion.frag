#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
// Pone una capa ya dibujada sobre el fondo, con máscara y modo de fusión.
// Las fórmulas son las de la recomendación «Compositing and Blending» del W3C, y se aplican en sRGB,
// que es donde dan el resultado que la gente espera.
layout(location = 0) in vec2 v;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;  // y: 1 si las texturas están de cabeza
    vec4 datos; // x: modo, y: máscara (0 no, 1 transparencia, 2 claridad), z: 1 si va invertida
    vec4 medida;
};
layout(binding = 1) uniform sampler2D fondo;
layout(binding = 2) uniform sampler2D capa;
layout(binding = 3) uniform sampler2D mascara;

vec3 aLineal(vec3 c)
{
    return mix(c / 12.92, pow((max(c, 0.0) + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}
vec3 aSrgb(vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-6)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

float luz(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
vec3 recortar(vec3 c)
{
    float l = luz(c);
    float n = min(c.r, min(c.g, c.b));
    float x = max(c.r, max(c.g, c.b));
    if (n < 0.0)
        c = l + (c - l) * l / (l - n);
    if (x > 1.0)
        c = l + (c - l) * (1.0 - l) / (x - l);
    return c;
}
vec3 conLuz(vec3 c, float l) { return recortar(c + (l - luz(c))); }
float saturacion(vec3 c) { return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b)); }
vec3 conSaturacion(vec3 c, float s)
{
    float n = min(c.r, min(c.g, c.b));
    float x = max(c.r, max(c.g, c.b));
    return x > n ? (c - n) * s / (x - n) : vec3(0.0);
}

vec3 luzFuerte(vec3 b, vec3 s) { return mix(2.0 * b * s, 1.0 - 2.0 * (1.0 - b) * (1.0 - s), step(0.5, s)); }

vec3 fundir(int m, vec3 b, vec3 s)
{
    if (m == 1) return min(b, s);
    if (m == 2) return b * s;
    if (m == 3) return mix(1.0 - min(vec3(1.0), (1.0 - b) / max(s, vec3(1e-4))), vec3(1.0), step(1.0, b));
    if (m == 4) return max(b, s);
    if (m == 5) return b + s - b * s;
    if (m == 6) return mix(min(vec3(1.0), b / max(1.0 - s, vec3(1e-4))), vec3(0.0), step(b, vec3(0.0)));
    if (m == 7) return min(b + s, 1.0);
    if (m == 8) return luzFuerte(s, b);
    if (m == 9) {
        vec3 d = mix(((16.0 * b - 12.0) * b + 4.0) * b, sqrt(b), step(0.25, b));
        return mix(b - (1.0 - 2.0 * s) * b * (1.0 - b), b + (2.0 * s - 1.0) * (d - b), step(0.5, s));
    }
    if (m == 10) return luzFuerte(b, s);
    if (m == 11) return abs(b - s);
    if (m == 12) return b + s - 2.0 * b * s;
    if (m == 13) return max(b - s, 0.0);
    if (m == 14) return conLuz(conSaturacion(s, saturacion(b)), luz(b));
    if (m == 15) return conLuz(conSaturacion(b, saturacion(s)), luz(b));
    if (m == 16) return conLuz(s, luz(b));
    if (m == 17) return conLuz(b, luz(s));
    return s;
}

void main()
{
    vec2 p = zona.y > 0.5 ? vec2(v.x, 1.0 - v.y) : v;
    vec3 b = texture(fondo, p).rgb;
    vec4 c = texture(capa, p);
    if (datos.y > 2.5) {
        // El rojo del mapa mueve a los lados y el verde, arriba y abajo; el gris medio no mueve nada.
        vec4 k = texture(mascara, p);
        vec2 empuje = (k.a > 0.0 ? aSrgb(clamp(k.rgb / k.a, 0.0, 1.0)).rg - 0.5 : vec2(0.0)) * k.a * datos.w;
        empuje *= vec2(zona.x, zona.y > 0.5 ? -1.0 : 1.0) * (datos.z > 0.5 ? -1.0 : 1.0);
        c = texture(capa, clamp(p + empuje, 0.0, 1.0));
    } else if (datos.y > 0.5) {
        vec4 k = texture(mascara, p);
        float m = datos.y > 1.5 ? luz(aSrgb(k.rgb)) : k.a;
        c *= datos.z > 0.5 ? 1.0 - m : m;
    }
    int modo = int(datos.x + 0.5);
    vec3 s = c.rgb;
    if (modo != 0 && c.a > 0.0)
        s = aLineal(fundir(modo, aSrgb(b), aSrgb(c.rgb / c.a))) * c.a;
    color = vec4(b * (1.0 - c.a) + s, 1.0);
}
