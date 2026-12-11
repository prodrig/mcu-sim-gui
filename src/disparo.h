// =============================================================================
// disparo.h — El disparo del analizador lógico: dónde mirar en lo capturado
//
// Fase D de doc/analisis_analizador_logico.md (mcu-sim), §4.3: como en un
// osciloscopio, la vista no corre con el final de lo que llega, sino que se
// queda quieta alrededor de un instante que cumple una condición:
//
//   * FLANCO: una digital que sube, baja o cualquiera de las dos; en una
//     analógica, que cruza el `nivel` subiendo, bajando o en los dos sentidos
//     -con su ley de la fase B2: el instante del cruce de una exponencial o
//     de una recta, no el del registro-;
//   * NIVEL: que la sonda ESTÉ por encima (o por debajo) del nivel -el de
//     una digital, 0,5: alta o baja-; si ya lo está, dispara enseguida;
//   * PATRÓN: varias digitales a la vez, cada una a 0, a 1 o X (no importa):
//     dispara cuando empieza a cumplirse.
//
// La fase E lo lleva también al modelo: `para_si_de` lo escribe como un
// T_PARA_SI, y el modelo se pone en pausa en el disparo (el efectivo, con su
// retardo).
//
// Y el `Disparador`, con sus tres MODOS:
//
//   * ÚNICO: el primer disparo después de armarlo, y se para;
//   * NORMAL: cada adquisición completa -el disparo con lo de después hasta
//     llenar la vista-; la siguiente se busca detrás de ella. Sin disparo, se
//     queda la última;
//   * AUTOMÁTICO: como el normal, pero si pasa una vista entera de tiempo
//     simulado sin disparo, enseña lo último, como sin disparo.
//
// Con la POSICIÓN: qué parte de la vista va antes del disparo (la mitad, por
// omisión). Y con un RETARDO (`dly`): el disparo se hace efectivo ese tiempo
// después de cumplirse la condición -`rst=1 dly=1ms`, 1 ms después de que
// rst llegue a 1-; la vista se pone alrededor del instante efectivo, y lo
// que pase entre medias no cuenta como otra condición. Sin Qt Widgets: va en la biblioteca `sesion`, con HistoriaOndas.
// =============================================================================
#ifndef MCU_SIM_GUI_DISPARO_H
#define MCU_SIM_GUI_DISPARO_H

#include <QMap>
#include <QPair>
#include <QString>
#include <QVector>

#include "historia_ondas.h"

namespace mcusim {

struct Disparo {
    enum Tipo { LIBRE, FLANCO, NIVEL, PATRON };
    // En un NIVEL: SUBE es «por encima» y BAJA «por debajo»
    enum Sentido { SUBE, BAJA, AMBOS };
    Tipo    tipo = LIBRE;
    Sentido sentido = SUBE;
    QString sonda;                  // como se pidió o su nombre: «ck», «C1.tension»
    double  nivel = 1.65;           // el de una analógica
    QVector<QPair<QString, int>> patron;   // las que importan: 0 o 1
    double  retardo_ps = 0;         // dly: de la condición al disparo efectivo

