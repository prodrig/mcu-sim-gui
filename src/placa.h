// =============================================================================
// placa.h — lo que la ventana sabe de la placa: los dos XML del saludo, juntos
//
// Fase 3 del plan. `mcu-sim` manda dos XML al conectarse (`doc/protocolo.md`
// §3):
//
//   * T_PLACA, la placa DECLARADA: MCUs, componentes con su tipo, sus
//     parámetros y a qué nodo va cada patilla. Es el mismo volcado que hace
//     `--netlist`. Desde la versión 2 del protocolo puede ser un <sistema>
//     -varias placas enchufadas-, aplanado: las placas delante con su id, y
//     todo lo demás con el nombre cualificado (`N/LD2`). Una pieza sabe de
//     qué placa es por ese prefijo;
//   * T_CATALOGO, lo que cada pieza deja VER y TOCAR: sus observables y sus
//     mandos, con los índices que se usarán en el protocolo.
//
// Aquí se leen los dos y se juntan por el `id` de cada pieza, que es el mismo
// en los dos porque lo pone la placa. El resultado es todo lo que la ventana
// necesita para construirse, y NO contiene un solo tipo de C++ del modelo: un
// «Led» es una cadena, no una clase. Si mañana el simulador gana un servo,
// llega aquí como una pieza más con sus observables, sin recompilar esto.
//
// Solo QtCore: se prueba sin pantalla.
// =============================================================================
#ifndef MCU_SIM_GUI_PLACA_H
#define MCU_SIM_GUI_PLACA_H

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

