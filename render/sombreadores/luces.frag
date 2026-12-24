#version 440
#extension GL_GOOGLE_include_directive : require
// SPDX-License-Identifier: GPL-3.0-or-later
// Transiciones de luz, fuego y color.
#include "comun.glsl"

// Manchas de luz cálida, como película velada, que cruzan mientras cambia la imagen.
vec3 fugaDeLuz(float p)
{
    vec3 c = mix(A(v), B(v), smoothstep(0.32, 0.68, p));
    float fuerza = pow(campana(p), 1.4);
    float x = v.x - (p * 1.7 - 0.35) + (v.y - 0.5) * 0.35;
    float n = nubes(vec2(v.x * 1.6 - p * 1.5, v.y * 2.2 + p));
    float uno = exp(-x * x * 9.0) * (0.35 + 1.3 * n);
    float dos = exp(-(x + 0.32) * (x + 0.32) * 20.0) * (0.3 + n);
    float tres = exp(-(x - 0.3) * (x - 0.3) * 30.0) * n;
    vec3 l = vec3(1.0, 0.33, 0.05) * uno * 1.9 + vec3(1.0, 0.07, 0.16) * dos * 1.2 + vec3(1.0, 0.72, 0.28) * tres * 1.3;
    return c * (1.0 - 0.3 * fuerza) + l * fuerza;
}

// Las partes claras de la foto se encienden hasta llenar todo de luz.
vec3 destello(float p)
{
    float m = smoothstep(0.42, 0.58, p);
    float fuerza = pow(campana(p), 2.0);
    vec3 halo = vec3(0.0);
    for (int i = 0; i < 24; ++i) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 24.0) * 0.16 * fuerza;
        vec2 q = v + vec2(cos(a) / zona.x, sin(a)) * r;
        vec3 s = mix(Ap(q), Bp(q), m);
        halo += s * smoothstep(0.25, 0.8, luz(s) + 0.35 * fuerza);
    }
    vec3 c = mix(A(v), B(v), m) * (1.0 + fuerza) + halo / 24.0 * fuerza * 4.0;
    return mix(c, vec3(1.0, 0.96, 0.88), smoothstep(0.55, 1.0, fuerza) * 0.92);
}

// La foto se quema como papel, con la orilla al rojo vivo.
vec3 brasas(float p)
{
    vec2 q = centrado();
    float n = nubes(q * 3.4 + 5.0) * 0.62 + nubes(q * 11.0) * 0.18 + (1.0 - length(q) / length(vec2(zona.x, 1.0) * 0.5)) * 0.2;
    float d = 1.0 - n - mix(0.0, 1.0, pausado(p));
    float viva = smoothstep(0.0, 0.08, p) * smoothstep(1.0, 0.92, p);
    vec3 papel = A(v) * mix(1.0, smoothstep(0.0, 0.16, d), viva);
    papel = mix(papel, papel * vec3(1.0, 0.62, 0.35), smoothstep(0.28, 0.08, d) * viva);
    float parpadeo = 0.7 + 0.6 * manchas(q * 30.0 + p * 40.0);
    vec3 fuego = (vec3(1.0, 0.2, 0.02) * exp(-abs(d) * 60.0) * 1.5 + vec3(1.0, 0.75, 0.3) * exp(-abs(d) * 170.0) * 2.2) * parpadeo * viva;
    // Chispas que suben desde la orilla.
    vec2 g = vec2(q.x * 34.0 + sin(q.y * 9.0 + p * 6.0), q.y * 34.0 + p * 46.0);
    vec2 celda = floor(g);
    float chispa = step(0.93, azar(celda)) * smoothstep(0.24, 0.0, length(fract(g) - 0.3 - 0.4 * vec2(azar(celda + 3.0), azar(celda + 9.0))));
    fuego += vec3(1.0, 0.45, 0.1) * chispa * smoothstep(0.32, 0.0, abs(d + 0.1)) * viva * 5.0;
    return mix(B(v), papel, smoothstep(-0.004, 0.004, d)) + fuego;
}