    // «ck=1 rst=0 dir=X dly=1ms»: separado por espacios o comas; X, o no
    // decirla, es que no importa; `dly=`, el retardo, a `retardo` si se da
    // (si no, se acepta y se ignora). false, con `error`, si no se entiende
    static bool lee_patron(const QString& texto, QVector<QPair<QString, int>>& p,
                           QString* error = nullptr, double* retardo = nullptr);
    QString     texto_patron() const;      // sin el dly
    // «1ms», «2.5 us», «250µs», «40ns», «100ps», «1s» -o un 0-: a picosegundos.
    // false si no es un tiempo (también sin unidad, salvo el 0) o es negativo
    static bool    lee_tiempo(const QString& texto, double& ps);
    static QString texto_tiempo(double ps);   // «1ms», «2.5us»: lo que lee lee_tiempo
};

// La sonda de ese nombre en lo capturado; -1 si no está
int sonda_de(const HistoriaOndas& h, const QString& nombre);

// Fase E: el disparo como condición de parada para el modelo (T_PARA_SI),
// con las sondas por su número en lo capturado -el de su línea en T_CAPTURA-.
// Sin disparo, PS_NADA (la desarma). false, con `error`, si una sonda no se
// captura o el patrón no se entiende
bool para_si_de(const HistoriaOndas& h, const Disparo& d, quint32 id, proto::CabParaSi& c,
                QVector<proto::PatronParaSi>& patron, QString* error = nullptr);

// El primer instante en (desde, hasta] -en [desde, hasta] para un NIVEL- en
// que se cumple el disparo; -1 si no hay, o si una sonda no está
double busca_disparo(const HistoriaOndas& h, const Disparo& d, double desde, double hasta);

class Disparador {
public:
    enum Modo { UNICO, NORMAL, AUTOMATICO };
    enum Estado {
        PARADO,        // no busca: la vista, quieta
        ESPERA,        // armado, sin disparo todavía
        DISPARADO,     // la vista enseña un disparo
        SIN_DISPARO,   // automático: no llega, y se enseña lo último
    };

    void   pon(const Disparo& d) { d_ = d; }
    const Disparo& disparo() const { return d_; }
    void   pon_modo(Modo m) { modo_ = m; }
    Modo   modo() const { return modo_; }
    // La parte de la vista antes del disparo, de 0 a 1
    void   pon_antes(double f) { antes_ = f < 0 ? 0 : (f > 1 ? 1 : f); }
    double antes() const { return antes_; }

    // En marcha: busca desde `desde` (ps). Olvida el disparo de antes
    void   arma(double desde);
    void   para() { estado_ = PARADO; pendiente_ = -1; }
    Estado estado() const { return estado_; }
    bool   en_marcha() const { return estado_ != PARADO; }

    // Con lo nuevo de `h` y el ancho de la vista: true si la vista tiene que
    // irse a [t0, t0 + ancho]. En el modo único, tras el disparo se para
    bool   mira(const HistoriaOndas& h, double ancho, double& t0);
    // El instante del disparo que se enseña -el efectivo, con su retardo-;
    // -1 si no hay. Y el de su condición: t_disparo() - dly
    double t_disparo() const { return t_; }
    double t_condicion() const { return tc_; }
    int    disparos() const { return disparos_; }   // los encontrados desde que se armó

private:
    Disparo d_;
    Modo    modo_ = NORMAL;
    double  antes_ = 0.5;
    Estado  estado_ = PARADO;
    // pendiente_: una condición cumplida cuyo disparo aún no se puede enseñar
    // -falta su retardo o lo de después-
    double  desde_ = 0, pendiente_ = -1, t_ = -1, tc_ = -1, referencia_ = 0;
    int     disparos_ = 0;
};

// Fase G: todo lo de la fila del disparo -el disparo, el modo, la parte de
// antes y si para la simulación-, para guardarlo en la placa (<disparo>) o
// en la configuración de la ventana, con los mismos atributos
struct ConfigDisparo {
    Disparo          d;
    Disparador::Modo modo = Disparador::NORMAL;
    int              antes = 50;      // %
    bool             para = false;
    bool operator==(const ConfigDisparo& o) const;
};
// De los atributos de un <disparo> (tipo, sonda, sentido, nivel, patron, dly,
// modo, antes, para). Vacíos: sin disparo. false, con `error`, si no valen
bool lee_config_disparo(const QMap<QString, QString>& at, ConfigDisparo& c, QString* error = nullptr);
// Y al revés; vacío sin disparo
QMap<QString, QString> atributos_disparo(const ConfigDisparo& c);

} // namespace mcusim

#endif // MCU_SIM_GUI_DISPARO_H