namespace mcusim {

struct ObservableGui {
    int     idx = 0;          // dentro de su pieza
    int     id_obs = 0;       // global: el que viaja en T_SUSCRIBE y en las muestras
    QString nombre, unidad;
    double  min = 0, max = 0;
    bool    interesante = false;
    // Un 0/1 que, a 1, es un AVISO -la sobrecorriente de una Fuente-: se
    // pinta para que se note. Un mcu-sim anterior no lo dice: entonces, no.
    bool    alarma = false;
    // Un CANAL de color (`#rrggbb`): el 0/1 de un color y la corriente de ese
    // color, de una pieza que mezcla varios en un encapsulado -un RGBLed-. La
    // ventana suma los canales encendidos. Un mcu-sim anterior no lo dice.
    QString color;
};

struct MandoGui {
    int     idx = 0;          // dentro de su pieza: el `mando` de una Orden
    QString nombre;
    QString tipo;             // "boton", "interruptor", "continuo", "discreto"
    double  min = 0, max = 0;
    // Lo que vale en el modelo al mandar el catálogo, para que el control nazca
    // ahí y no en el mínimo. Un mcu-sim anterior no lo dice: entonces, el mínimo.
    double  valor = 0;
};

// Una IMAGEN que la pieza enseña entera -la pantalla de un TFT-. Se pide en
// la suscripción con su `id_obs`, como un observable, y llega en T_IMAGEN
// cuando cambia (doc/protocolo.md §4.1). Un mcu-sim anterior no las declara.
struct ImagenGui {
    int     idx = 0;          // dentro de su pieza
    int     id_obs = 0;       // global, detrás de todos los observables
    QString nombre;           // "pantalla"
    int     ancho = 0, alto = 0;
};

struct PatillaGui {
    QString nombre;           // "anodo", "osc_in"
    QString nodo;             // "PD12", "vdd"
};

struct PiezaGui {
    int     idx = 0;          // el `pieza` de una Orden
    QString id, tipo;
    // En un sistema, la placa de la pieza (`N` de `N/LD2`) y su nombre dentro
    // de ella (`LD2`). Fuera de un sistema, `placa` vacía e `id_local` = `id`.
    QString placa, id_local;
    QVector<ObservableGui> observables;
    QVector<MandoGui>      mandos;
    QVector<ImagenGui>     imagenes;
    // Un PuenteSerie en memoria: la ventana le abre su pestaña de terminal
    // (T_SERIE y T_SERIE_ENVIA). `serie_formato`, «115200 8N1». Un mcu-sim
    // anterior no lo dice: entonces no hay pestaña.
    bool    serie = false;
    QString serie_formato;
    // De T_PLACA. Una pieza que el modelo construye y la placa no declara -no
    // debería haberla- se queda sin patillas y con `en_placa` a false.
    QVector<PatillaGui>    patillas;
    bool    conectada = true;
    bool    en_placa  = false;
    // Plan §41: `visible="no"` en la placa, una pieza que no interesa ver: ni
    // en la bandeja ni en el dibujo generado. El panel la enseña igual
    bool    visible   = true;
};

// Una línea de la TABLA DE ENLACES del dibujo de una placa: qué elemento del
// SVG es una pieza, y, si se quiere, qué efecto le toca. La dice el XML de la
// placa (`<ilustracion><enlace .../></ilustracion>`), y llega en T_PLACA.
struct EnlaceTabla {
    QString pieza;            // el nombre en la placa: "LD2", no "N/LD2"
    QString elemento;         // el id en el SVG
    QString efecto;           // "", "brillo", "hundido", "giro", "pantalla", "angulo",
                              // "display", "desplaza", "ninguno"
    QString observable;       // el que mueve el giro o el ángulo, si no es el primero (S8)
    QString vector;           // con `desplaza`: x e y por unidad de cada observable
};

// UNA PLACA DE UN <sistema>, descrita entera: es lo que hace falta para
// DIBUJAR el sistema algún día -un rectángulo por placa, sus conectores con su
// forma, y líneas entre ellos- sin deducir nada de los prefijos. Hoy la ventana
// solo agrupa por placa y lo dice en las ayudas; el dibujo es para después.
struct ConectorGui {
    QString ref;              // "N/CN5"
    int     filas = 1, columnas = 0;
    bool    zigzag = true;    // numeracion="zigzag" (o "filas", o "dip")
    bool    dip = false;      // numeracion="dip": en U, como un DIP o su zócalo
    int     acople = -1;      // índice en PlacaGui::acoples, o -1 si al aire
    // Plan §44: los pines salen de lado, por el borde -una tira acodada-. Un
    // hilo llega al codo de un pin acodado y al centro de uno derecho (§46)
    bool    acodado = false;
};
struct SubPlacaGui {
    QString id, nombre, fichero;
    int     n_piezas = -1;            // -1: un mcu-sim que no lo dice
    QStringList mcus;                 // "N/u0 (STM32F446RE)"
    QVector<ConectorGui> conectores;
    // El dibujo que DECLARA (`ilustracion=`), y su tabla de enlaces. El SVG
    // llega aparte, en T_ILUSTRACION.
    QString              ilustracion;
    QVector<EnlaceTabla> tabla;
    // Plan §38: cómo la monta el XML en la ventana. El giro ya viene en el
    // SVG -lo aplica mcu-sim-; dónde va, en mm, y su escala, no
    int     giro = 0;
    bool    colocada = false;
    double  x = 0, y = 0;
    double  escala = 1.0;
};
// Plan §38: una línea entre placas en tramos rectos, como la dice el XML
struct RutaGui {
    QString linea;            // "hilo A/P1.TX B/u0.PA3", "acople A/J1 B/J1"
    bool    horizontal = true;
    QVector<double> codos;    // mm
};
// Un acople: DOS conectores enchufados, o VARIOS en pila (PC/104), con las
// placas a las que pertenece cada uno, en el mismo orden.
struct AcopleGui {
    QStringList conectores;   // "N/CN5", "S/J5"
    QStringList placas;       // "N", "S"
    bool        espejo = false;
    // giro="180": una de las dos placas se ve desde abajo y la unión entre
    // pines va girada 180 grados (mcu-sim mira que todos los acoples entre
    // las mismas dos placas tengan el mismo giro)
    bool        giro = false;
    // De dos conectores de distinto tamaño (mcu-sim, su
    // doc/analisis_acople_compatible.md): el pin del grande donde cae el 1
    // del pequeño, el grande y sus pines que tocan algo. La línea del acople
    // engancha a esos pines, no a todo el conector. Vacíos en uno de siempre
    QString     primer_pin, grande;
    QStringList ocupados;
};
struct HiloGui {
    QString a, b;             // "N/CN9.2", "S/J9.1"
    QString placa_a, placa_b;
};
// Una arista del grafo de placas: A y B están unidas, y por qué.
struct EnlaceGui {
    QString placa_a, placa_b;
    QString por;              // "N/CN5 ⇄ S/J5", o "hilo N/CN9.2 - S/J9.1"
};

// LA VISTA 3D de una placa (F8 de la CNC de mcu-sim, su doc/analisis_cnc.md
// §9): el <vista3d> de T_PLACA, tal cual -los atributos de cada <solido> y
// cada <superficie>-. Lo interpreta `escena3d.h`.
struct Elemento3dGui {
    QString etiqueta;                 // "solido" o "superficie"
    QHash<QString, QString> attrs;
};
struct Vista3dGui {
    QString placa;                    // su id en el sistema, o vacío
    QString camara, mira;             // "x y z", en mm; vacíos si no se dicen
    QVector<Elemento3dGui> elementos;
};

// El <analizador> de la placa o del sistema (fase G del analizador lógico,
// doc/analisis_analizador_logico.md de mcu-sim, §18): lo que trae puesto
struct AnalizadorGui {
    bool        hay = false;
    bool        hay_completa = false, completa = false;
    QStringList sondas;              // como --sonda: «qd», «clr:analogica:0.01»
    QStringList decodificadores;     // «uart rx=PA2 baud=115200 8N1»
    QMap<QString, QString> disparo;  // sus atributos; vacío si no hay
};

struct PlacaGui {
    QString           nombre;
    // Vacías en una placa suelta: es como se sabe que esto es un sistema.
    QVector<SubPlacaGui> placas;
    QVector<AcopleGui>   acoples;
    QVector<HiloGui>     hilos;
    int                  n_hilos = 0;     // = hilos.size()
    // Lo mismo que SubPlacaGui::ilustracion y ::tabla, para una placa suelta
    QString              ilustracion;
    QVector<EnlaceTabla> tabla;
    // Plan §38: la disposición que trae el XML -de una placa suelta, su giro
    // y su escala; de las de un sistema, en cada SubPlacaGui-, el lienzo y
    // las rutas
    int                  giro = 0;
    double               escala = 1.0;
    bool                 lienzo_fijo = false;
    double               lienzo[4] = {0, 0, 0, 0};    // x, y, ancho, alto, en mm
    QVector<RutaGui>     rutas;
    // Las vistas 3D: una por placa que la declare
    QVector<Vista3dGui>  vistas3d;
    // El analizador lógico que trae (fase G)
    AnalizadorGui        analizador;
    // La tabla de una placa: su id en el sistema, o vacío si no lo es
    QVector<EnlaceTabla> tabla_de(const QString& placa_id) const;
    bool es_sistema() const { return !placas.isEmpty(); }
    // El grafo de placas: una arista por cada par de placas VECINAS en un
    // acople -en una pila, cada una con la siguiente, en el orden del
    // acople- y una por cada hilo que va de una placa a otra.
    QVector<EnlaceGui> enlaces() const;
    const SubPlacaGui* subplaca(const QString& id) const;
    QStringList       mcus;   // "u0 (STM32F407VG)", "N/u0 (...)"; vacía si ninguno
    QVector<PiezaGui> piezas; // en el orden del catálogo: `idx` es su posición
    QStringList       avisos; // componentes de la placa que el catálogo no trae

    int n_observables() const;
    int n_interesantes() const;
    int n_mandos() const;
};

// Lee T_CATALOGO. false, y `error` dice por qué, si no es XML o no es un
// catálogo.
bool lee_catalogo(const QByteArray& xml, QVector<PiezaGui>& piezas, QString& error);

// Lee T_PLACA -una <placa>, o desde la versión 2 un <sistema>- y la junta con
// el catálogo ya leído.
bool junta_placa(const QByteArray& xml, const QVector<PiezaGui>& catalogo,
                 PlacaGui& placa, QString& error);

} // namespace mcusim

#endif // MCU_SIM_GUI_PLACA_H
