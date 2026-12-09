#pragma once
// =============================================================================
// documento.h — Una placa en mcu-sim-build: piezas colocadas y conexiones
// dibujadas (G10 de doc/analisis_build.md)
//
// El modelo, sin pantalla. Es un VALOR: el deshacer guarda el documento de
// antes y el de después de cada cambio, y el lienzo se pinta desde él. Lo que
// guarda es lo que irá al <build> (§7 del análisis) más lo que irá al XML:
//
//   * cada INSTANCIA: su id, de qué entrada de la biblioteca sale (`fuente`:
//     piezas/Led, mcus/STM32F446RE, conectores/arduino_uno_r3.digital_alto),
//     su tipo, dónde está su CENTRO en la placa (mm), su giro (0, 90, 180,
//     270) y su escala, el dibujo de un MCU (simple o detalle) y los
//     atributos que se han escrito;
//   * cada CONEXIÓN entre dos terminales, `ID.terminal` -en un MCU, el
//     terminal es la POSICIÓN de la patilla: u0.21-, su trazado (curva o
//     tramos, con el eje del primer tramo y los codos en mm) y si se ve;
//   * los OTROS ELEMENTOS de un <componente> que no son <pin> -los <retardo>
//     de una Logica-, tal cual, con sus atributos en orden: los que la ficha
//     de su tipo declara con <hijo>;
//   * sus REFERENCIAS a otras piezas, los <ref nombre componente> (el Carro
//     de un FinalCarrera, el CanWire de un CanTransceiver), en orden;
//   * de la placa: sus CADENAS MECÁNICAS (<transmision id cadena>), su tabla
//     <ilustracion>, su <vista3d> y su <analizador>, estas tres TAL CUAL -el
//     elemento entero, con sus comentarios-, sus otros atributos (giro, escala, lienzo...) y
//     su DIBUJO PROPIO, si no usa el que compone mcu-sim-build;
//   * el MARCO de la placa (mm), o nulo para el que abarca todo;
//   * las redes que son BUS (varias piezas que conducen en el mismo nodo): por
//     uno cualquiera de sus terminales.
// =============================================================================
#include <QMap>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace mcusim::build {

// Un elemento dentro de un <componente> que no es <pin>: <retardo pin="1OE"
// tpzh="18"/>. Sin hijos ni texto
struct Hijo {
    QString nombre;
    QVector<QPair<QString, QString>> atributos;     // en el orden del XML
    bool operator==(const Hijo& o) const { return nombre == o.nombre && atributos == o.atributos; }
};
// Una línea de XML, `<retardo pin="1OE" tpzh="18"/>`
QString xml_hijo(const Hijo& h);
// Los elementos de un texto con varios, uno tras otro (lo que se escribe en
// el panel de propiedades). Vacío y `error` si no se entiende, si alguno no
// se llama `nombre` (vacío: cualquiera) o si lleva algo dentro
QVector<Hijo> lee_hijos(const QString& texto, const QString& nombre, QString* error = nullptr);

// Un <ref nombre="carro" componente="CX"/>
struct Referencia {
    QString nombre, componente;
    bool operator==(const Referencia& o) const { return nombre == o.nombre && componente == o.componente; }
};

// Una <transmision id="TX" cadena="MOTX AX HX CX"/>: no se dibuja, es un eje
struct Transmision {
    QString id;
    QStringList cadena;
    bool operator==(const Transmision& o) const { return id == o.id && cadena == o.cadena; }
};

struct Instancia {
    enum Clase { Pieza, Mcu };
    Clase   clase = Pieza;
    QString id;
    QString fuente;                  // piezas/Led, mcus/STM32F446RE...
    QString tipo;                    // Led, STM32F446RE, Conector
    QString perfil;                  // si es un Conector de un perfil (B6)
    QPointF pos;                     // el centro, en mm
    int     giro = 0;                // 0, 90, 180, 270
    double  escala = 1.0;
    bool    detalle = false;         // MCU: dibujo detallado o simple
    QMap<QString, QString> atributos;    // los escritos
    int     n_serie = 8;             // cuántos de una serie abierta (d0..d7)
    // Sus terminales, si la biblioteca no conoce el tipo (G11: la fuente ya no
    // está): los de sus <pin>, y se dibuja con el glifo genérico
    QStringList sueltos;
    QVector<Hijo> hijos;             // sus <retardo>...: los otros elementos dentro
    QVector<Referencia> refs;        // sus <ref>
    QString ref(const QString& nombre) const {
        for (const Referencia& r : refs) if (r.nombre == nombre) return r.componente;
        return {};
    }
    bool operator==(const Instancia& o) const;
};

