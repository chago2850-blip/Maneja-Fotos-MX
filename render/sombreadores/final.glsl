// SPDX-License-Identifier: GPL-3.0-or-later
// Une la marca y codifica el resultado en sRGB o en los colores de la pantalla.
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
    vec3 c = transicion(int(datos.y + 0.5), datos.x);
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