// Todo se desenfoca en discos de luz y vuelve a enfocarse en la otra foto.
vec3 lucesFiesta(float p)
{
    float fuerza = campana(p), m = smoothstep(0.35, 0.65, p);
    vec3 s = vec3(0.0);
    float peso = 0.0;
    for (int i = 0; i < 40; ++i) {
        float a = float(i) * 2.39996 + azar(gl_FragCoord.xy) * 0.5, r = sqrt((float(i) + 0.5) / 40.0) * 0.085 * fuerza;
        vec2 q = v + vec2(cos(a) / zona.x, sin(a)) * r;
        vec3 x = mix(Ap(q), Bp(q), m);
        float w = 1.0 + pow(luz(x), 2.0) * 14.0 * fuerza;
        s += x * w;
        peso += w;
    }
    vec3 c = s / peso;
    vec2 q = centrado();
    for (int k = 0; k < 3; ++k) {
        float f = 2.6 + float(k) * 1.7;
        vec2 g = q * f + vec2(p * (0.5 + 0.35 * float(k)), -p * 0.7) + float(k) * 13.7;
        for (int j = 0; j < 4; ++j) {
            vec2 celda = floor(g - 0.5) + vec2(float(j - (j / 2) * 2), float(j / 2));
            float z = azar(celda + float(k) * 31.0);
            vec2 centro = celda + 0.25 + 0.5 * vec2(azar(celda + 1.7), azar(celda + 4.3));
            float radio = 0.2 + 0.26 * z;
            float d = length(g - centro);
            float disco = smoothstep(radio, radio - 0.035, d) * (0.45 + 0.55 * smoothstep(radio * 0.6, radio, d));
            vec3 t = mix(mix(tono(255.0, 190.0, 90.0), tono(255.0, 90.0, 140.0), step(0.45, z)), tono(120.0, 190.0, 255.0), step(0.8, z));
            c += t * disco * fuerza * fuerza * step(0.35, azar(celda + 8.8)) * 0.42;
        }
    }
    return c;
}

// La foto nueva se extiende como tinta en papel mojado.
vec3 tinta(float p)
{
    vec2 q = centrado();
    vec2 w = vec2(nubes(q * 2.3), nubes(q * 2.3 + 19.0)) - 0.5;
    float n = nubes(q * 3.6 + w * 3.2);
    float d = min(length(q - vec2(-0.32 * zona.x, -0.18)), min(length(q - vec2(0.27 * zona.x, 0.22)) + 0.08, length(q - vec2(0.05, -0.4)) + 0.16));
    d = d / length(vec2(zona.x, 1.0)) * 1.25 + (n - 0.5) * 0.85 + 0.12;
    float x = mix(-0.42, 1.35, pausado(p)) - d;
    float m = smoothstep(0.0, 0.10, x);
    float viva = campana(p);
    float orilla = exp(-abs(x - 0.03) * 34.0) * viva;
    vec3 lavada = mix(B(v), vec3(luz(B(v))) * vec3(0.55, 0.62, 0.95), smoothstep(0.42, 0.05, x) * 0.7 * viva);
    return mix(A(v), lavada, m) * (1.0 - vec3(0.85, 0.72, 0.42) * orilla);
}

// Señal que se rompe en bloques y colores.
vec3 fallaDigital(float p)
{
    float fuerza = campana(p), paso = floor(p * 16.0);
    float alto = mix(9.0, 26.0, azar(vec2(paso, 3.0)));
    float fila = floor(v.y * alto);
    float s = azar(vec2(fila, paso));
    float corre = (azar(vec2(fila + 5.0, paso)) - 0.5) * step(1.0 - 0.75 * fuerza, s) * 0.42 * fuerza;
    vec2 bloque = floor(vec2(v.x * 11.0, v.y * 8.0));
    float suelto = azar(bloque + paso * 1.7);
    vec2 q = v + vec2(corre, 0.0) + step(1.0 - 0.3 * fuerza, suelto) * (vec2(azar(bloque + paso), azar(bloque - paso)) - 0.5) * 0.22 * fuerza;
    float m = step(azar(vec2(fila, floor(v.x * 4.0) + paso)) * 0.6 + 0.2, p);
    float sep = 0.022 * fuerza * (0.4 + azar(vec2(paso, 1.0)));
    vec3 c;
    vec2 r = espejo(q + vec2(sep, 0.0)), g = espejo(q), b = espejo(q - vec2(sep, 0.0));
    c.r = mix(A(r).r, B(r).r, m);
    c.g = mix(A(g).g, B(g).g, m);
    c.b = mix(A(b).b, B(b).b, m);
    float raya = 0.5 + 0.5 * sin(v.y * 900.0);
    c *= 1.0 - 0.28 * raya * fuerza;
    return c + step(0.985 - 0.02 * fuerza, azar(vec2(fila * 3.0, paso + 9.0))) * vec3(0.1, 0.9, 1.0) * fuerza * 0.7;
}

