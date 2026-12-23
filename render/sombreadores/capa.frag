#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
// Una capa: textura o color, con ajustes, desenfoque, silueta y borde. Sale en luz lineal y premultiplicada.
layout(location = 0) in vec2 v;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;    // parte de la textura que se usa: x, y, ancho, alto
    vec4 datos;   // x: opacidad, y: 1 si la textura es opaca y está en sRGB, z: 0 textura, 1 color, 2 sombra, w: 1 si hay ajustes
    vec4 medida;  // xy: margen, zw: tamaño de la capa en píxeles del lienzo
    vec4 tono;    // brillo, contraste, saturación, temperatura
    vec4 efecto;  // tinte, viñeta, radio del desenfoque en píxeles, desplazamiento de la sombra
    vec4 forma;   // número, esquinas, suavizado y borde, en píxeles
    vec4 borde;   // color lineal, alfa
    vec4 color1;  // lineal, alfa
    vec4 color2;
    vec4 relleno; // x: tipo, yz: dirección
    vec4 textura; // xy: tamaño en puntos
};
layout(binding = 1) uniform sampler2D imagen;

vec3 aLineal(vec3 c)
{
    return mix(c / 12.92, pow((max(c, 0.0) + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}
vec3 aSrgb(vec3 c)
{
    return mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-6)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec4 leer(vec2 p)
{
    vec4 c = texture(imagen, p);
    return datos.y > 0.5 ? vec4(aLineal(c.rgb), 1.0) : c;
}

// Disco de muestras en espiral con peso de campana; el nivel de detalle cubre el espacio entre ellas.
vec4 desenfocar(vec2 centro, float radio)
{
    vec2 r = radio / medida.zw;
    vec2 puntos = r * zona.zw * textura.xy;
    float nivel = log2(max(1.0, max(puntos.x, puntos.y) * 0.3));
    vec4 s = vec4(0.0);
    float suma = 0.0;
    const int n = 48;
    for (int i = 0; i < n; ++i) {
        float d = sqrt((float(i) + 0.5) / float(n));
        float a = float(i) * 2.39996323;
        vec2 q = centro + vec2(cos(a), sin(a)) * d * r;
        float peso = exp(-2.5 * d * d);
        suma += peso;
        // Con margen, afuera de la capa no hay nada; sin él, se prolonga la orilla.
        if (medida.x > 0.0 && (min(q.x, q.y) < 0.0 || max(q.x, q.y) > 1.0))
            continue;
        vec4 c = textureLod(imagen, zona.xy + clamp(q, 0.0, 1.0) * zona.zw, nivel);
        s += (datos.y > 0.5 ? vec4(aLineal(c.rgb), 1.0) : c) * peso;
    }
    return s / suma;
}

// Distancia a la orilla en píxeles; negativa adentro. `p` se mide desde el centro.
float distancia(vec2 p)
{
    vec2 h = medida.zw * 0.5;
    float r = min(h.x, h.y);
    int f = int(forma.x + 0.5);
    if (f == 1)
        return length(p) - r;
    if (f == 2) {
        float a = length(p / h), b = length(p / (h * h));
        return b > 0.0 ? a * (a - 1.0) / b : -r;
    }
    if (f == 3)
        return (abs(p.x) / h.x + abs(p.y) / h.y - 1.0) * h.x * h.y / length(h);
    if (f == 4) {
        vec2 q = abs(p);
        return max(q.x * 0.8660254 + q.y * 0.5, q.y) - r * 0.8660254;
    }
    if (f == 5) {
        const vec2 k1 = vec2(0.809016994, -0.587785252);
        const vec2 k2 = vec2(-0.809016994, -0.587785252);
        vec2 q = vec2(abs(p.x), -p.y - r * 0.05);
        q -= 2.0 * max(dot(k1, q), 0.0) * k1;
        q -= 2.0 * max(dot(k2, q), 0.0) * k2;
        q = vec2(abs(q.x), q.y - r);
        vec2 ba = 0.45 * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
        float t = clamp(dot(q, ba) / dot(ba, ba), 0.0, r);
        return length(q - ba * t) * sign(q.y * ba.x - q.x * ba.y);
    }
    if (f == 6) {
        float e = r * 1.68;
        vec2 q = vec2(abs(p.x), 0.56 * e - p.y) / e;
        float d;
        if (q.x + q.y > 1.0) {
            vec2 u = q - vec2(0.25, 0.75);
            d = length(u) - 0.35355339;
        } else {
            vec2 u = q - vec2(0.0, 1.0);
            vec2 w = q - 0.5 * max(q.x + q.y, 0.0);
            d = sqrt(min(dot(u, u), dot(w, w))) * sign(q.x - q.y);
        }
        return d * e;
    }
    if (f == 7)
        return (length(p) - r * (0.84 + 0.16 * cos(atan(p.y, p.x) * 8.0))) * 0.8;
    float e = min(forma.y, r);
    vec2 q = abs(p) - h + e;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - e;
}

vec4 ajustar(vec4 c)
{
    vec3 x = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    x *= exp2(tono.x * 2.0);
    x *= vec3(1.0 + 0.35 * tono.w, 1.0 - 0.3 * efecto.x, 1.0 - 0.35 * tono.w);
    if (tono.y != 0.0) {
        float k = tono.y > 0.0 ? 1.0 + 2.0 * tono.y : 1.0 + tono.y;
        x = aLineal(clamp((aSrgb(clamp(x, 0.0, 1.0)) - 0.5) * k + 0.5, 0.0, 1.0));
    }
    float luz = dot(x, vec3(0.2126, 0.7152, 0.0722));
    x = max(mix(vec3(luz), x, 1.0 + tono.z), 0.0);
    x *= 1.0 - efecto.y * smoothstep(0.35, 1.25, length(v * 2.0 - 1.0));
    return vec4(x * c.a, c.a);
}

void main()
{
    vec2 p = (v - 0.5) * medida.zw;
    if (datos.z > 1.5) {
        // La sombra sigue la silueta de la capa o, si es un recorte, la de su transparencia.
        float a = datos.y > 0.5 ? 1.0 - smoothstep(-efecto.z, efecto.z, distancia(p - vec2(0.0, efecto.w)))
                                : desenfocar(v - vec2(0.0, efecto.w / medida.w), efecto.z).a;
        color = vec4(0.0, 0.0, 0.0, datos.x * a);
        return;
    }
    vec4 c;
    if (datos.z > 0.5) {
        float t = relleno.x < 0.5 ? 0.0 : relleno.x < 1.5 ? dot(v - 0.5, relleno.yz) + 0.5 : length(v * 2.0 - 1.0) / 1.41421356;
        c = mix(color1, color2, clamp(t, 0.0, 1.0));
    } else {
        c = efecto.z > 0.0 ? desenfocar(v, efecto.z) : leer(zona.xy + v * zona.zw);
    }
    if (datos.w > 0.5)
        c = ajustar(c);

    float cubre = 1.0;
    if (forma.x > 0.5 || forma.y > 0.0 || forma.z > 0.0 || forma.w > 0.0) {
        float d = distancia(p);
        float paso = max(fwidth(d), 1e-4);
        if (forma.w > 0.0) {
            float m = clamp(0.5 + (d + forma.w) / paso, 0.0, 1.0) * borde.a;
            c = c * (1.0 - m) + vec4(borde.rgb, 1.0) * m;
        }
        cubre = clamp(0.5 - d / paso, 0.0, 1.0);
        if (forma.z > 0.0)
            cubre *= smoothstep(0.0, forma.z, -d);
    } else if (medida.x <= 0.0) {
        // Borde suavizado: sin esto, las capas giradas muestran escalones.
        vec2 orilla = min(v, 1.0 - v) / max(fwidth(v), vec2(1e-6));
        cubre = clamp(min(orilla.x, orilla.y) + 0.5, 0.0, 1.0);
    }
    color = c * (datos.x * cubre);
}
