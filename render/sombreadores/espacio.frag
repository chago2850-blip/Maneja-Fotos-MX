#version 440
#extension GL_GOOGLE_include_directive : require
// SPDX-License-Identifier: GPL-3.0-or-later
// Transiciones con movimiento de cámara y profundidad.
#include "comun.glsl"

const float lejosCamara = 1.9; // la cámara mira a la pantalla desde esta distancia

// Dónde toca la vista a una hoja con centro `c` y lados `x` e `y`. Devuelve la distancia, o 1000 si no la toca.
float hoja(vec2 q, vec3 c, vec3 x, vec3 y, out vec2 donde)
{
    vec3 o = vec3(0.0, 0.0, -lejosCamara), d = vec3(q, lejosCamara), n = cross(x, y);
    float k = dot(d, n);
    donde = vec2(-1.0);
    if (abs(k) < 1e-5)
        return 1000.0;
    float t = dot(c - o, n) / k;
    if (t <= 0.05)
        return 1000.0;
    vec3 h = o + d * t - c;
    donde = vec2(dot(h, x) / zona.x, dot(h, y)) + 0.5;
    return t;
}
vec3 escenario(vec2 q) { return mix(vec3(0.030, 0.024, 0.034), vec3(0.003, 0.002, 0.004), smoothstep(0.1, 1.0, length(q))); }

vec3 cubo(float p)
{
    vec2 q = centrado();
    float a = suave(p) * PI * 0.5, c = cos(a), s = sin(a), mitad = zona.x * 0.5;
    float atras = mitad + campana(p) * 0.55;
    vec3 giroX = vec3(c, 0.0, s), giroZ = vec3(-s, 0.0, c);
    vec3 centro = vec3(0.0, 0.0, atras);
    vec2 ua, ub;
    float da = hoja(q, centro - giroZ * mitad, giroX, vec3(0.0, 1.0, 0.0), ua);
    float db = hoja(q, centro - giroX * mitad, -giroZ, vec3(0.0, 1.0, 0.0), ub);
    float va = adentro(ua) * step(da, 900.0) * step(0.001, c), vb = adentro(ub) * step(db, 900.0) * step(0.001, s);
    vec3 ca = A(clamp(ua, 0.0, 1.0)) * mix(0.25, 1.0, c), cb = B(clamp(ub, 0.0, 1.0)) * mix(0.25, 1.0, s);
    vec3 r = escenario(q);
    if (da > db)
        return mix(mix(r, ca, va), cb, vb);
    return mix(mix(r, cb, vb), ca, va);
}

// La hoja se enrolla y se levanta desde la esquina.
vec3 pagina(float p)
{
    vec2 q = centrado();
    vec2 dir = normalize(vec2(1.0, 0.32));
    float tope = 0.5 * (zona.x * dir.x + dir.y), r = 0.13;
    float eje = mix(tope, -tope - r * 1.1, suave(p));
    float s = dot(q, dir), d = s - eje;
    vec3 abajo = B(v) * mix(1.0, 0.35 + 0.65 * smoothstep(r * 0.9, r * 3.2, d), smoothstep(1.0, 0.9, p));
    if (d > r)
        return abajo;
    float t = asin(clamp(d / r, -1.0, 1.0));
    float vuelta = d > 0.0 ? (PI - t) * r : PI * r - d;
    vec2 pb = aImagen(q + dir * (eje + vuelta - s));
    vec2 pa = d > 0.0 ? aImagen(q + dir * (eje + t * r - s)) : v;
    vec3 frente = A(clamp(pa, 0.0, 1.0));
    if (d > 0.0)
        frente *= 0.55 + 0.45 * cos(t);
    else
        frente *= 1.0 - 0.45 * exp(d * 9.0) * smoothstep(0.0, 0.05, p);
    vec3 c = mix(abajo, frente, adentro(pa));
    // El reverso: papel crema con la foto que se trasluce.
    vec3 reverso = mix(vec3(0.82, 0.76, 0.66), A(clamp(pb, 0.0, 1.0)), 0.16);
    reverso *= d > 0.0 ? 0.62 + 0.5 * cos(t * 0.9) : 1.0 - 0.18 * exp(d * 14.0);
    return mix(c, reverso, adentro(pb) * step(0.0005, p));
}

// La foto se abre en dos puertas hacia quien mira.
vec3 puertas(float p)
{
    vec2 q = centrado();
    float e = suave(p), a = e * 1.72;
    vec2 pb = aImagen(q * mix(1.28, 1.0, e));
    vec3 c = B(espejo(pb)) * mix(0.12, 1.0, smoothstep(0.05, 0.95, p));
    for (int i = 0; i < 2; ++i) {
        float lado = i == 0 ? -1.0 : 1.0;
        vec3 x = vec3(cos(a), 0.0, lado * sin(a));
        vec3 bisagra = vec3(lado * zona.x * 0.5, 0.0, 0.0);
        vec2 u;
        float t = hoja(q, bisagra - lado * x * zona.x * 0.5, x, vec3(0.0, 1.0, 0.0), u);
        float media = lado < 0.0 ? step(u.x, 0.5) : step(0.5, u.x);
        float cerca = abs(u.x - 0.5);
        vec3 puerta = Ap(u) * (1.0 - 0.55 * sin(min(a, PI * 0.5)));
        puerta += vec3(1.0, 0.85, 0.6) * exp(-cerca * 60.0) * 0.5 * campana(p);
        c = mix(c, puerta, media * adentro(u) * step(t, 900.0) * step(a, PI * 0.5));
    }
    return c;
}

