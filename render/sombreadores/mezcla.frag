#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
// Transiciones. `a` sale, `b` entra; ambas en luz lineal. El resultado se codifica en sRGB.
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

vec3 fundido(float p) { return mix(A(v), B(v), suave(p)); }

// Franja diagonal de orilla difusa.
vec3 barrido(float p)
{
    float d = (v.x + v.y * 0.35) / 1.35;
    float ancho = 0.22;
    float m = smoothstep(0.0, ancho, suave(p) * (1.0 + ancho) - d);
    return mix(A(v), B(v), m);
}

// La hoja que sale se perfora con rombos de orilla ondulada, de arriba hacia abajo.
vec3 papelPicado(float p)
{
    const float filas = 6.0;
    vec2 q = vec2((v.x - 0.5) * zona.x, v.y) * filas;
    // Distancia a la perforación más cercana; cada una puede invadir las celdas vecinas.
    float dentro = -1.0;
    float crecida = 0.0;
    for (int j = -1; j <= 1; ++j) {
        float fila = floor(q.y) + float(j);
        float corre = mod(fila, 2.0) * 0.5;
        for (int i = -1; i <= 1; ++i) {
            vec2 centro = vec2(floor(q.x - corre) + float(i) + corre, fila) + 0.5;
            float retraso = (centro.y / filas) * 0.55 + abs(centro.x / (filas * zona.x)) * 0.14;
            float crece = suave((p - retraso) / 0.42);
            vec2 c = q - centro;
            float rombo = (abs(c.x) + abs(c.y)) * (1.0 + 0.09 * cos(atan(c.y, c.x) * 8.0));
            float d = crece * 0.92 - rombo;
            if (crece > 0.0 && d > dentro) {
                dentro = d;
                crecida = crece;
            }
        }
    }
    float filo = 6.0 * filas / 4000.0;
    float hueco = smoothstep(-filo, filo, dentro);
    // Sombra de la hoja sobre lo que aparece debajo.
    float sombra = 1.0 - 0.45 * (1.0 - smoothstep(0.0, 0.13, dentro)) * (1.0 - crecida);
    return mix(A(v), B(v) * sombra, hueco);
}

// La imagen se dobla en tablillas, como un biombo.
vec3 biombo(float p)
{
    const float tablas = 7.0;
    float x = v.x * tablas;
    float n = floor(x);
    float l = x - n;
    float k = suave((p - n / tablas * 0.35) / 0.65);
    float corte = 1.0 - k;
    if (l < corte)
        return A(vec2((n + l / max(corte, 1e-4)) / tablas, v.y)) * mix(1.0, 0.25, k * (0.4 + 0.6 * l / max(corte, 1e-4)));
    float r = (l - corte) / max(k, 1e-4);
    return B(vec2((n + r) / tablas, v.y)) * mix(0.25 + 0.35 * r, 1.0, k);
}

// Ondas que nacen al centro y deforman ambas imágenes mientras se cruzan.
vec3 oleaje(float p)
{
    vec2 c = (v - 0.5) * vec2(zona.x, 1.0);
    float r = length(c);
    float fuerza = sin(PI * p) * 0.035;
    vec2 dir = r > 1e-4 ? c / r : vec2(0.0);
    vec2 mov = dir * sin(r * 26.0 - p * 14.0) * fuerza / vec2(zona.x, 1.0);
    float m = suave((p * 1.5 - r * 0.5 / (0.5 * length(vec2(zona.x, 1.0)))));
    return mix(A(clamp(v + mov, 0.0, 1.0)), B(clamp(v + mov * (1.0 - p), 0.0, 1.0)), m);
}

// Se atraviesa la imagen que sale hasta llegar a la que entra.
vec3 acercamiento(float p)
{
    float e = suave(p);
    float m = smoothstep(0.35, 0.65, p);
    float estela = sin(PI * p) * 0.10;
    vec3 s = vec3(0.0);
    const int n = 12;
    for (int i = 0; i < n; ++i) {
        float f = 1.0 + estela * (float(i) / float(n - 1) - 0.5);
        vec2 pa = 0.5 + (v - 0.5) * f / (1.0 + e * 1.4);
        vec2 pb = 0.5 + (v - 0.5) * f * mix(0.55, 1.0, e);
        s += mix(A(clamp(pa, 0.0, 1.0)), B(clamp(pb, 0.0, 1.0)), m);
    }
    return s / float(n);
}

