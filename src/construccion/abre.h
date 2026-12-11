// =============================================================================
// abre.h — Reabrir en mcu-sim-build una placa que salió de él (G11 de
// doc/analisis_build.md, §3.5 y §7)
//
// Lo que hay en el lienzo sale del <build>: las instancias, con su sitio, y
// las conexiones, con su trazado. Los atributos de cada pieza, de su
// <componente>, y qué redes son bus, de los <nodo bus="si">.
//
// Pero la placa se puede haber editado a mano después, y lo que mcu-sim
// simula es el XML, no el <build>. Así que al abrirla:
//   - un <componente> (o un <mcu>) sin <instancia> va a la BANDEJA: se
//     coloca a la izquierda del marco y se dice;
//   - una <instancia> sin su <componente> se descarta, y se dice;
//   - una fuente que la biblioteca ya no tiene: la pieza de ese tipo si la
//     hay; si no, el glifo genérico con los terminales de sus <pin>;
//   - las uniones las manda el XML: una <conexion> que une dos terminales
//     que el XML no une se quita, y lo que el XML une y el <build> no se
//     añade en curva (el «ratsnest» de §3.1). Abierta sin tocar, no cambia
//     nada;
//   - los comentarios: se conservan el de cabecera y el que haya justo
//     encima de cada <mcu>, <nodo>, <componente>, <transmision>,
//     <ilustracion>, <vista3d> y del <build> (con las líneas en blanco de
//     antes), y los de dentro de la <ilustracion> y la <vista3d>, que van tal
//     cual. Los demás se pierden al exportar, y se dicen al abrir;
//   - las <ref>, las <transmision>, la <ilustracion>, la <vista3d> y los
//     atributos de <placa> se conservan; ilustracion= es el DIBUJO PROPIO.
// =============================================================================
#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

#include "documento.h"

namespace mcusim::build {

class Catalogo;

// ¿Lleva el texto un <build>?
bool tiene_build(const QString& texto);

// Los comentarios de una placa, como se conservan (§3.5)
struct Comentarios {
    QString cabecera;                     // tal cual, entre <?xml ...?> y <placa>
    QMap<QString, QString> prefijos;      // "componente:LD2" -> lo de encima
    QStringList perdidos;                 // «línea 12: los primeros 60 caracteres»
};
Comentarios comentarios_de(const QString& texto);

struct Abierta {
    Documento doc;
    QString error;                        // si no se puede abrir
    QStringList avisos;                   // lo que se ha cambiado al abrirla
    QStringList bandeja;                  // los ids que no tenían <instancia>
    QStringList perdidos;                 // los comentarios que no se conservan
    bool vale() const { return error.isEmpty(); }
};

// Una placa con <build>. Sin <build>, o con un MCU que la biblioteca no
// tiene, no se abre: `error`. `carpeta`, la de la placa: con ella, el dibujo
// propio (ilustracion=) se guarda con su ruta absoluta
Abierta abre_placa(const QString& texto, const Catalogo& c, const QString& carpeta = QString());

// Pone en el documento los comentarios de `texto` -la cabecera y los de
// encima de cada elemento- y devuelve los que se pierden
QStringList pon_comentarios(const QString& texto, Documento& d);

// Lo mismo, solo el documento (vacío si no se puede)
Documento abre_build(const QString& texto, const Catalogo& c, QString* error = nullptr);

} // namespace mcusim::build