// La cámara salta de una foto a la otra tan rápido que deja estela.
vec3 latigazo(float p)
{
    float e = p < 0.5 ? 16.0 * p * p * p * p * p : 1.0 - pow(2.0 - 2.0 * p, 5.0) / 2.0;
    float rapidez = pow(campana(p), 3.0) * 0.55;
    vec3 s = vec3(0.0);
    for (int i = 0; i < 28; ++i) {
        float f = (float(i) + azar(gl_FragCoord.xy) * 0.9) / 28.0 - 0.5;
        float x = v.x + e * 2.0 + f * rapidez;
        float y = v.y + 0.05 * campana(p) * sin(x * 3.0);
        // Entre las dos fotos pasa un tramo en espejo, para que el viaje se sienta largo.
        s += x < 1.0 ? Ap(vec2(abs(x), y)) : x < 1.5 ? Ap(vec2(2.0 - x, y)) : x < 2.0 ? Bp(vec2(2.0 - x, y)) : Bp(vec2(1.0 - abs(x - 3.0), y));
    }
    return s / 28.0;
}

vec3 torbellino(float p)
{
    vec2 q = centrado();
    float e = p < 0.5 ? 8.0 * p * p * p * p : 1.0 - pow(2.0 - 2.0 * p, 4.0) / 2.0;
    float rapidez = pow(campana(p), 2.0), m = smoothstep(0.44, 0.56, p);
    vec3 s = vec3(0.0);
    for (int i = 0; i < 24; ++i) {
        float f = (float(i) + azar(gl_FragCoord.xy) * 0.9) / 24.0 - 0.5;
        float g = f * 0.75 * rapidez;
        vec2 a = girar(q, e * 2.6 + g) / (1.0 + e * 0.9 + f * 0.12 * rapidez), b = girar(q, (e - 1.0) * 2.6 + g) / (1.0 + (1.0 - e) * 0.9 + f * 0.12 * rapidez);
        s += mix(Ap(espejo(aImagen(a))), Bp(espejo(aImagen(b))), m);
    }
    return s / 24.0;
}

// La cámara se aleja, recorre una sala donde cuelgan las fotos y se acerca a la siguiente.
vec3 exhibicion(float p)
{
    vec2 q = centrado();
    float lejos = 1.0 + 0.85 * smoothstep(0.0, 0.32, p) * smoothstep(1.0, 0.68, p);
    float paso = zona.x * 1.22;
    vec2 m = q * lejos + vec2(suave((p - 0.2) / 0.6) * paso, 0.0);
    m.y += (lejos - 1.0) * 0.10;
    float viva = smoothstep(1.0, 1.25, lejos);
    float piso = 0.62;
    vec3 c = mix(vec3(0.052, 0.040, 0.048), vec3(0.012, 0.009, 0.012), smoothstep(-0.2, 1.1, abs(m.y)));
    float x = min(abs(m.x), abs(m.x - paso));
    c += vec3(0.55, 0.38, 0.22) * exp(-pow(x / zona.x * 1.7, 2.0) * 3.0) * smoothstep(0.62, -1.1, m.y) * 0.34;
    float reflejo = 0.0;
    vec2 g = m;
    if (m.y > piso) {
        g.y = 2.0 * piso - m.y;
        reflejo = 1.0;
        c = vec3(0.008, 0.006, 0.008);
    }
    vec2 pa = aImagen(g), pb = aImagen(g - vec2(paso, 0.0));
    vec2 oa = max(abs(g) - vec2(zona.x, 1.0) * 0.5, 0.0), ob = max(abs(g - vec2(paso, 0.0)) - vec2(zona.x, 1.0) * 0.5, 0.0);
    c *= 1.0 - 0.75 * exp(-min(length(oa), length(ob)) * 22.0) * (1.0 - reflejo);
    vec3 foto = mix(c, Ap(pa), adentro(pa));
    foto = mix(foto, Bp(pb), adentro(pb));
    return mix(foto, mix(c, foto, 0.28 * exp(-(m.y - piso) * 4.0)), reflejo * max(viva, step(1.0001, lejos)));
}

