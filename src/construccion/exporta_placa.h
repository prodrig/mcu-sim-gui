#pragma once
// =============================================================================
// exporta_placa.h — Lo que escribe mcu-sim-build de una placa nueva (G10 de
// doc/analisis_build.md, §5.3)
//
//   NOMBRE.xml   <mcu>, los <nodo> que hacen falta, un <componente> por pieza
//                con los atributos distintos de la omisión, sus <pin>, sus
//                otros elementos y sus <ref>, las <transmision>, la
//                <ilustracion> y la <vista3d> tal cual, y al
//                final el <build> (§7): el marco, cada instancia y cada
//                conexión con su trazado. mcu-sim lo comprueba y no lo manda
//                nunca a la ventana (B7)
//   NOMBRE.svg   el marco como placa y cada pieza en su sitio, girada y
//                escalada, con sus ids: «$» pasa a ser el id de la pieza
//                (LD2) y «$.anodo», LD2.anodo. SIN las conexiones (N12). En
//                unidades de 0,1 mm y SVG 1.2 Tiny, como pide el perfil de
//                autor de mcu-sim-gui. Con DIBUJO PROPIO (ilustracion=), no
//                se escribe: el de la placa es el suyo
// =============================================================================
#include <QRectF>
#include <QString>

#include "catalogo.h"
#include "documento.h"
#include "redes.h"

namespace mcusim::build {

inline constexpr const char* PROGRAMA = "mcu-sim-build 0.1.0";

// Lo que se escribe, si la placa no trae los suyos (G11): el comentario de
// cabecera y el que va justo encima del <build>
QString cabecera_por_omision(const QString& nombre);
inline constexpr const char* PREFIJO_BUILD =
    "\n  <!-- Lo que sigue solo lo usa mcu-sim-build: mcu-sim lo comprueba y no lo\n"
    "       manda nunca a la ventana -->\n";

// La caja de una instancia en la placa, en mm (girada y escalada)
QRectF caja_instancia(const Instancia& i, const Catalogo& c);
// El marco: el del documento, o el que abarca todo con 3 mm de margen
QRectF marco_efectivo(const Documento& d, const Catalogo& c);

// El XML. `carpeta`: donde va a estar, para escribir la ruta del dibujo
// propio relativa a ella
QString xml_placa(const Documento& d, const Catalogo& c, const Redes& r, const QString& carpeta = QString());

// La ruta del dibujo propio como se escribe en ilustracion=: relativa a
// `carpeta` si se sabe
QString ruta_dibujo(const Documento& d, const QString& carpeta);

// El orden en que se escriben los <componente> y las <transmision>: el del
// documento, cada cadena tras su última pieza, y lo referido siempre antes
// que quien lo refiere (mcu-sim construye en el orden del fichero)
struct OrdenPlaca {
    bool transmision = false;
    int  indice = 0;                  // en instancias o en transmisiones
};
QVector<OrdenPlaca> orden_placa(const Documento& d);
QString svg_placa(const Documento& d, const Catalogo& c);

// Escribe NOMBRE.xml y NOMBRE.svg (el svg junto al xml). Vacío si bien; si no,
// por qué
QString exporta(const Documento& d, const Catalogo& c, const QString& ruta_xml);

} // namespace mcusim::build
