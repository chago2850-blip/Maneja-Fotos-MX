#version 440
// SPDX-License-Identifier: GPL-3.0-or-later
// Una capa: textura o color, con ajustes, desenfoque, silueta y borde. Sale en luz lineal y premultiplicada.
layout(location = 0) in vec2 v;
layout(location = 0) out vec4 color;
layout(std140, binding = 0) uniform U {
    mat4 matriz;
    vec4 zona;    // parte de la textura que se usa: x, y, ancho, alto
    vec4 datos;   // x: opacidad, y: 1 si la textura es opaca y está en sRGB, z: 0 textura, 1 color, 2 sombra, 3 lo que hay detrás, w: 1 si hay ajustes
    vec4 medida;  // xy: margen, zw: tamaño de la capa en píxeles del lienzo
    vec4 tono;    // brillo, contraste, saturación, temperatura
    vec4 efecto;  // tinte, viñeta, radio del desenfoque en píxeles, enfoque; en la sombra, w es su desplazamiento
    vec4 forma;   // número, esquinas, suavizado y borde, en píxeles
    vec4 borde;   // color lineal, alfa
    vec4 color1;  // lineal, alfa; en una textura con clave de color: tono (Cb, Cr), alcance y suavidad
    vec4 color2;
    vec4 relleno; // x: tipo (en una textura, 1 si hay clave de color), yz: dirección
    vec4 textura; // xy: tamaño en puntos, z: 1 si hay que pasarla de sRGB a Display P3
    vec4 canales; // rojo, verde, azul y cuánto se separan
    vec4 mapa1;   // color de las sombras y fuerza del mapa de degradado
    vec4 mapa2;   // color de las luces
    vec4 pieza;   // parte de la capa que cubre este cuadro: x, y, ancho, alto
    vec4 tinta;   // color lineal hacia el que se va, y cuánto
    vec4 brillo;  // luz sobre el título completo: tipo, lugar, ancho y fuerza
    vec4 ruido;   // tipo, cuánto borra, tamaño del grano en píxeles y número de la pieza
};
layout(binding = 1) uniform sampler2D imagen;

vec2 lugar; // punto de la capa, de 0 a 1