vec3 voltear(float p)
{
    vec2 q = centrado();
    float a = suave(p) * PI, c = cos(a), s = sin(a);
    vec3 inclina = normalize(vec3(0.0, 1.0, 0.18 * campana(p)));
    vec2 u;
    float t = hoja(q, vec3(0.0, 0.0, 0.75 * campana(p)), vec3(c, 0.0, s), inclina, u);
    float ve = adentro(u) * step(t, 900.0);
    vec3 foto = c >= 0.0 ? A(clamp(u, 0.0, 1.0)) : B(clamp(vec2(1.0 - u.x, u.y), 0.0, 1.0));
    float brillo = pow(max(0.0, 1.0 - abs(u.x - 0.5 - (p - 0.5) * 2.0) * 2.5), 3.0) * campana(p);
    foto = foto * mix(0.3, 1.0, abs(c)) + brillo * 0.35;
    return mix(escenario(q), foto, ve);
}

// Un muro de losetas que giran en ola.
vec3 mosaico(float p)
{
    float filas = 6.0;
    vec2 n = vec2(floor(filas * zona.x + 0.5), filas);
    vec2 g = v * n, celda = floor(g), l = fract(g) - 0.5;
    float turno = (celda.x / n.x + celda.y / n.y) * 0.5 + (azar(celda) - 0.5) * 0.12;
    float k = suave((p * 1.55 - clamp(turno, 0.0, 1.0)) / 0.55), a = k * PI;
    float c = cos(a), s = sin(a);
    // Perspectiva de cada loseta por separado.
    float f = 1.0 / max(abs(c) + l.x * s * 0.9, 0.02);
    vec2 u = vec2(l.x * f, l.y * (1.0 + l.x * f * s * 0.45) * (1.0 + 0.25 * s));
    float ve = smoothstep(0.51, 0.49, max(abs(u.x), abs(u.y)));
    vec2 lugarFoto = (celda + clamp(u, -0.5, 0.5) + 0.5) / n;
    vec3 foto = c >= 0.0 ? Ap(lugarFoto) : Bp(lugarFoto);
    foto = foto * mix(0.35, 1.0, abs(c)) + pow(max(s, 0.0), 8.0) * 0.12;
    return mix(vec3(0.006, 0.005, 0.007), foto, k <= 0.0 || k >= 1.0 ? 1.0 : ve);
}

// Burbujas de cristal que traen dentro la foto nueva.
vec3 burbujas(float p)
{
    vec2 q = centrado();
    float todo = length(vec2(zona.x, 1.0)) * 0.5;
    vec3 c = A(v);
    for (int i = 0; i < 9; ++i) {
        float k = float(i), z = azar(vec2(k, 2.0));
        float t = i == 8 ? (p - 0.28) / 0.72 : (p - z * 0.28) / 0.85;
        if (t <= 0.0)
            continue;
        vec2 centro = i == 8 ? vec2(0.0) : vec2((azar(vec2(k, 5.0)) - 0.5) * zona.x, 0.75 - t * (0.9 + 0.6 * z)) + vec2(sin(t * 9.0 + k) * 0.03, 0.0);
        float radio = i == 8 ? (todo * 1.12) * t * t * (3.0 - 2.0 * t) : (0.07 + 0.12 * azar(vec2(k, 8.0))) * smoothstep(0.0, 0.3, t);
        vec2 r = (q - centro) / max(radio, 1e-4);
        float d = length(r);
        if (d >= 1.0)
            continue;
        float cristal = i == 8 ? smoothstep(1.0, 0.8, p) : 1.0;
        float hondo = sqrt(1.0 - d * d);
        float dobla = pow(1.0 - hondo, 1.6) * 0.55 * cristal;
        vec3 b = Bp(espejo(aImagen(q - r * radio * dobla * 1.3)));
        b += (vec3(0.5, 0.75, 1.0) * pow(d, 7.0) * (0.5 + 0.5 * sin(atan(r.y, r.x) * 2.0 + vec3(0.0, 2.0, 4.0))) * 0.8
              + smoothstep(0.24, 0.0, length((r - vec2(-0.42, -0.5)) * vec2(1.0, 1.5))) * 0.75) * cristal;
        c = mix(c, b, smoothstep(1.0, 0.985, d));
    }
    return c;
}

vec3 remolino(float p)
{
    vec2 q = centrado();
    float r = length(q) / (length(vec2(zona.x, 1.0)) * 0.5), fuerza = campana(p);
    float a = 7.0 * fuerza * fuerza * pow(max(0.0, 1.0 - r), 2.0);
    vec2 u = espejo(aImagen(girar(q, a) * (1.0 + 0.35 * fuerza * (1.0 - r))));
    float m = smoothstep(0.0, 0.3, p * 1.3 - r);
    return mix(A(u), B(u), m) * (1.0 - 0.55 * fuerza * exp(-r * 9.0));
}

vec3 transicion(int tipo, float p)
{
    if (tipo == 20) return cubo(p);
    if (tipo == 21) return pagina(p);
    if (tipo == 22) return puertas(p);
    if (tipo == 23) return latigazo(p);
    if (tipo == 24) return torbellino(p);
    if (tipo == 25) return exhibicion(p);
    if (tipo == 26) return voltear(p);
    if (tipo == 27) return mosaico(p);
    if (tipo == 28) return burbujas(p);
    return remolino(p);
}

#include "final.glsl"
