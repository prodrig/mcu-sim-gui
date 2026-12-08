// =============================================================================
// historia_ondas.h — Lo capturado por las sondas: cada cambio, guardado
//
// Fase C del analizador lógico (doc/analisis_analizador_logico.md de mcu-sim,
// §4.2). `Sesion::cambios()` entrega cada T_CAMBIOS; esto lo guarda por sonda,
// en orden, y contesta lo que el visor necesita:
//
//   * el VALOR de una sonda en un instante, con sus tramos (fase B2): un
//     escalón se queda; una exponencial sigue su ley; y si el registro
//     siguiente es una RECTA, se va en línea recta desde el punto de este -su
//     instante y su valor en él- hasta el suyo. Búsqueda binaria;
//   * los registros entre dos instantes, para pintarlos;
//   * los HUECOS que dijo el modelo -ahí no se sabe qué pasó-;
//   * las MEDIDAS de una digital entre dos instantes: flancos, periodo,
//     frecuencia, ciclo de trabajo y los pulsos más corto y más largo;
//   * y EXPORTAR a VCD, para GTKWave, Surfer o PulseView.
//
// Con un PRESUPUESTO de memoria: si lo guardado pasa de él, se olvida lo más
// viejo -el primer cuarto del tiempo guardado-, y cada sonda se queda con su
// valor en el corte. El tiempo, en picosegundos, como llega.
//
// Sin Qt Widgets: va en la biblioteca `sesion`, y la prueban `prueba_cruzada`
// contra un mcu-sim de verdad y `prueba_analizador`.
// =============================================================================
#ifndef MCU_SIM_GUI_HISTORIA_ONDAS_H
#define MCU_SIM_GUI_HISTORIA_ONDAS_H

#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>
#include <vector>

#include "proto_io.h"

namespace mcusim {

class HistoriaOndas {
public:
    using Cambio = proto::Cambio;
    struct Hueco { quint64 desde, hasta; };
    // El valor de una sonda en un instante
    struct Valor {
        bool   hay = false;      // antes del primer registro, o sin sonda: no
        quint8 clase = 0;        // la del registro en vigor: 0, 1, Z, o analógica
        double v = 0.0;
        bool   z() const { return clase == proto::CC_Z; }
    };
    // Lo que se mide en una digital entre dos instantes
    struct Medidas {
        int     subidas = 0, bajadas = 0;
        double  periodo_ps = 0;     // la media entre subidas; 0 si hay menos de dos
        double  frecuencia_hz = 0;
        double  ciclo = -1;         // la fracción a 1 en los periodos enteros; -1 si no hay
        double  pulso_min_ps = 0, pulso_max_ps = 0;   // los tramos a 1 enteros
    };

    // Una captura nueva: olvida lo anterior. `sondas`, como se pidieron
    void empieza(quint32 id, const QStringList& sondas);
    // Un T_CAMBIOS. Los de otra captura, no
    void anade(quint32 captura, quint64 t_desde, quint64 t_hasta, quint64 hueco_desde,
               quint64 hueco_hasta, const std::vector<Cambio>& registros);
    void olvida();

    quint32     captura() const { return id_; }
    int         n_sondas() const { return int(sondas_.size()); }
    QString     nombre(int k) const;          // «ck», sin el tipo
    QString     texto(int k) const;           // como se pidió: «clr:analogica:0.01»
    // Si es analógica: lo dice algún registro suyo, o se pidió así
    bool        analogica(int k) const;
    const std::vector<Cambio>& registros(int k) const { return sondas_[size_t(k)].regs; }
    const QVector<Hueco>&      huecos() const { return huecos_; }
    // Desde cuándo hay algo guardado y hasta cuándo se sabe
    quint64     t_inicio() const { return t_inicio_; }
    quint64     t_hasta() const { return t_hasta_; }
    bool        vacia() const;

    Valor valor(int k, double t_ps) const;
    // El índice del último registro de k con t <= t_ps; -1 si no hay
    int   indice(int k, double t_ps) const;
    // El primer flanco de una digital después (o antes, `atras`) de t_ps;
    // -1 si no hay
    double flanco(int k, double t_ps, bool atras) const;
    // El mínimo y el máximo de una analógica entre dos instantes (para la escala)
    bool  extremos(int k, double t0, double t1, double& mn, double& mx) const;
    Medidas mide(int k, double t0, double t1) const;
    // Si [t0, t1] toca un hueco
    bool  en_hueco(double t0, double t1) const;

    // El VCD: los nombres, partidos por '/' y '.' en ámbitos, como el de
    // mcu-sim --vcd. Las exponenciales y las rectas se escriben muestreadas
    // cada `paso_ps` (1 µs) mientras duran. false, con `error`, si no se pudo
    bool exporta_vcd(const QString& ruta, QString* error = nullptr, double paso_ps = 1e6) const;

    // El presupuesto, en bytes (64 MB por omisión)
    void   pon_presupuesto(std::size_t bytes) { presupuesto_ = bytes; recorta(); }
    std::size_t bytes() const;
    quint64 olvidados() const { return olvidados_; }   // registros, por el presupuesto

private:
    struct Sonda {
        QString texto;
        bool    pedida_analogica = false;
        bool    vista_analogica = false;
        std::vector<Cambio> regs;
    };
    static double en_su_ley(const Cambio& c, double t_ps);
    void recorta();

    quint32 id_ = 0;
    std::vector<Sonda> sondas_;
    QVector<Hueco> huecos_;
    quint64 t_inicio_ = 0, t_hasta_ = 0;
    bool    hay_ = false;
    std::size_t presupuesto_ = std::size_t(64) * 1024 * 1024;
    quint64 olvidados_ = 0;
};

} // namespace mcusim

#endif // MCU_SIM_GUI_HISTORIA_ONDAS_H
