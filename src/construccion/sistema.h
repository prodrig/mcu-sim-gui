// =============================================================================
// sistema.h — Un sistema en mcu-sim-build: placas enchufadas (G12 de
// doc/analisis_build.md, §5.3; doc/parts.md §2.5 de mcu-sim)
//
// Un sistema nombra placas -las tarjetas de la biblioteca- y dice cómo se
// unen: <acopla> dos conectores enteros (o una pila), <hilo> dos nodos, y
// <mcu ref> lo que el montaje decide de cada chip. Su disposición en la
// ventana -x, y, giro y escala de cada <placa id>, el lienzo y las <ruta> de
// las líneas en tramos- es la de mcu-sim-gui, y lo único de mcu-sim-build es
// qué líneas no se ven: el <build> con sus <linea visible="no">.
//
// LOS SISTEMAS QUE YA EXISTEN SE EDITAN COMO TEXTO (§3.5), como hace
// disposicion_xml.cpp en la ventana: se cambia solo lo que ha cambiado -los
// atributos de una <placa id>, los <hilo>, <acopla>, <mcu ref> y <ruta> que
// se quitan o se añaden, el <build>- y todo lo demás -comentarios, espacios,
// el orden, las placas escritas dentro, <memoria>, <jumper>- se queda como
// estaba. Abierto y escrito sin cambios, da los mismos bytes.
// =============================================================================
#pragma once

#include <QMap>
#include <QPair>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QVector>

#include <optional>

namespace mcusim::build {

struct PlacaSis {
    QString id;
    QString fichero;             // como va en el XML: relativo a la carpeta del sistema, o solo
                                 // el nombre, que se busca en las carpetas de búsqueda
    QString ruta;                // absoluta: de dónde se lee, y para rehacer `fichero`
    QString ilustracion;         // el atributo del montaje, si lo lleva
    bool    dentro = false;      // escrita dentro del sistema: no se toca
    QString texto_dentro;        // su <placa ...>...</placa>, si está dentro
    bool    con_sitio = false;   // x= e y=: sin ellos, la coloca la ventana
    QPointF pos;                 // mm: la esquina de arriba a la izquierda, ya girada
    std::optional<int>    giro;  // el del montaje; sin él, el de la placa
    std::optional<double> escala;
    bool operator==(const PlacaSis& o) const;
};

struct HiloSis {
    QString a, b;                // "S/P1.PWM", "N/CN9.6"
    QString linea() const { return QStringLiteral("hilo ") + a + QLatin1Char(' ') + b; }
    bool operator==(const HiloSis& o) const { return a == o.a && b == o.b; }
};

struct AcopleSis {
    QStringList conectores;      // "N/CN5", "S/J5"; tres o más: una pila
    bool espejo = false;
    bool pila = false;           // escrito con conectores= (aunque sean dos)
    // Dos de distinto tamaño (doc/analisis_acople_compatible.md de mcu-sim):
    // el pin del grande donde cae el 1 del pequeño. Vacío: el de siempre
    QString primer_pin;
    // giro="180": una de las dos placas se ve desde abajo (bottom-view) y la
    // unión entre pines va girada 180 grados. Todos los acoples entre las
    // mismas dos placas, con el mismo giro (giro_incoherente)
    bool giro = false;
    QString linea() const { return QStringLiteral("acople ") + conectores.join(QLatin1Char(' ')); }
    bool operator==(const AcopleSis& o) const
    {
        return conectores == o.conectores && espejo == o.espejo && pila == o.pila &&
               primer_pin == o.primer_pin && giro == o.giro;
    }
};

// LA FORMA DE UN CONECTOR, para acoplar dos de distinto tamaño como lo hace
// mcu-sim (Netlist::coloca, parts/netlist.h): filas x columnas, numerados en
// zigzag, por filas o en U (dip). Aquí solo para avisar antes y para saber
// qué pines del grande toca el pequeño; quien decide es mcu-sim al validar.
struct GeomCon {
    int filas = 1, columnas = 1;
    QString numeracion = QStringLiteral("zigzag");
    QStringList nombres;         // el de cada pin, o su número
    int n() const { return filas * columnas; }
    void fila_col(int k, int& f, int& c) const;
    int pin(int f, int c) const;
    int espejo(int k) const;
    int gira(int k) const;                // girado 180 grados
    int transforma(int k, bool espejo, bool giro) const;
    int busca(const QString& s) const;   // por número o nombre; 0 si no
};
GeomCon geom_conector(const QMap<QString, QString>& atributos);
// Dónde cae cada pin del pequeño `p` en el grande `g` (m[k - 1], de 1 a N),
// con su 1 en `primer`; o el problema, como lo diría mcu-sim
QString coloca_acople(const GeomCon& g, const GeomCon& p, bool espejo, const QString& primer, QVector<int>& m,
                      bool giro = false);
// El pin del grande donde cae el 1 del pequeño si su pin `kp` va sobre el
// `kg` del grande (lo que se elige con Ctrl+clic); 0 si así se sale
int primer_pin_de(const GeomCon& g, const GeomCon& p, bool espejo, int kg, int kp, bool giro = false);
struct Sistema;
// EL GIRO: las dos placas que une un acople ("A", "B", en orden), si son
// distintas; y el giro que llevan ya los OTROS acoples entre esas dos
// (-1 si ninguno, 0 o 180). Una pila cuenta como sin girar
QPair<QString, QString> placas_del_acople(const AcopleSis& a);
int giro_entre(const Sistema& s, const QString& p, const QString& q, int salvo = -1);
// El primer par de placas con acoples de distinto giro, dicho; o vacío
QString giro_incoherente(const Sistema& s);

struct McuSis {
    QString ref;                 // "N/u0"
    QVector<QPair<QString, QString>> atributos;    // firmware, depuracion...: en orden
    QString atributo(const QString& n) const;
    void pon(const QString& n, const QString& v);   // vacío: lo quita
    bool operator==(const McuSis& o) const { return ref == o.ref && atributos == o.atributos; }
};

struct RutaSis {
    QString linea;
    bool horizontal = true;
    QVector<double> codos;
    bool operator==(const RutaSis& o) const
    {
        return linea == o.linea && horizontal == o.horizontal && codos == o.codos;
    }
};

struct Sistema {
    QString nombre = QStringLiteral("sistema");
    std::optional<QRectF> lienzo;
    QVector<PlacaSis>  placas;
    QVector<AcopleSis> acoples;
    QVector<HiloSis>   hilos;
    QVector<McuSis>    mcus;
    QVector<RutaSis>   rutas;
    QSet<QString>      ocultas;  // las líneas que no se ven (el <build>)
    QString texto;               // el XML de un sistema que ya existe; vacío: nuevo
    QString carpeta;             // la del fichero, para los `fichero=` relativos