// La imagen se repite en gajos que giran.
vec3 caleidoscopio(float p)
{
    float fuerza = suave(campana(p) * 1.15);
    vec2 q = centrado();
    float r = length(q), a = atan(q.y, q.x) + p * 2.4 * fuerza;
    float gajo = PI / 4.0;
    a = abs(mod(a, 2.0 * gajo) - gajo) + p * 1.2;
    vec2 k = vec2(cos(a), sin(a)) * r * (1.0 + 0.4 * fuerza);
    vec2 lugarNuevo = espejo(aImagen(k + vec2(0.18, 0.1) * p));
    float m = smoothstep(0.38, 0.62, p);
    vec3 plano = mix(A(v), B(v), m);
    vec3 roto = mix(A(lugarNuevo), B(lugarNuevo), m) * (1.0 + 0.25 * fuerza * cos(r * 24.0 - p * 12.0));
    // Los gajos nacen en el centro, cubren todo y se retiran hacia afuera.
    float lejos = r / length(vec2(zona.x, 1.0) * 0.5);
    float ver = smoothstep(0.0, 0.18, p * 3.6 - lejos) * smoothstep(0.0, 0.18, lejos - (p - 0.7) * 4.4);
    return mix(plano, roto, ver * step(0.0001, p) * step(p, 0.9999));
}

// La foto se deshace en polvo dorado.
vec3 polvoDeOro(float p)
{
    vec2 q = centrado();
    float n = nubes(q * 4.0) * 0.5 + (v.x * 0.75 + (1.0 - v.y) * 0.25) * 0.75;
    float d = n - mix(-0.1, 1.3, p);
    vec2 empuje = vec2(0.10, -0.06) * smoothstep(0.12, -0.02, d);
    vec3 c = mix(B(v), A(clamp(v - empuje, 0.0, 1.0)), smoothstep(-0.015, 0.03, d + (azar(floor(v * vec2(zona.x, 1.0) * 260.0)) - 0.5) * 0.1));
    float viva = smoothstep(0.0, 0.1, p) * smoothstep(1.0, 0.9, p);
    vec3 oro = vec3(0.0);
    for (int k = 0; k < 4; ++k) {
        float f = 26.0 + 19.0 * float(k);
        vec2 g = (q + vec2(-p * (0.35 + 0.12 * float(k)), p * 0.22)) * f;
        vec2 celda = floor(g);
        float z = azar(celda + float(k) * 17.0);
        vec2 centro = 0.25 + 0.5 * vec2(azar(celda + 2.0), azar(celda + 5.0));
        float punto = smoothstep(0.24 * z + 0.05, 0.0, length(fract(g) - centro));
        float brillo = 0.35 + 0.65 * sin(p * 50.0 * (0.5 + z) + z * 40.0);
        oro += mix(vec3(1.0, 0.46, 0.09), vec3(1.0, 0.86, 0.5), z) * punto * max(brillo, 0.0) * step(0.35, z);
    }
    return c + oro * (exp(-abs(d) * 9.0) * 2.6 + exp(-abs(d) * 45.0)) * viva + vec3(1.0, 0.6, 0.18) * exp(-abs(d) * 30.0) * 0.35 * viva;
}

