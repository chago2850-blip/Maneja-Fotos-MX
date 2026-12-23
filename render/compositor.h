// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "almacen.h"

#include <rhi/qrhi.h>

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
extern int g_variante; // DIAGNOSTICO
class Compositor {
public:
    Compositor(QRhi *rhi, Almacen *almacen, bool esperar);
    ~Compositor();

    // El tamaño del resultado es el de `destino`. Debe llamarse dentro de un cuadro de QRhi.
    void componer(QRhiCommandBuffer *cb, const Proyecto &p, qint64 t, QRhiRenderTarget *destino);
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
    struct Datos {
        float matriz[16];
        float zona[4];
        float datos[4];
    };

    void preparar(QRhiResourceUpdateBatch *u, QSize tamano, QRhiRenderTarget *destino);
    std::vector<Dibujo> capas(QRhiResourceUpdateBatch *u, const Proyecto &p, int i, qint64 t, QSizeF lienzo);
    Subida *subir(QRhiResourceUpdateBatch *u, const QString &clave, const Textura &t);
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
        std::unique_ptr<QRhiTextureRenderTarget> destino;
    } m_lienzos[2];
    std::unique_ptr<QRhiRenderPassDescriptor> m_paseLienzo, m_paseFinal;
    std::unique_ptr<QRhiShaderResourceBindings> m_enlacesCapa, m_enlacesMezcla;
    std::unique_ptr<QRhiTexture> m_vacia;
    std::unique_ptr<QRhiGraphicsPipeline> m_dibujoCapa, m_dibujoMezcla;
    std::unordered_map<std::string, Subida> m_subidas;
    std::vector<char> m_cola;
    quint32 m_paso = 0;
};

} // namespace mf