    int indice(const QString& id) const;
    PlacaSis* placa(const QString& id);
    const PlacaSis* placa(const QString& id) const;
    const RutaSis* ruta(const QString& linea) const;
    McuSis* mcu(const QString& ref);
    const McuSis* mcu(const QString& ref) const;
    // Quitar una placa quita sus hilos, acoples, <mcu ref>, rutas y ocultas
    void quita_placa(const QString& id);
    void quita_linea(const QString& linea);
    // Renombrar una placa renombra lo que la nombra
    void renombra(const QString& viejo, const QString& nuevo);
    QStringList lineas() const;
    bool operator==(const Sistema& o) const;
    bool operator!=(const Sistema& o) const { return !(*this == o); }
};

// El id de una placa en un sistema: letras, cifras y _, sin «/» ni «.»; único
QString motivo_id_placa(const Sistema& s, const QString& id);
QString id_placa_libre(const Sistema& s, const QString& nombre);

// ¿Es un sistema? (la raíz, sin contar comentarios)
bool es_sistema(const QString& texto);

// Lee un sistema; `carpeta` es la del fichero. Vacío y `error` si no se entiende
Sistema lee_sistema(const QString& texto, const QString& carpeta, QString* error = nullptr);

// El XML del sistema: el texto de antes con los cambios (o uno nuevo, si no
// había). `carpeta`: donde se va a escribir; los `fichero=` de las placas que
// se añaden o cuya carpeta cambia se escriben relativos a ella, y absolutos
// con `absolutas` (para validar una copia en una carpeta temporal)
QString texto_sistema(const Sistema& s, const QString& carpeta, bool absolutas = false);

// --- Las tarjetas: lo que se dibuja de cada placa ---------------------------

struct PinTarjeta {
    QString nombre;              // como en el dibujo y en un <hilo>: CN9.6, P1.PWM
    QString conector;            // CN9
    QRectF  caja;                // mm, en el dibujo sin girar
};

struct Tarjeta {
    QString nombre;              // el de la <placa nombre=>
    QString ruta;                // el XML
    QString svg;                 // el texto del dibujo (o uno genérico)
    bool    generica = false;    // sin dibujo: uno con sus conectores
    QSizeF  tam;                 // mm, sin girar
    int     giro = 0;            // el de la placa
    QVector<PinTarjeta> pines;
    QMap<QString, QStringList> conectores;   // id -> nombres de sus pines, en orden
    QMap<QString, QString> perfiles;          // id -> su perfil= (B14), si lo dice
    QMap<QString, GeomCon> formas;            // id -> su forma, para primer_pin
    QStringList mcus;            // los id de sus <mcu>
    QString error;
    const PinTarjeta* pin(const QString& n) const;
};

// La tarjeta del fichero `ruta` (o de `texto`, si está escrita dentro de un
// sistema; `ilustracion`, la del montaje, relativa a `carpeta`)
Tarjeta lee_tarjeta(const QString& ruta, const QString& texto = QString(),
                    const QString& ilustracion = QString(), const QString& carpeta = QString());

// La caja de una placa en el sistema, en mm, y la transformación del dibujo
// (sus mm sin girar) a los del sistema
QRectF caja_placa(const PlacaSis& p, const Tarjeta& t);
QTransform transformacion_placa(const PlacaSis& p, const Tarjeta& t);

} // namespace mcusim::build