// Estallidos en un cielo oscurecido; cada uno abre una ventana a la foto nueva.
vec3 fuegosArtificiales(float p)
{
    vec2 q = centrado();
    float fuerza = campana(p);
    float m = smoothstep(0.80, 0.97, p);
    vec3 chispas = vec3(0.0);
    for (int i = 0; i < 6; ++i) {
        float k = float(i);
        float t = (p - 0.04 - k * 0.105) / 0.42;
        if (t <= 0.0)
            continue;
        vec2 centro = vec2((azar(vec2(k, 1.0)) - 0.5) * 0.8 * zona.x, (azar(vec2(k, 7.0)) - 0.55) * 0.62);
        vec2 r = q - centro;
        r.y -= 0.10 * t * t;
        float lejos = length(r), alcance = 0.42 * (1.0 - exp(-3.2 * t));
        m = max(m, smoothstep(0.0, 0.06, alcance * (0.75 + t) - lejos + (nubes(q * 7.0 + k) - 0.5) * 0.12) * smoothstep(0.0, 0.12, t));
        float gajos = 30.0;
        float a = atan(r.y, r.x) / (2.0 * PI) * gajos + azar(vec2(k, 4.0));
        float cual = floor(a), z = azar(vec2(cual, k + 2.0));
        float punta = alcance * (0.72 + 0.28 * z);
        float ancho = abs(fract(a) - 0.5) * 2.0 * PI / gajos * max(lejos, 0.03);
        float cola = smoothstep(punta - 0.17, punta, lejos) * step(lejos, punta);
        float brillo = exp(-ancho * 300.0) * cola * 2.2 + exp(-length(vec2(ancho, lejos - punta)) * 110.0) * 5.0;
        vec3 color1 = mix(mix(tono(255.0, 60.0, 130.0), tono(255.0, 200.0, 60.0), step(0.34, azar(vec2(k, 9.0)))), tono(80.0, 200.0, 255.0), step(0.72, azar(vec2(k, 9.0))));
        chispas += mix(vec3(1.0, 0.9, 0.7), color1, smoothstep(0.0, 0.35, t)) * brillo * smoothstep(1.25, 0.5, t) * (0.6 + 0.4 * sin(z * 60.0 + p * 90.0));
        chispas += color1 * exp(-lejos * 9.0) * exp(-t * 6.0) * 1.2;
    }
    float noche = smoothstep(0.0, 0.18, p) * 0.72;
    vec3 c = mix(A(v) * (1.0 - noche), B(v) * (1.0 - 0.35 * fuerza), m * step(0.0001, p));
    return c + chispas * smoothstep(1.0, 0.85, p);
}

// Un prisma separa los colores mientras la imagen se acerca.
vec3 prisma(float p)
{
    float e = suave(p), fuerza = campana(p), m = smoothstep(0.35, 0.65, p);
    vec2 q = v - 0.5;
    vec3 s = vec3(0.0), peso = vec3(0.0);
    for (int i = 0; i < 18; ++i) {
        float x = float(i) / 17.0;
        vec3 w = max(vec3(0.0), 1.0 - abs(vec3(0.12, 0.5, 0.88) - x) * 2.6);
        float f = 1.0 + (x - 0.5) * 0.42 * fuerza;
        vec2 g = girar(q * vec2(zona.x, 1.0), (x - 0.5) * 0.10 * fuerza) / vec2(zona.x, 1.0) * f;
        s += mix(Ap(espejo(0.5 + g / (1.0 + e * 0.5))), Bp(espejo(0.5 + g / (1.5 - e * 0.5))), m) * w;
        peso += w;
    }
    return s / peso * (1.0 + 0.45 * fuerza * fuerza);
}

vec3 transicion(int tipo, float p)
{
    if (tipo == 10) return fugaDeLuz(p);
    if (tipo == 11) return destello(p);
    if (tipo == 12) return brasas(p);
    if (tipo == 13) return lucesFiesta(p);
    if (tipo == 14) return tinta(p);
    if (tipo == 15) return fallaDigital(p);
    if (tipo == 16) return caleidoscopio(p);
    if (tipo == 17) return polvoDeOro(p);
    if (tipo == 18) return fuegosArtificiales(p);
    return prisma(p);
}

#include "final.glsl"
