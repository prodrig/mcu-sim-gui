// =============================================================================
// analizador.h — La pestaña «Analizador»: qué sondas, y sus ondas
//
// Fase C de doc/analisis_analizador_logico.md (mcu-sim): el analizador lógico
// en la ventana. Va abajo, en una pestaña junto a «Avisos» y «mcu-sim»:
//
//   * ARRIBA, las sondas: se escriben como la `--sonda` de mcu-sim -`PA5`,
//     `N/u0.PA5`, `LD1.encendido`, `clr:analogica:0.01`-, con un
//     autocompletado de los nodos y los observables de la placa; «Añadir» y
//     «Quitar» (la elegida en el visor). El modo -con huecos o completa- y
//     «Capturar», que las pide al modelo: antes de arrancar se piden solas
//     con T_LISTO, y graban desde t = 0; en marcha, al pulsarlo. La lista se
//     recuerda por placa (`Configuracion::sondas`);
//   * EN MEDIO, el visor (`visor_ondas.h`), con «Ajustar», «Seguir» y
//     «Exportar VCD…»;
//   * el DISPARO (fase D, `disparo.h`): sin disparo la vista sigue el final;
//     con él -flanco, nivel o patrón-, se queda quieta alrededor del
//     instante que lo cumple, con la parte de antes que se diga, en modo
//     único, normal o automático; con un retardo (dly) desde la condición
//     hasta el disparo efectivo; «En marcha» o «Parado»; y con «Parar la
//     simulación» (fase E), el modelo se pone en pausa en él (T_PARA_SI);
//   * los DECODIFICADORES (fase F, `decodificadores.h`): UART, SPI e I²C
//     sobre las sondas digitales, escritos en una línea -«uart rx=PA2
//     baud=115200 8N1»-, cada uno en su fila del visor; se recuerdan por
//     placa como las sondas, y «Exportar tramas...» los saca en CSV;
//   * lo que trae la PLACA (fase G, su <analizador>): «Los de la placa»
//     vuelve a sus sondas, sus decodificadores y su disparo;
//   * ABAJO, las medidas: los dos cursores y lo que hay entre ellos -Δt y
//     1/Δt-, y de la sonda elegida, entre los cursores o en lo que se ve, los
//     flancos, el periodo, la frecuencia, el ciclo de trabajo y los pulsos.
//
// No habla con el modelo: pide (`pide_captura`) y la ventana manda; le llega
// lo de `Sesion::cambios()` por `llegan()`.
// =============================================================================
#ifndef MCU_SIM_GUI_ANALIZADOR_H
#define MCU_SIM_GUI_ANALIZADOR_H

#include <QWidget>

#include "decodificadores.h"
#include "disparo.h"
#include "historia_ondas.h"
#include "visor_ondas.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStringListModel;

namespace mcusim {

class Analizador : public QWidget {
    Q_OBJECT
public:
    explicit Analizador(QWidget* padre = nullptr);

    // Las que se piden; cambiarlas no las pide (eso es `capturar`)
    QStringList sondas() const { return sondas_; }
    void        pon_sondas(const QStringList& s);
    bool        anade(const QString& sonda);    // false si está vacía o repetida
    void        quita(int k);
    bool        quita(const QString& sonda);   // por su texto; false si no estaba
    bool        completa() const;
    void        pon_completa(bool si);
    // Lo que el autocompletado ofrece: los nodos y los observables
    void        pon_candidatos(const QStringList& c);
    QStringList candidatos() const { return candidatos_; }
    // Lo que puede ocupar lo guardado, en MB
    void        pon_presupuesto_mb(int mb) { h_.pon_presupuesto(std::size_t(mb) << 20); }

    // Una captura empieza con este id: lo de antes se olvida
    void empieza(quint32 id);
    // Un T_CAMBIOS
    void llegan(quint32 captura, quint64 t_desde, quint64 t_hasta, quint64 hueco_desde,
                quint64 hueco_hasta, const std::vector<proto::Cambio>& regs);

    const HistoriaOndas& historia() const { return h_; }
    VisorOndas*          visor() const { return visor_; }
    // El texto de las medidas, el de abajo
    QString              medidas() const;
    // Habilita «Capturar» (con un modelo que escucha)
    void                 pon_modelo(bool si);
    bool                 exporta(const QString& ruta, QString* error = nullptr) const
    {
        return h_.exporta_vcd(ruta, error);
    }

