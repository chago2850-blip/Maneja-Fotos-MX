#version 440
#extension GL_GOOGLE_include_directive : require
// SPDX-License-Identifier: GPL-3.0-or-later
// Transiciones de papel, tela, flores y barro.
#include "comun.glsl"

// Una flor de cempasúchil de radio uno. Devuelve su color, y en alfa si cubre.
vec4 cempasuchil(vec2 q, float z)
{
    float r = length(q), a = atan(q.y, q.x);
    vec4 c = vec4(0.0);
    for (int k = 0; k < 5; ++k) {
        float tam = 1.0 - float(k) * 0.19;
        float n = 15.0 - float(k) * 2.0;
        float x = fract((a + float(k) * 0.7 + z * 6.0) / (2.0 * PI) * n) - 0.5;
        float orilla = tam * (0.80 + 0.20 * sqrt(max(0.0, 1.0 - 4.0 * x * x)) + 0.025 * cos(x * 44.0));
        float ve = smoothstep(0.02, -0.02, r - orilla);
        float sombra = (0.42 + 0.58 * smoothstep(tam * 0.45, tam, r)) * (1.0 - 0.45 * pow(abs(x) * 2.0, 3.0));
        vec3 t = mix(tono(255.0, 98.0, 0.0), tono(255.0, 176.0, 18.0), clamp(float(k) * 0.2 + z * 0.45, 0.0, 1.0));
        c = mix(c, vec4(t * sombra, 1.0), ve);
    }
    return c;
}
vec3 flores(float p)
{
    vec2 q = centrado();
    vec3 c = p < 0.5 ? A(v) : B(v);
    float paso = 0.27;
    vec2 base = floor(q / paso);
    // Dos capas de flores: la segunda tapa los huecos de la primera.
    for (int capa = 0; capa < 2; ++capa) {
        for (int i = 0; i < 9; ++i) {
            vec2 celda = base + vec2(float(i - (i / 3) * 3 - 1), float(i / 3 - 1));
            float z = azar(celda + float(capa) * 40.0);
            vec2 centro = (celda + 0.5 + (vec2(z, azar(celda + 6.0 + float(capa))) - 0.5) * 0.35 + (capa == 0 ? 0.0 : 0.5)) * paso;
            float turno = clamp(length(centro) / length(vec2(zona.x, 1.0) * 0.5), 0.0, 1.0);
            float abre = suave((p - 0.17 * turno - 0.04 * z) / 0.26), cierra = suave((p - 0.55 - 0.17 * (1.0 - turno) - 0.04 * z) / 0.22);
            float radio = paso * 0.98 * abre * (1.0 - cierra);
            if (radio < 0.002)
                continue;
            vec2 r = girar(q - centro, (p - 0.5) * 2.2 * (z - 0.5)) / radio;
            c *= 1.0 - 0.35 * smoothstep(1.25, 0.8, length(r - vec2(0.0, 0.08)));
            vec4 f = cempasuchil(r, z);
            c = mix(c, f.rgb, f.a);
        }
    }
    return c;
}

vec3 fiesta(float t)
{
    if (t < 0.2) return tono(216.0, 30.0, 114.0);
    if (t < 0.4) return tono(255.0, 201.0, 60.0);
    if (t < 0.6) return tono(0.0, 160.0, 150.0);
    if (t < 0.8) return tono(120.0, 60.0, 170.0);
    return tono(245.0, 90.0, 40.0);
}