struct Conexion {
    QString a, b;                    // ID.terminal
    bool    tramos = false;
    bool    horizontal = true;       // el eje del primer tramo
    QVector<double> codos;           // mm
    bool    visible = true;
    bool operator==(const Conexion& o) const;
    bool une(const QString& x, const QString& y) const {
        return (a == x && b == y) || (a == y && b == x);
    }
};

struct Documento {
    QString nombre = QStringLiteral("placa");
    QRectF  marco;                   // mm; nulo: el automático
    QVector<Instancia> instancias;
    QVector<Conexion>  conexiones;
    QStringList bus;                 // un terminal de cada red que es bus
    // Los comentarios escritos a mano (G11, §3.5): el de cabecera, entre la
    // declaración XML y <placa>, tal cual; y el que va justo encima de un
    // <mcu>, un <nodo>, un <componente> o el <build>, con las líneas en
    // blanco de antes, por su clave: "mcu:u0", "nodo:n_x", "componente:LD2",
    // "build". Sin cabecera propia, se escribe la de mcu-sim-build
    bool    cabecera_propia = false;
    QString cabecera;
    QMap<QString, QString> prefijos;
    // Lo que no son patillas (§3.6 de doc/analisis_build.md)
    QVector<Transmision> transmisiones;
    QString ilustracion;             // <ilustracion>...</ilustracion>, tal cual; vacío: no hay
    QString vista3d;                 // <vista3d ...>...</vista3d>, tal cual
    QString analizador;              // <analizador>...</analizador> (fase G del analizador lógico), tal cual
    QVector<QPair<QString, QString>> atributos_placa;   // los de <placa> salvo nombre e ilustracion
    // El dibujo propio de la placa: la ruta ABSOLUTA del SVG (o, si no se
    // sabe dónde está la placa, la de su ilustracion=, tal cual). Vacío: el
    // que compone mcu-sim-build, que entonces se escribe junto al XML
    QString dibujo;

    int indice(const QString& id) const;
    Instancia* instancia(const QString& id);
    const Instancia* instancia(const QString& id) const;
    bool operator==(const Documento& o) const;
    bool operator!=(const Documento& o) const { return !(*this == o); }

    // Quitar una instancia quita sus conexiones, y también lo que la nombra:
    // las <ref> a ella, su sitio en las cadenas (y la cadena que se queda
    // vacía) y, de la <ilustracion> y la <vista3d>, los elementos con su pieza=
    void quita(const QString& id);
    // Renombrar una instancia renombra sus conexiones, las <ref> a ella, las
    // cadenas y los pieza= de la <ilustracion> y la <vista3d>
    void renombra(const QString& viejo, const QString& nuevo);
    int transmision(const QString& id) const;
    // ¿Hay ya una conexión entre los dos?
    bool conectados(const QString& a, const QString& b) const;
};

// El id de un terminal `ID.terminal`, y el terminal
QString id_de(const QString& ref);

// En el texto de una <ilustracion> o una <vista3d>: cambia pieza="viejo" por
// pieza="nuevo"; o quita los elementos con pieza="id"
QString renombra_pieza_en(QString bloque, const QString& viejo, const QString& nuevo);
QString quita_pieza_de(QString bloque, const QString& id);
QString terminal_de(const QString& ref);

// ¿Vale `id` para una pieza nueva? Vacío si sí; si no, por qué. No puede
// repetirse, ni llevar «/» ni «.», tiene que empezar por letra o _ y seguir
// con letras, cifras o _, y no puede hacer de `ID.k` un pad: con P1 o PA,
// `P1.1` sería el pad PB1 (doc/parts.md, «Los pines con nombre»)
QString motivo_id_invalido(const Documento& d, const QString& id);
// Un id libre con ese prefijo: R1, R2... (u0, u1 con desde = 0)
QString id_libre(const Documento& d, const QString& prefijo, int desde = 1);

} // namespace mcusim::build
