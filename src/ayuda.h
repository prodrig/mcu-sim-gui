// =============================================================================
// ayuda.h — Lo que el menú «Ayuda» cuenta, sin widgets (plan §57)
//
//   * las dos versiones: la de mcu-sim-gui y la que mcu-sim dice en T_HOLA
//     (`mcu_sim=`), para la línea de «Avisos» al conectarse;
//   * el resumen de una placa o un sistema, leído de su XML: el comentario de
//     cabecera, el nombre, los MCUs, las piezas por tipo, las placas y los
//     hilos de un sistema, y su dibujo SVG si lo tiene;
//   * las opciones de mcu-sim, de su `--argumentos`, como una tabla;
//   * dónde está la `biblioteca/piezas` de mcu-sim, con el dibujo de cada pieza,
//     y qué piezas ha exportado `mcu-sim --exporta-piezas`.
//
// La ventana que lo enseña está en ventana_ayuda.h. Esto se prueba sin
// pantalla (prueba_ayuda).
// =============================================================================
#ifndef MCU_SIM_GUI_AYUDA_H
#define MCU_SIM_GUI_AYUDA_H

#include <QHash>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include "argumentos.h"
#include "carpetas_busqueda.h"

namespace mcusim {

// La versión de este programa: la de QCoreApplication si se ha puesto (main),
// y si no, la de la compilación
QString version_gui();

// «mcu-sim-gui 0.8.0 · mcu-sim 0.9.0», con lo que mcu-sim dijo en T_HOLA. Un
// mcu-sim que no dice `mcu_sim=` sale como «versión desconocida»
QString texto_versiones(const QHash<QString, QString>& hola);

// Lo que se cuenta de una placa o de un sistema
struct ResumenXml {
    QString ruta;              // el fichero, absoluto
    QString raiz;              // «placa» o «sistema»; vacía si no se ha podido leer
    QString nombre;            // el nombre= de la raíz
    QString comentario;        // el comentario de antes de la raíz, sin las rayas
    QString svg;               // la ruta de su dibujo, si existe
    QStringList mcus;          // «u0: STM32F446RE»; en un sistema, «N/u0: ...»
    QStringList firmwares;     // en un sistema, los <mcu ref=... firmware=...>
    QVector<QPair<QString, int>> piezas;   // por tipo, en orden de aparición
    QStringList placas;        // en un sistema: «N: nucleo_f446re.xml»
    int hilos = 0;             // en un sistema
    int pines = 0;             // en una placa: los <pin> de sus conectores
    QString error;
};

// Lee `ruta`. Las placas de un sistema se buscan como lo haría mcu-sim -junto
// al sistema y en `carpetas`- para decir sus MCUs: «N: nucleo_f446re.xml
// (STM32F446RE)»; la que no se encuentra lo dice
ResumenXml resume_xml(const QString& ruta, const QStringList& carpetas = {});

// El resumen en HTML, para un QTextBrowser
QString html_resumen(const ResumenXml& r);

// Las opciones de `mcu-sim --argumentos`, en HTML: los posicionales y una
// tabla con cada opción, su valor, su omisión y lo que hace
QString html_opciones(const ArgumentosCli& a);

// Un texto cualquiera como bloque <pre>, escapado
QString html_pre(const QString& texto);

// La carpeta `biblioteca/piezas` de mcu-sim, con el dibujo de cada pieza
// (TIPO.svg): junto al ejecutable, en la carpeta de encima (build/ ->
// src/biblioteca), o en el directorio de trabajo. Vacía si no está
QString carpeta_piezas(const QString& ejecutable, const QString& directorio);

// Los tipos de las fichas TIPO.pieza.xml de `carpeta`, en orden alfabético
QStringList tipos_de_piezas(const QString& carpeta);

} // namespace mcusim

#endif