vec3 confeti(float p)
{
    vec2 q = centrado();
    float corte = v.y + (nubes(q * 5.0) - 0.5) * 0.3;
    float m = smoothstep(0.0, 0.14, mix(-0.32, 1.32, suave(p)) - corte);
    vec3 c = mix(A(v), B(v), m);
    float viva = smoothstep(0.0, 0.08, p) * smoothstep(1.0, 0.86, p);
    for (int k = 0; k < 4; ++k) {
        float f = 15.0 - 2.6 * float(k), cae = p * (1.5 + 0.35 * float(k));
        vec2 g = (q + vec2(sin(q.y * 4.0 + p * 5.0 + float(k)) * 0.03, -cae)) * f + float(k) * 7.7;
        vec2 celda = floor(g);
        float z = azar(celda), w = azar(celda + 11.0);
        if (w < 0.38)
            continue;
        vec2 r = girar(fract(g) - 0.5, z * 6.28 + p * 9.0 * (w - 0.5));
        float vuelta = cos(p * 22.0 * (0.5 + z) + w * 20.0);
        r.y /= max(abs(vuelta), 0.08);
        float d = z < 0.3 ? length(r) - 0.22 : max(abs(r.x) - 0.26, abs(r.y) - 0.15);
        // Solo hay confeti cerca del frente que baja.
        float cerca = smoothstep(0.62, 0.12, abs(v.y - mix(-0.25, 1.25, p)));
        c = mix(c, fiesta(fract(z * 7.3)) * (0.55 + 0.45 * abs(vuelta)) + pow(abs(vuelta), 12.0) * 0.15, smoothstep(0.02, -0.02, d) * viva * step(0.15 + azar(celda + 21.0) * 0.7, cerca));
    }
    return c;
}

// La foto se rasga de arriba abajo y cada mitad se va por su lado.
vec3 rasgado(float p)
{
    vec2 q = centrado();
    float e = p * p * (1.6 - 0.6 * p), viva = smoothstep(0.0, 0.03, p);
    vec3 c = B(v);
    float cerca = 1.0;
    vec3 hoja[2];
    float ve[2];
    for (int i = 0; i < 2; ++i) {
        float lado = i == 0 ? -1.0 : 1.0;
        vec2 r = girar(q - vec2(lado * e * (zona.x * 0.62 + 0.12), e * 0.12), -lado * e * 0.35);
        float linea = (manchas(vec2(r.y * 5.0, 2.0)) - 0.5) * 0.14 + (manchas(vec2(r.y * 23.0, 8.0)) - 0.5) * 0.035 + (manchas(vec2(r.y * 90.0, 5.0)) - 0.5) * 0.012;
        float d = (r.x - linea) * lado; // positivo hacia adentro de la mitad
        float fibra = (0.012 + 0.03 * manchas(vec2(r.y * 14.0, float(i) * 9.0))) * viva;
        vec2 u = aImagen(r);
        vec3 foto = Ap(u);
        vec3 papel = vec3(0.86, 0.83, 0.77) * (0.8 + 0.3 * manchas(r * 160.0));
        hoja[i] = mix(papel, foto, smoothstep(fibra - 0.004, fibra + 0.002, d));
        // Recortada por la línea y por las orillas de la foto.
        ve[i] = smoothstep(-0.001, 0.001, d) * adentro(u);
        vec2 fuera = max(abs(r - vec2(0.0, 0.015)) - vec2(zona.x, 1.0) * 0.5, 0.0);
        cerca *= 1.0 - 0.6 * exp(-max(max(-d, 0.0), length(fuera)) * 26.0) * viva * smoothstep(1.0, 0.85, p);
    }
    c *= cerca;
    c = mix(c, hoja[0], ve[0]);
    return mix(c, hoja[1], ve[1]);
}

// Pasa un sarape de colores tejidos y detrás queda la foto nueva.
vec3 sarape(float p)
{
    vec2 q = centrado();
    float ancho = 0.95;
    float largo = zona.x * 0.94 + 0.34;
    float s = (q.x * 0.94 - q.y * 0.34) + largo * 0.5;
    float onda = sin(q.y * 6.0 + p * 7.0) * 0.012;
    float d = suave(p) * (largo + ancho + 0.1) - 0.05 - s + onda;
    if (d <= 0.0)
        return A(v) * (1.0 - 0.5 * exp(d * 26.0) * smoothstep(0.0, 0.04, p));
    if (d >= ancho)
        return B(v) * (1.0 - 0.5 * exp((ancho - d) * 26.0) * smoothstep(1.0, 0.94, p));
    float x = d / ancho * 13.0;
    float fila = floor(x), l = fract(x), y = q.y * 0.94 + q.x * 0.34;
    vec3 c = fiesta(fract(fila * 0.377 + 0.05));
    float grueso = azar(vec2(fila, 2.0));
    if (grueso > 0.55) {
        float diente = abs(fract(y * 9.0) - 0.5) * 2.0;
        c = mix(c, tono(255.0, 246.0, 229.0), smoothstep(0.04, -0.04, abs(l - 0.5) - 0.32 * diente));
        c = mix(c, tono(58.0, 16.0, 41.0), smoothstep(0.04, -0.04, abs(l - 0.5) - 0.32 * diente + 0.17));
    } else if (grueso > 0.25) {
        c = mix(c, tono(255.0, 246.0, 229.0), smoothstep(0.03, -0.03, abs(abs(l - 0.5) - 0.28) - 0.05));
    }
    // El tejido y los pliegues.
    c *= 0.80 + 0.20 * sin(y * 520.0) * sin(d * 640.0);
    return c * (0.78 + 0.30 * sin(d * 13.0 + y * 2.0 + p * 4.0));
}