    // El disparo: lo que dicen los controles. Cambiarlo lo arma
    Disparo              disparo() const;
    void                 pon_disparo(const Disparo& d);
    Disparador::Modo     modo_disparo() const;
    void                 pon_modo_disparo(Disparador::Modo m);
    void                 pon_antes(int por_ciento);
    // En marcha (busca) o parado (la vista, quieta)
    void                 pon_en_marcha(bool si);
    bool                 en_marcha() const;
    const Disparador&    disparador() const { return disparador_; }
    // Fase F: los decodificadores. `anade_decodificador`: false, con `error`,
    // si no se entiende; si usa una sonda que no está, la añade
    bool                 anade_decodificador(const QString& texto, QString* error = nullptr);
    void                 quita_decodificador(int i);
    QStringList          decodificadores() const;
    void                 pon_decodificadores(const QStringList& l);
    const QVector<Decodificacion>& decodificaciones() const { return dec_; }
    bool                 exporta_tramas(const QString& ruta, QString* error = nullptr) const;
    // Fase G: la fila del disparo entera, para guardarla y ponerla
    ConfigDisparo        config_disparo() const;
    void                 pon_config_disparo(const ConfigDisparo& c);
    // «Los de la placa»: si la placa trae un <analizador>, el botón lo pide
    void                 pon_hay_de_placa(bool si);
    // Fase E: «Parar la simulación»: con él, cada vez que se arma, el disparo
    // va también al modelo (`pide_parada`), que se pone en pausa en él
    void                 pon_parar(bool si);
    bool                 parar() const;
    bool                 parada_armada() const { return para_armada_; }
    // T_DISPARO: el modelo se ha parado por la condición `id`
    void                 parada_del_modelo(quint32 id, quint64 t_condicion_ps, quint64 t_parada_ps);
    QString              estado_disparo() const;

signals:
    // Que la ventana mande T_CAPTURA con estas sondas
    void pide_captura(const QStringList& sondas, bool completa);
    // La lista ha cambiado: para recordarla
    void cambian_sondas(const QStringList& sondas, bool completa);
    void cambian_decodificadores(const QStringList& decodificadores);
    // Fase G: la fila del disparo ha cambiado (para guardarla en la configuración)
    void cambia_disparo(const mcusim::ConfigDisparo& c);
    // «Los de la placa»: volver a las sondas, los decodificadores y el disparo
    // que trae el <analizador> de la placa
    void pide_los_de_la_placa();
    // Que la ventana mande T_PARA_SI (fase E); PS_NADA la desarma
    void pide_parada(const mcusim::proto::CabParaSi& c, const QVector<mcusim::proto::PatronParaSi>& patron);

private:
    void pinta_lista();
    void pon_medidas();
    void exporta_con_dialogo();
    void rellena_sondas_disparo();
    void arma();
    void mira_disparo();
    void pinta_estado();
    void arma_modelo();
    void avisa_disparo();
    void decodifica();
    void exporta_tramas_con_dialogo();

    HistoriaOndas h_;
    QStringList   sondas_, candidatos_;
    VisorOndas*   visor_ = nullptr;
    QLineEdit*    entrada_ = nullptr;
    QComboBox*    modo_ = nullptr;
    QPushButton*  capturar_ = nullptr;
    QCheckBox*    seguir_ = nullptr;
    QLabel*       lista_ = nullptr;
    QLabel*       medidas_ = nullptr;
    QStringListModel* modelo_completa_ = nullptr;
    Disparador    disparador_;
    QComboBox*    tipo_ = nullptr;
    QComboBox*    sonda_disparo_ = nullptr;
    QComboBox*    sentido_ = nullptr;
    QDoubleSpinBox* nivel_ = nullptr;
    QLineEdit*    patron_ = nullptr;
    QLineEdit*    retardo_ = nullptr;
    QComboBox*    modo_disparo_ = nullptr;
    QSpinBox*     antes_ = nullptr;
    QPushButton*  marcha_ = nullptr;
    QLabel*       estado_ = nullptr;
    QCheckBox*    para_ = nullptr;
    QVector<Decodificacion> dec_;
    QLineEdit*    dec_texto_ = nullptr;
    QPushButton*  de_placa_ = nullptr;
    ConfigDisparo ultimo_disparo_;
    bool          poniendo_ = false;
    bool          modelo_ = false, para_armada_ = false;
    quint32       id_para_ = 0;
    QString       error_para_;
    double        parada_tc_ = -1, parada_tp_ = -1;
};

} // namespace mcusim

#endif // MCU_SIM_GUI_ANALIZADOR_H
