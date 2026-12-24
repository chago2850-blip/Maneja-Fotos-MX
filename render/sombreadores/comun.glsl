// SPDX-License-Identifier: GPL-3.0-or-later
// Lo que comparten las transiciones: `a` sale, `b` entra; ambas en luz lineal.
layout(location = 0) in vec2 v;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;  // x: proporción ancho/alto, y: 1 si las texturas están de cabeza
    vec4 datos; // x: avance 0..1, y: tipo, z: 1 si hay marca encima, w: ajuste a la pantalla, 1 con la tabla y 2 de Display P3 a sRGB
    vec4 medida;
    // Solo en la transición propia:
    vec4 cortina; // forma, ángulo, suavidad y repeticiones
    vec4 entra;   // x, y, escala y giro de donde viene la que entra
    vec4 sale;    // y a dónde va la que sale
};
layout(binding = 1) uniform sampler2D ta;
layout(binding = 2) uniform sampler2D tb;
layout(binding = 3) uniform sampler2D marca; // luz lineal, con alfa premultiplicado

layout(binding = 4) uniform sampler2D pantalla; // 33 cuadros en fila, uno por nivel de azul

const float PI = 3.14159265;

vec2 lugar(vec2 p) { return zona.y > 0.5 ? vec2(p.x, 1.0 - p.y) : p; }
vec3 A(vec2 p) { return texture(ta, lugar(p)).rgb; }
vec3 B(vec2 p) { return texture(tb, lugar(p)).rgb; }
float suave(float x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

float azar(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float manchas(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(azar(i), azar(i + vec2(1.0, 0.0)), f.x), mix(azar(i + vec2(0.0, 1.0)), azar(i + vec2(1.0, 1.0)), f.x), f.y);
}

float nubes(vec2 p) { return manchas(p) * 0.533 + manchas(p * 2.03 + 7.1) * 0.267 + manchas(p * 4.1 + 3.7) * 0.133 + manchas(p * 8.3 + 1.9) * 0.067; }
// Los mismos lugares, sin pedir derivadas: sirven dentro de ciclos.
vec3 Ap(vec2 p) { return textureLod(ta, lugar(clamp(p, 0.0, 1.0)), 0.0).rgb; }
vec3 Bp(vec2 p) { return textureLod(tb, lugar(clamp(p, 0.0, 1.0)), 0.0).rgb; }
vec2 espejo(vec2 p) { return 1.0 - abs(mod(p, 2.0) - 1.0); }
// Va más despacio a la mitad, donde casi todas las nubes cambian a la vez.
float pausado(float p) { float x = 2.0 * p - 1.0; return 0.5 + 0.5 * sign(x) * pow(abs(x), 1.6); }
float campana(float p) { return sin(PI * clamp(p, 0.0, 1.0)); }
float luz(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 tono(float r, float g, float b) { return pow(vec3(r, g, b) / 255.0, vec3(2.2)); }
vec2 girar(vec2 q, float a) { float c = cos(a), s = sin(a); return vec2(q.x * c - q.y * s, q.x * s + q.y * c); }
// Coordenadas desde el centro, donde la altura mide uno.
vec2 centrado() { return (v - 0.5) * vec2(zona.x, 1.0); }
vec2 aImagen(vec2 q) { return q / vec2(zona.x, 1.0) + 0.5; }
// Uno dentro de la imagen y cero fuera, con la orilla suavizada.
float adentro(vec2 p)
{
    vec2 o = min(p, 1.0 - p) * vec2(zona.x, 1.0);
    return smoothstep(-0.001, 0.001, min(o.x, o.y));
}