// Un azulejo pintado a mano; q va de -0.5 a 0.5.
vec3 azulejo(vec2 q, float cual)
{
    vec3 crema = tono(250.0, 244.0, 228.0), azul = tono(24.0, 62.0, 150.0), ocre = tono(240.0, 165.0, 30.0), barro = tono(196.0, 78.0, 36.0);
    float r = length(q), a = atan(q.y, q.x);
    vec3 c = crema;
    float petalo = r - 0.33 * (0.55 + 0.45 * abs(cos(a * 4.0)));
    c = mix(c, azul, smoothstep(0.012, -0.012, petalo));
    c = mix(c, cual < 0.5 ? ocre : crema, smoothstep(0.012, -0.012, petalo + 0.055));
    c = mix(c, cual < 0.5 ? barro : azul, smoothstep(0.012, -0.012, r - 0.115));
    c = mix(c, crema, smoothstep(0.012, -0.012, r - 0.05));
    vec2 e = 0.5 - abs(q);
    c = mix(c, azul, smoothstep(0.012, -0.012, abs(length(e) - 0.24) - 0.022));
    c = mix(c, ocre, smoothstep(0.012, -0.012, length(e) - 0.13));
    c *= 0.93 + 0.1 * manchas(q * 24.0 + cual * 9.0);
    return c * smoothstep(0.0, 0.025, min(e.x, e.y));
}
vec3 talavera(float p)
{
    float filas = 5.0;
    vec2 n = vec2(floor(filas * zona.x + 0.5), filas), g = v * n, celda = floor(g), l = fract(g) - 0.5;
    float turno = clamp(length(celda + 0.5 - n * 0.5) / length(n * 0.5), 0.0, 1.0);
    float k = clamp((p * 1.5 - turno * 0.5) / 1.0, 0.0, 1.0);
    // Dos medias vueltas: de la foto al azulejo y del azulejo a la foto nueva.
    float uno = suave(k / 0.36), dos = suave((k - 0.64) / 0.36);
    float c = uno < 1.0 ? cos(uno * PI) : cos(dos * PI);
    vec2 u = mod(celda.x + celda.y, 2.0) < 0.5 ? vec2(l.x / max(abs(c), 0.02), l.y) : vec2(l.x, l.y / max(abs(c), 0.02));
    vec2 foto = (celda + clamp(u, -0.5, 0.5) + 0.5) / n;
    vec3 barro = azulejo(clamp(u, -0.5, 0.5), mod(celda.x + celda.y, 2.0));
    vec3 s;
    if (uno < 1.0) s = c >= 0.0 ? Ap(foto) : barro;
    else s = c >= 0.0 ? barro : Bp(foto);
    s *= mix(0.45, 1.0, abs(c));
    return mix(vec3(0.010, 0.006, 0.008), s, k <= 0.0 || k >= 1.0 ? 1.0 : smoothstep(0.505, 0.495, max(abs(u.x), abs(u.y))));
}