// Punto de la imagen que queda en `p` cuando la imagen va a `parte` del viaje.
vec2 deViaje(vec2 p, vec4 viaje, float parte)
{
    vec2 q = (p - 0.5 - viaje.xy * parte) * vec2(zona.x, 1.0);
    float g = -viaje.w * parte, c = cos(g), s = sin(g);
    q = vec2(q.x * c - q.y * s, q.x * s + q.y * c) / max(mix(1.0, viaje.z, parte), 0.001);
    return q / vec2(zona.x, 1.0) + 0.5;
}
float dentro(vec2 p)
{
    vec2 o = min(p, 1.0 - p) / max(fwidth(p), vec2(1e-6));
    return clamp(min(o.x, o.y) + 0.5, 0.0, 1.0);
}
float azar(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float manchas(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(azar(i), azar(i + vec2(1.0, 0.0)), f.x), mix(azar(i + vec2(0.0, 1.0)), azar(i + vec2(1.0, 1.0)), f.x), f.y);
}

// La que arma la persona: una cortina y el viaje de cada imagen.
vec3 propia(float p)
{
    float e = suave(p);
    vec2 pa = deViaje(v, sale, e), pb = deViaje(v, entra, 1.0 - e);
    int forma = int(cortina.x + 0.5);
    float m = 1.0;
    if (forma == 0) {
        m = e;
    } else if (forma > 1) {
        vec2 q = (v - 0.5) * vec2(zona.x, 1.0);
        vec2 h = vec2(zona.x, 1.0) * 0.5;
        float ca = cos(cortina.y), sa = sin(cortina.y);
        vec2 r = vec2(q.x * ca + q.y * sa, q.y * ca - q.x * sa);
        float d;
        if (forma == 2) d = r.x / (2.0 * (abs(ca) * h.x + abs(sa) * h.y)) + 0.5;
        else if (forma == 3) d = length(q) / length(h);
        else if (forma == 4) d = (abs(r.x) + abs(r.y)) / (h.x + h.y);
        else if (forma == 5) d = fract(atan(r.x, -r.y) / (2.0 * PI));
        else d = manchas(q * 5.0) * 0.6 + manchas(q * 13.0) * 0.4;
        if (cortina.w > 1.5 && forma < 6)
            d = fract(min(d, 0.9999) * cortina.w);
        float ancho = max(cortina.z, 0.003);
        m = smoothstep(0.0, ancho, p * (1.0 + ancho) - d);
    }
    vec3 fondo = A(clamp(pa, 0.0, 1.0)) * dentro(pa);
    return mix(fondo, B(clamp(pb, 0.0, 1.0)), m * dentro(pb));
}

vec3 aSrgb(vec3 c)
{
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-6)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 enPantalla(vec3 c)
{
    const float n = 33.0;
    vec3 q = clamp(c, 0.0, 1.0) * (n - 1.0);
    float z = min(floor(q.b), n - 2.0);
    vec2 p = vec2((q.r + 0.5) / (n * n), (q.g + 0.5) / n);
    return mix(textureLod(pantalla, p + vec2(z / n, 0.0), 0.0).rgb, textureLod(pantalla, p + vec2((z + 1.0) / n, 0.0), 0.0).rgb, q.b - z);
}

void main()
{
    int tipo = int(datos.y + 0.5);
    float p = datos.x;
    vec3 c;
    if (tipo == 0) c = A(v);
    else if (tipo == 2) c = barrido(p);
    else if (tipo == 3) c = papelPicado(p);
    else if (tipo == 4) c = biombo(p);
    else if (tipo == 5) c = oleaje(p);
    else if (tipo == 6) c = acercamiento(p);
    else if (tipo == 7) c = propia(p);
    else c = fundido(p);
    if (datos.z > 0.5) {
        vec4 m = texture(marca, lugar(v));
        c = m.rgb + c * (1.0 - m.a);
    }
    // Un grano menor que un nivel de color, para que los degradados suaves no salgan en franjas.
    float grano = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    if (datos.w > 1.5)
        c = vec3(dot(c, vec3(1.2249402, -0.2249402, 0.0)), dot(c, vec3(-0.0420569, 1.0420569, 0.0)),
                 dot(c, vec3(-0.0196376, -0.0786361, 1.0982736)));
    c = aSrgb(c);
    if (datos.w > 0.5 && datos.w < 1.5)
        c = enPantalla(c);
    color = vec4(c + grano / 255.0, 1.0);
}
