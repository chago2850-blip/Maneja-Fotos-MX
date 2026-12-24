// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "almacen.h"

#include <rhi/qrhi.h>

#include <array>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace mf {

struct TipoTransicion {
    const char *id;
    const char *nombre; // se traduce al mostrarse
    int numero;         // el que usa el sombreador
};
const std::vector<TipoTransicion> &transiciones();

// Dibuja un instante del proyecto. Es el único camino para producir un cuadro:
// lo usan por igual la vista previa y la exportación.
class Compositor {
public:
    Compositor(QRhi *rhi, Almacen *almacen, bool esperar);
    ~Compositor();

    // El tamaño del resultado es el de `destino`. Debe llamarse dentro de un cuadro de QRhi.
    void componer(QRhiCommandBuffer *cb, const Proyecto &p, qint64 t, QRhiRenderTarget *destino);
    // Solo para dibujar en una ventana: ajusta los colores al perfil de esa pantalla; si no tiene, a sRGB.
    // Sin llamarla, el resultado queda en el espacio de color del proyecto.
    void mostrarEn(const QColorSpace &perfil)
    {
        m_pantallaCambio |= !m_enPantalla || perfil != m_pantalla;
        m_enPantalla = true;
        m_pantalla = perfil;
    }
    // Verdadero si en el último cuadro faltó alguna imagen por cargar.
    bool incompleto() const { return m_incompleto; }
    // Verdadero si la tarjeta gráfica rechazó un sombreador: el cuadro saldría negro.
    bool falla() const { return m_falla; }

private:
    struct Subida {
        std::unique_ptr<QRhiTexture> textura;
        std::unique_ptr<QRhiShaderResourceBindings> enlaces;
        bool lineal = false;
        quint64 version = 0;
        quint64 uso = 0;
        qint64 bytes = 0;
    };
    struct Dibujo {
        QRhiShaderResourceBindings *enlaces;
        quint32 desplazamiento;
    };
    // Una capa por dibujar. Con máscara o modo de fusión pasa antes por un lienzo aparte.
    struct Paso {
        std::vector<Dibujo> capa, mascara;
        bool aparte = false;
        bool ajuste = false;      // toma como imagen lo que ya está dibujado detrás
        bool conNiveles = false;  // necesita esa imagen también en tamaños menores
        quint32 fusion = 0;
    };
    // El mismo bloque para todos los sombreadores; cada uno lee solo el principio que necesita.
    struct Datos {
        float matriz[16];
        float zona[4];
        float datos[4];
        float medida[4];
        float tono[4];
        float efecto[4];
        float forma[4];
        float borde[4];
        float color1[4];
        float color2[4];
        float relleno[4];
        float textura[4];
        float canales[4];
        float mapa1[4];
        float mapa2[4];
        float pieza[4];
        float tinta[4];
        float brillo[4];
        float ruido[4];
    };

    void preparar(QRhiResourceUpdateBatch *u, QSize tamano, QRhiRenderTarget *destino, bool niveles, int familia);
    std::vector<Paso> capas(QRhiResourceUpdateBatch *u, const Proyecto &p, const Diapositiva &d, qint64 t, QSizeF lienzo);
    std::vector<Dibujo> capa(QRhiResourceUpdateBatch *u, const Proyecto &p, const Diapositiva &d, const Capa &c, qint64 t,
                             QSizeF lienzo);
    void ajustarPantalla(QRhiResourceUpdateBatch *u, bool gamaAmplia);
    void crearLienzo(int i, QSize tamano);
    QRhiShaderResourceBindings *enlazarFondo(int lienzo);
    const QList<PiezaSuelta> &piezas(const QString &id, const EstiloTexto &e, PiezaTexto pieza, QSizeF lienzo);
    struct Piezas {
        EstiloTexto estilo;
        QSizeF lienzo;
        PiezaTexto pieza;
        QList<PiezaSuelta> zonas;
    };
    QHash<QString, Piezas> m_piezas; // por capa
    QRhiShaderResourceBindings *enlazar(std::initializer_list<int> lienzos);
    Subida *subir(QRhiResourceUpdateBatch *u, const QString &clave, const Textura &t);
    Datos pantallaCompleta() const;
    quint32 escribir(const Datos &d);
    void depurar();

    QRhi *m_rhi;
    Almacen *m_almacen;
    bool m_esperar;
    bool m_incompleto = false;
    bool m_falla = false;
    quint64 m_cuadro = 0;

    std::unique_ptr<QRhiBuffer> m_vertices, m_uniformes;
    std::unique_ptr<QRhiSampler> m_muestreo, m_directo;
    struct Lienzo {
        std::unique_ptr<QRhiTexture> textura;
        std::unique_ptr<QRhiTextureRenderTarget> destino, conserva; // el segundo no borra lo ya dibujado
    } m_lienzos[5]; // dos diapositivas, uno de repuesto, capa aparte y máscara; los tres últimos, solo si hacen falta
    std::unique_ptr<QRhiRenderPassDescriptor> m_paseLienzo, m_paseConserva, m_paseFinal;
    std::unique_ptr<QRhiShaderResourceBindings> m_enlacesCapa;
    std::map<std::vector<int>, std::unique_ptr<QRhiShaderResourceBindings>> m_enlacesLienzos;
    std::unique_ptr<QRhiTexture> m_vacia, m_tablaPantalla;
    QColorSpace m_pantalla;
    bool m_enPantalla = false, m_pantallaCambio = true, m_tablaAmplia = false;
    int m_ajuste = 0; // 0: ninguno, 1: con la tabla, 2: de Display P3 a sRGB
    std::unique_ptr<QRhiGraphicsPipeline> m_dibujoCapa, m_dibujoFusion;
    std::array<std::unique_ptr<QRhiGraphicsPipeline>, 4> m_dibujosMezcla;
    std::unordered_map<std::string, Subida> m_subidas;
    std::vector<char> m_cola;
    quint32 m_paso = 0;
    bool m_niveles = false; // los lienzos guardan también sus versiones reducidas
};

} // namespace mf