// La foto es un telón que se recoge a los lados.
vec3 telon(float p)
{
    float lado = v.x < 0.5 ? 0.0 : 1.0;
    float x = lado < 0.5 ? v.x : 1.0 - v.x; // desde la orilla, de 0 a 0.5
    float abre = suave(p * 1.32 - 0.32 * (1.0 - v.y) * (1.0 - p));
    abre = p >= 1.0 ? 1.0 : abre;
    float ancho = 0.5 * (1.0 - abre) + 0.02 * sin(v.y * 7.0 + p * 9.0) * campana(p);
    vec3 c = B(v) * mix(1.0, 0.35 + 0.65 * smoothstep(0.0, 0.16, x - ancho), smoothstep(0.0, 0.05, p) * smoothstep(1.0, 0.85, p));
    if (ancho <= 0.001)
        return c;
    float u = x / ancho * 0.5;
    float pliegue = sin(u * 62.0 + sin(v.y * 3.0 + p * 6.0) * 0.8);
    float hondo = smoothstep(0.0, 0.35, abre);
    vec2 foto = vec2(lado < 0.5 ? u : 1.0 - u, v.y + pliegue * 0.010 * hondo);
    vec3 tela = Ap(foto) * (1.0 - hondo * (0.34 - 0.40 * pliegue));
    return mix(c, tela, smoothstep(0.001, -0.001, x - ancho) * step(u, 0.5));
}

// La foto nueva se pinta a brochazos.
vec3 brochazos(float p)
{
    vec2 q = centrado();
    float filas = 6.0;
    float m = smoothstep(0.86, 1.0, p), relieve = 0.0;
    for (int i = 0; i < 8; ++i) {
        float k = float(i) - 0.5;
        float y = v.y - k / filas - 0.03 * sin(v.x * 3.0 + k * 2.0) - (v.x - 0.5) * 0.10;
        float sentido = mod(float(i), 2.0) < 0.5 ? v.x : 1.0 - v.x;
        float t = (p * 1.18 - float(i) * 0.085) / 0.42;
        float cerdas = manchas(vec2(y * 230.0, sentido * 5.0 + k * 7.0)), finas = manchas(vec2(y * 620.0, sentido * 11.0 + k));
        float punta = t * 1.35 - sentido - cerdas * 0.24;
        float borde = 0.5 / filas * 1.55 - abs(y) - (manchas(vec2(sentido * 9.0, k * 3.0)) - 0.4) * 0.03 - finas * 0.012;
        float seco = smoothstep(0.0, 0.45, punta + 0.25 - finas * 0.3 * smoothstep(0.45, 1.0, sentido));
        float s = smoothstep(0.0, 0.02, punta) * smoothstep(0.0, 0.006, borde) * step(0.12, seco);
        m = max(m, s);
        relieve = mix(relieve, (cerdas * 0.6 + finas * 0.4 - 0.5), s);
    }
    return mix(A(v), B(v) * (1.0 + relieve * 0.75 * smoothstep(1.0, 0.72, p)), m * step(0.0001, p));
}

// Celdas de panal que se encienden al abrirse.
vec3 panal(float p)
{
    vec2 q = centrado() * 7.0;
    const vec2 s = vec2(1.0, 1.7320508);
    vec2 a = mod(q, s) - s * 0.5, b = mod(q - s * 0.5, s) - s * 0.5;
    vec2 l = dot(a, a) < dot(b, b) ? a : b;
    vec2 centro = q - l;
    vec2 c = abs(l);
    float d = max(dot(c, vec2(0.5, 0.8660254)), c.x); // 0.5 en la orilla
    float turno = length(centro) / (length(vec2(zona.x, 1.0)) * 3.5);
    float k = clamp((p * 1.55 - clamp(turno, 0.0, 1.0) - azar(floor(centro * 2.0 + 0.5)) * 0.12) / 0.43, 0.0, 1.0);
    float abre = suave(k) * 0.52;
    vec2 u = aImagen((centro + l * mix(0.55, 1.0, suave(k))) / 7.0);
    float viva = campana(k);
    vec3 r = mix(A(v) * (1.0 - 0.6 * viva), Bp(u), k >= 1.0 ? 1.0 : smoothstep(0.012, -0.012, d - abre) * step(0.001, k));
    r += vec3(1.0, 0.52, 0.08) * exp(-abs(d - abre) * 34.0) * viva * 2.2;
    return r + vec3(1.0, 0.75, 0.3) * smoothstep(0.45, 0.5, d) * viva * 0.35;
}

vec3 transicion(int tipo, float p)
{
    if (tipo == 30) return flores(p);
    if (tipo == 31) return confeti(p);
    if (tipo == 32) return rasgado(p);
    if (tipo == 33) return sarape(p);
    if (tipo == 34) return talavera(p);
    if (tipo == 35) return telon(p);
    if (tipo == 36) return brochazos(p);
    return panal(p);
}

#include "final.glsl"
