// =============================================================================
// configuracion.h — lo que la ventana recuerda entre una vez y otra, en JSON
//
// Fase 7 del plan. Con `QJsonDocument`, que Qt trae: ninguna dependencia nueva.
// Lo que se guarda:
//
//   * dónde está `mcu-sim` y desde qué directorio se lanza;
//   * los ARGUMENTOS, como un mapa por nombre —"placa", "firmware", "--ms",
//     "--ondas"...—, igual que los lleva el diálogo. Sin una lista de opciones
//     escrita aquí: la lista la dice `mcu-sim --argumentos`, y lo que se
//     guarda es solo lo que alguien puso;
//   * lo que se escribió a mano, tal cual;
//   * el host y el puerto donde escucha la ventana, que son una PREFERENCIA:
//     si el puerto está cogido se usa otro, sin decir nada;
//   * el ritmo con el que arrancar y el periodo de las instantáneas;
//   * las SONDAS del analizador lógico (fase C de
//     doc/analisis_analizador_logico.md de mcu-sim), por placa o sistema, con
//     la misma clave que las disposiciones: una lista de `--sonda`, en
//     `analizador.sondas`, y si se captura completa, `analizador.completa`;
//     y sus DECODIFICADORES (fase F), igual, en `analizador.decodificadores`;
//     y su DISPARO (fase G), con los atributos de un <disparo>, en
//     `analizador.disparos`. Sin nada guardado para una placa, vale lo que
//     trae su <analizador>;
//   * LAS CARPETAS DE BÚSQUEDA de placas y sistemas (carpetas_busqueda.h), en
//     orden, en `busqueda.carpetas`: se le pasan a mcu-sim como `--buscar`.
//     Sin la clave, la carpeta placas/ de mcu-sim si se encuentra;
//   * y LAS DISPOSICIONES de la ilustración (plan §36): dónde se ha puesto
//     cada placa, girada y escalada, y el lienzo, por placa o sistema. La
//     clave dice el sistema y sus placas (`VistaIlustracion::clave_disposicion`);
//     el valor es lo que da `VistaPlaca::disposicion()`.
//
// Las rutas relativas del ejecutable y del directorio de trabajo se toman
// respecto al fichero de configuración; la placa y el firmware, respecto al
// directorio de trabajo, que es como las lee `mcu-sim`. La plantilla versionada
// es `config.ejemplo.json`.
// =============================================================================
#ifndef MCU_SIM_GUI_CONFIGURACION_H
#define MCU_SIM_GUI_CONFIGURACION_H

#include <QJsonObject>
#include <QString>

#include "argumentos.h"
#include "protocolo.h"

namespace mcusim {

struct Configuracion {
    QString    ruta;              // de dónde se leyó, y adónde se guarda
    bool       existia = false;   // si `ruta` existía al leerla
    // Dónde se buscó antes de quedarse con `ruta`: para decirlo cuando no se
    // encontró ninguna y el diálogo sale vacío.
    QStringList buscadas;
    QString    ejecutable;        // relativa al fichero, o absoluta
    QString    directorio;        // ídem
    ValoresCli argumentos;
    QString    a_mano;
    QString    host = QStringLiteral("localhost");
    quint16    puerto = proto::PUERTO_OMISION;
    QString    ritmo = QStringLiteral("real");     // real, mitad, libre, demanda
    double     periodo_ms = 1000.0 / 60.0;         // de las instantáneas, SIMULADO
    // La ventana por encima de las demás: para ver los LED y tocar los
    // botones mientras se depura en el IDE, sin traerla delante cada vez.
    bool       siempre_encima = false;
    // Los colores de las pestañas de los puentes serie en memoria, en
    // `serie`: lo enviado, verde oliva, y lo recibido, azul
    QString    color_enviado  = QStringLiteral("#808000");
    QString    color_recibido = QStringLiteral("#0000ff");
    // Plan §36: clave -> disposición, en `ilustracion.disposiciones`
    QJsonObject disposiciones;
    // El analizador lógico: clave -> lista de sondas, en `analizador.sondas`
    QJsonObject sondas;
    QJsonObject decodificadores;    // clave -> lista de «uart rx=PA2 baud=115200 8N1»...
    QJsonObject disparos;           // clave -> los atributos del disparo (fase G); {} sin disparo
    bool        captura_completa = false;
    // Lo que puede ocupar lo capturado en la ventana, en MB
    int         analizador_mb = 64;
    // Las carpetas de búsqueda de placas y sistemas, en el orden en que se
    // busca; `carpetas_dadas`, si la configuración las dice (aunque sea vacía)
    QStringList carpetas_busqueda;
    bool        carpetas_dadas = false;
    // Las de verdad: las dichas, absolutas; sin decir, las de omisión
    QStringList carpetas_absolutas() const;
    // «--buscar C1 --buscar C2…», para mcu-sim
    QStringList argumentos_busqueda() const;

    // Lee `ruta`. Si no existe, la configuración por omisión con esa ruta —para
    // guardarla ahí— y true; false solo si existe y no se puede leer.
    static bool lee(const QString& ruta, Configuracion& c, QString& error);
    bool guarda(QString& error) const;

    // Una ruta de la configuración, absoluta: respecto a donde está el fichero.
    QString absoluta(const QString& r) const;
    QString ejecutable_absoluto() const { return absoluta(ejecutable); }
    QString directorio_absoluto() const { return absoluta(directorio); }

    // Dónde buscarla si nadie dice otra: `config.json` en el directorio actual
    // si lo hay, y si no, en el de configuración del usuario.
    static QString ruta_por_omision();
    // Esos dos sitios, en ese orden.
    static QStringList rutas_candidatas();
};

} // namespace mcusim

#endif // MCU_SIM_GUI_CONFIGURACION_H