vec3 aLineal(vec3 c)
{
    return mix(c / 12.92, pow((max(c, 0.0) + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}
vec3 aSrgb(vec3 c)
{
    return mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-6)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

// Lo leído de la imagen, en luz lineal y con los colores primarios del proyecto.
vec4 interpretar(vec4 c)
{
    if (datos.y > 0.5)
        c = vec4(aLineal(c.rgb), 1.0);
    if (textura.z > 0.5)
        c.rgb = vec3(dot(c.rgb, vec3(0.8224621, 0.1775380, 0.0)), dot(c.rgb, vec3(0.0331941, 0.9668058, 0.0)),
                     dot(c.rgb, vec3(0.0170827, 0.0723974, 0.9105199)));
    return c;
}

vec4 leer(vec2 p) { return interpretar(texture(imagen, p)); }

float azar(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float nube(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(azar(i), azar(i + vec2(1.0, 0.0)), f.x), mix(azar(i + vec2(0.0, 1.0)), azar(i + vec2(1.0, 1.0)), f.x), f.y);
}

// La luz que recorre un título completo.
vec4 iluminar(vec4 c)
{
    float proporcion = medida.w / max(medida.z, 1.0), d = lugar.x + (lugar.y - 0.5) * 0.4 * proporcion - brillo.y;
    if (brillo.x < 1.5) {
        float k = exp(-d * d / (brillo.z * brillo.z)) * brillo.w;
        // Un texto blanco no puede brillar más: fuera del brillo se opaca un poco.
        vec3 base = c.rgb * (1.0 - 0.5 * brillo.w * (1.0 - k) * smoothstep(0.35, 0.9, min(c.r, min(c.g, c.b)) / max(c.a, 0.001)));
        return vec4(mix(base, vec3(c.a), k), c.a);
    }
    if (brillo.x < 2.5)
        return c * mix(1.0 - brillo.w, 1.0, 1.0 - smoothstep(brillo.z * 0.6, brillo.z * 1.4, abs(d)));
    if (brillo.x < 3.5) {
        vec3 arco = clamp(abs(fract(lugar.x - brillo.y + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
        return vec4(mix(c.rgb, aLineal(0.15 + 0.85 * arco) * c.a, brillo.w), c.a);
    }
    if (brillo.x < 4.5) {
        vec2 q = vec2(lugar.x / max(proporcion, 0.02), lugar.y) * 5.0;
        float n = nube(q + vec2(0.0, brillo.y)) * 0.65 + nube(q * 2.7 + vec2(3.0, brillo.y * 1.9)) * 0.35;
        float calor = clamp(lugar.y * 0.9 + n * 1.1 - 0.45, 0.0, 1.0);
        vec3 fuego = mix(mix(vec3(0.45, 0.01, 0.0), vec3(1.0, 0.16, 0.0), smoothstep(0.0, 0.45, calor)), vec3(1.0, 0.75, 0.18), smoothstep(0.4, 1.0, calor));
        return vec4(mix(c.rgb, fuego * c.a, brillo.w), c.a);
    }
    return c * smoothstep(0.47, 0.6, gl_FragCoord.w); // se pierde a lo lejos
}

// Disco de muestras en espiral con peso de campana; el nivel de detalle cubre el espacio entre ellas.
vec4 desenfocar(vec2 centro, float radio)
{
    vec2 r = radio / (datos.z > 2.5 ? textura.xy : medida.zw);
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
        if (medida.x > 0.0 && (any(lessThan(q, pieza.xy)) || any(greaterThan(q, pieza.xy + pieza.zw))))
            continue;
        vec4 c = textureLod(imagen, zona.xy + clamp(q, 0.0, 1.0) * zona.zw, nivel);
        s += interpretar(c) * peso;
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

// Resta el promedio de los vecinos, a la distancia de un punto de la imagen o de la pantalla, el mayor.
vec4 enfocar(vec2 p, vec4 c)
{
    vec2 e = max(1.0 / textura.xy, fwidth(p));
    vec4 vecinos = leer(p + vec2(e.x, 0.0)) + leer(p - vec2(e.x, 0.0)) + leer(p + vec2(0.0, e.y)) + leer(p - vec2(0.0, e.y));
    return vec4(clamp(c.rgb + (c.rgb - vecinos.rgb * 0.25) * efecto.w * 2.5, 0.0, c.a), c.a);
}

vec4 quitarColor(vec4 c)
{
    if (c.a <= 0.0)
        return c;
    vec3 x = aSrgb(clamp(c.rgb / c.a, 0.0, 1.0));
    float luz = dot(x, vec3(0.299, 0.587, 0.114));
    vec2 tono = vec2((x.b - luz) * 0.564, (x.r - luz) * 0.713);
    float a = smoothstep(color1.z, color1.z + color1.w, distance(tono, color1.xy));
    // El reflejo del fondo en las orillas: se quita la parte del tono que apunta hacia ese color.
    float fuerza = length(color1.xy);
    if (fuerza > 0.001) {
        vec2 hacia = color1.xy / fuerza;
        float sobra = max(dot(tono, hacia), 0.0) * (1.0 - smoothstep(0.0, 0.3, distance(tono, color1.xy) - color1.z));
        tono -= hacia * sobra;
        float r = luz + tono.y / 0.713, b = luz + tono.x / 0.564;
        x = clamp(vec3(r, (luz - 0.299 * r - 0.114 * b) / 0.587, b), 0.0, 1.0);
    }
    return vec4(aLineal(x) * c.a * a, c.a * a);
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
    x = max(mix(vec3(luz), x, 1.0 + tono.z), 0.0) * (1.0 + canales.rgb);
    if (mapa1.a > 0.0) {
        float claro = aSrgb(vec3(clamp(dot(x, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0))).r;
        x = mix(x, aLineal(mix(aSrgb(mapa1.rgb), aSrgb(mapa2.rgb), claro)), mapa1.a);
    }
    x *= 1.0 - efecto.y * smoothstep(0.35, 1.25, length(lugar * 2.0 - 1.0));
    return vec4(x * c.a, c.a);
}

vec4 tomar(vec2 q)
{
    if (efecto.z > 0.0)
        return desenfocar(q, efecto.z);
    q = clamp(q, 0.0, 1.0);
    vec4 c = leer(zona.xy + q * zona.zw);
    return efecto.w > 0.0 ? enfocar(zona.xy + q * zona.zw, c) : c;
}

void main()
{
    lugar = pieza.xy + v * pieza.zw;
    vec2 p = (lugar - 0.5) * medida.zw;
    if (datos.z > 1.5 && datos.z < 2.5) {
        // La sombra sigue la silueta de la capa o, si es un recorte, la de su transparencia.
        float a = datos.y > 0.5 ? 1.0 - smoothstep(-efecto.z, efecto.z, distancia(p - vec2(0.0, efecto.w)))
                                : desenfocar(lugar - vec2(0.0, efecto.w / medida.w), efecto.z).a;
        // El resplandor de un título usa el mismo camino, con color y más fuerza.
        a = datos.x * min(1.0, a * (1.0 + relleno.w));
        color = vec4(color1.rgb * a, a);
        if (brillo.x > 4.5)
            color = iluminar(color);
        return;
    }
    vec4 c;
    if (datos.z > 0.5 && datos.z < 1.5) {
        float t = relleno.x < 0.5 ? 0.0 : relleno.x < 1.5 ? dot(lugar - 0.5, relleno.yz) + 0.5 : length(lugar * 2.0 - 1.0) / 1.41421356;
        c = mix(color1, color2, clamp(t, 0.0, 1.0));
    } else {
        // Una capa de ajuste no trae imagen: toma, de lo ya dibujado, el mismo punto de la pantalla.
        vec2 q = datos.z > 2.5 ? gl_FragCoord.xy / textura.xy : lugar;
        c = tomar(q);
        if (canales.w > 0.0) {
            vec4 a = tomar(q + vec2(canales.w, 0.0)), b = tomar(q - vec2(canales.w, 0.0));
            c = vec4(a.r, c.g, b.b, max(c.a, max(a.a, b.a)));
        }
        if (relleno.x > 0.5)
            c = quitarColor(c);
    }
    if (datos.w > 0.5)
        c = ajustar(c);
    if (brillo.x > 0.5)
        c = iluminar(c);
    c.rgb = mix(c.rgb, tinta.rgb * c.a, tinta.a);
    if (ruido.x > 0.5) {
        vec2 q = lugar * medida.zw / ruido.z + ruido.w * 17.0;
        float n = ruido.x < 1.5 ? azar(floor(q)) * 0.55 + nube(q * 0.12) * 0.45 : nube(q) * 0.7 + nube(q * 2.9) * 0.3;
        c *= smoothstep(-0.12, 0.0, n - ruido.y * 1.12);
    }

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
