// =============================================================================
// ventana_principal.h — la ventana
//
// Desde la fase 3 del plan (`doc/plan_dos_procesos.md`) escucha al abrirse, y
// cuando un `mcu-sim --gui` se conecta:
//
//   * contesta el saludo (`Sesion`);
//   * construye un panel por PIEZA a partir de la placa y el catálogo que
//     manda el modelo (`construye_panel`), sin conocer un tipo de C++ suyo;
//   * habilita «Arrancar» cuando el modelo dice que está esperando, y «Parar».
//
// Desde la fase 4, con la simulación en marcha:
//
//   * se suscribe, en cuanto el modelo dice T_LISTO, a los observables que
//     pinta -los que cada pieza sugiere-, cada PERIODO_NS de tiempo simulado;
//   * pone en cada indicador el valor que llega en las instantáneas;
//   * enseña los dos relojes de T_ESTADO, y cuántas instantáneas se han
//     perdido si alguna se ha perdido: mejor decir que va por detrás que
//     mentir con un indicador que parece al día;
//   * y una lista de avisos: los de la placa, que llegan antes de arrancar, y
//     los del modelo, en marcha.
//
// Desde la fase 5, los mandos:
//
//   * se activan con T_LISTO -lo que se toca antes de arrancar se aplica en
//     t = 0- y se apagan cuando el modelo termina o se va;
//   * cada control manda su orden al momento (`Sesion::ordena`);
//   * los ecos que no son RES_OK van a la lista de avisos: una orden a una
//     pieza o un mando que no existen lo dice aquí, y una fuera de rango la
//     dice ya el modelo con su propio T_AVISO, así que no se repite.
//
// Desde la fase 6, el control:
//
//   * el RITMO se elige antes de arrancar: tiempo real, a la mitad, libre o a
//     demanda -que arranca en pausa y solo avanza con «Paso»-;
//   * en marcha, «Pausa» / «Sigue» y «Parar». El botón de pausa dice lo que
//     dijo el último T_ESTADO, no lo que se pidió: la pausa la decide el
//     modelo;
//   * a demanda, «Paso» avanza los milisegundos que diga su casilla, y se
//     vuelve a habilitar cuando el modelo dice que está otra vez en pausa;
//   * con `--stopped-core-stops-sim` (una opción más del diálogo, que la lee
//     de `--argumentos`), los relojes dicen «congelada» mientras el modelo
//     diga F_CONGELADA: un núcleo parado por el depurador tiene el tiempo
//     detenido.
//
// Desde la fase 7, lanza el modelo ella misma:
//
//   * escucha PRIMERO, en el puerto de la configuración; si está cogido, en
//     otro que le dé el sistema, sin decir nada —es una preferencia, no una
//     exigencia—, y ese es el que le pasa al hijo en `--gui`;
//   * «Simulación ▸ Lanzar mcu-sim…» abre el diálogo de lanzamiento
//     (`dialogo_lanzamiento.h`), construido con lo que dice `mcu-sim
//     --argumentos`; al aceptarlo guarda la configuración y lanza
//     (`lanzador.h`). «Lanzar otra vez» repite lo último sin diálogo;
//   * abajo, junto a los avisos, una pestaña con la salida de `mcu-sim`, la de
//     error en rojo: el arranque, el resumen de los LEDs, un `muere()`;
//   * si `mcu-sim` termina, se estrella o lo matan desde fuera, lo dice; si se
//     cierra la ventana con él corriendo, primero le pide parar (T_PARA), y si
//     no termina en un par de segundos, lo mata. Nunca queda un hijo huérfano
//     simulando para nadie.
//
// Desde la fase 1 de las ilustraciones (`doc/analisis-uso-ilustraciones.md`),
// el dibujo de cada placa:
//
//   * la «Ilustración», con el dibujo SVG de cada placa -el suyo o uno
//     generado (fase 5)-, todas juntas y unidas por líneas en un sistema
//     (fase 6), va en SU PROPIA VENTANA, aparte de esta, para ponerla donde
//     se quiera y tan grande como se quiera -en otra pantalla, junto al
//     IDE-; esta se queda con el panel de siempre, con todo. Se abre sola en
//     cuanto alguna placa trae dibujo, y «Vista ▸ Ilustración» (Ctrl+I) la
//     abre y la cierra cuando se quiera, también con el dibujo generado.
//     Cerrarla no la destruye: sigue al día, y al volver a abrirla sale
//     donde estaba. «Siempre encima» vale para las dos;
//   * (fase 4) el dibujo de cada placa lo manda `mcu-sim` (T_ILUSTRACION), y
//     se le aplica la tabla de enlaces que la placa trae en T_PLACA;
//   * «Vista ▸ Abrir dibujo de la placa…» (o el botón de su recuadro) abre
//     otro SVG a mano. Lo que se ha encontrado en él -y lo que no- va a la
//     lista de avisos;
//   * (fase 2) los observables se ven en el dibujo -el brillo de un LED, la
//     tapa hundida, la alarma, las etiquetas-, y la suscripción es la UNIÓN
//     de lo que pintan el panel y la ilustración;
//   * (fase 3) los mandos se tocan en el dibujo: un clic, Ctrl+clic, la rueda
//     y el botón derecho, y sus órdenes salen por el mismo sitio que las del
//     panel;
//   * la ventana RECUERDA cada dibujo abierto por el nombre de la placa: al
//     volver a lanzar, o en las dos placas iguales de una pila, sale solo.
//
// Y cada PuenteSerie en memoria tiene su PESTAÑA abajo, junto a «Avisos» y
// «mcu-sim» (`consola_serie.h`): un terminal, con lo enviado y lo recibido de
// dos colores, una entrada con \xNN y las casillas de CR, LF y CRC. Se puede
// mandar con la simulación en marcha. Una pestaña con algo nuevo que no se
// está mirando sale con el nombre en azul. El panel y las pestañas se
// reparten la altura con un separador que se arrastra.
//
// Y la pestaña «Analizador» (fase C de doc/analisis_analizador_logico.md de
// mcu-sim, `analizador.h`): las sondas que se piden al modelo -solas antes de
// arrancar, para grabar desde t = 0-, las ondas de lo que llega en T_CAMBIOS,
// los cursores y las medidas. La lista de sondas se recuerda por placa.
//
// Lanzarlo desde una consola con `--gui` sigue valiendo: la ventana no
// distingue quién lanzó al modelo que se le conecta.
// =============================================================================
#ifndef MCU_SIM_GUI_VENTANA_PRINCIPAL_H
#define MCU_SIM_GUI_VENTANA_PRINCIPAL_H

#include <QMainWindow>
#include <QPointer>

#include "analizador.h"
#include "argumentos.h"
#include "consola_serie.h"
#include "configuracion.h"
#include "lanzador.h"
#include "ilustracion.h"
#include "panel.h"
#include "sesion.h"
#include "ventana_ayuda.h"

class QComboBox;
class QLabel;
class QAction;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QTabWidget;
class QSpinBox;
class QPushButton;
class QScrollArea;
class QSplitter;

namespace mcusim {

class Escena3d;
class VentanaAyuda;

class VentanaPrincipal : public QMainWindow {
    Q_OBJECT
public:
    // Las carpetas de búsqueda de placas y sistemas: el diálogo, y ponerlas
    // (se guardan en la configuración y van a mcu-sim como --buscar)
    bool edita_carpetas();
    void pon_carpetas(const QStringList& l);
    explicit VentanaPrincipal(quint16 puerto = proto::PUERTO_OMISION,
                              QWidget* padre = nullptr);
    explicit VentanaPrincipal(const Configuracion& c, QWidget* padre = nullptr);

    Sesion&   sesion() { return ses_; }
    Lanzador& lanzador() { return lanz_; }
    const Configuracion& configuracion() const { return cfg_; }
    // Plan §45: si se puede EDITAR la ilustración -colocar placas, enrutar
    // líneas, abrir otro dibujo-. Es `--edit` en la línea de órdenes; sin él,
    // solo se enseñan y se esconden las conexiones. Por omisión, sí: así la
    // construyen las pruebas
    void pon_editable(bool si);
    bool editable() const { return editable_; }
    // Lo que va detrás de `--gui` al lanzar: el host y el puerto en el que de
    // verdad se escucha.
    QString destino_gui() const;

    // Lanza `mcu-sim` con la configuración que tenga, sin diálogo. Si no
    // tiene aún su lista de opciones, se la pide. false si no se pudo, y la
    // barra de estado y la consola dicen por qué.
    bool lanza();
    // Abre el diálogo; si se acepta, guarda la configuración y lanza.
    void abre_dialogo();

    // Plan §38: el XML del que salió la placa, si lo lanzó esta ventana -su
    // `placa=` de T_HOLA, desde el directorio de trabajo-; vacío si no
    QString ruta_xml() const;
    // Escribe lo colocado en ese XML (`disposicion_xml.h`) y olvida lo de la
    // configuración para esa placa, que ya está en el XML. false, y `error`
    // dice por qué, si no se pudo; entonces el fichero no cambia
    bool escribe_xml(const QString& ruta, QString* error = nullptr);

    // Cada cuánto tiempo SIMULADO se pide una instantánea por omisión: 60 por
    // segundo simulado, que a tiempo real -el ritmo por omisión- son 60 por
    // segundo de pared. Con ritmo libre son muchas más, y la cola las tira si no
    // da abasto: se ve que va por detrás. La configuración lo puede cambiar
    // (`vista.periodo_ms`).
    static constexpr quint64 PERIODO_NS = 16666667;

    // Pone el dibujo de una placa -su id en el sistema, o vacío si no lo es-
    // y en las demás placas que se llamen igual, y lo recuerda por ese nombre.
    // false, con `error`, si no hay placa o el SVG no sirve.
    bool abre_dibujo(const QString& placa_id, const QByteArray& svg,
                     QString* error = nullptr);
    // Elige el fichero con un diálogo y lo abre. Con `placa_id` nulo, pregunta
    // antes de qué placa es, si hay varias.
    void elige_dibujo(const QString& placa_id = QString());

    // Las pestañas de los puentes serie en memoria, en el orden del catálogo
    const QVector<ConsolaSerie*>& series() const { return series_; }
    // La del analizador lógico (fase C)
    Analizador* analizador() const { return analizador_; }
    // Pide al modelo esas sondas (T_CAPTURA) y empieza a guardar lo que llegue
    void pide_captura(const QStringList& sondas, bool completa);
    void pon_analizador_de(const PlacaGui& p);    // fase G: lo guardado, o lo de la placa

    // Plan §57: el menú «Ayuda». Lo de mcu-sim solo sale si se conoce su
    // ejecutable (`ejecutable_mcu_sim()` no vacío); el menú se rehace cada vez
    // que se abre, por si ha cambiado la configuración
    QMenu* menu_ayuda() const { return menu_ayuda_; }
    void   rehace_menu_ayuda();
    QString ejecutable_mcu_sim() const;
    // La ventana de una entrada -«rapida», «referencia», «compilacion»,
    // «sim_guia», «sim_sistemas», «sim_placas», «sim_piezas»-, si se ha abierto
    VentanaAyuda* ventana_ayuda(const QString& clave) const { return ayudas_.value(clave); }
    // Cada entrada, para las pruebas y para el menú. Devuelven su ventana
    // (o el cuadro, en las dos «Acerca de»)
    VentanaAyuda* ayuda_documento(const QString& clave);
    VentanaAyuda* ayuda_sim_guia();
    VentanaAyuda* ayuda_sim_catalogo(bool sistemas);
    VentanaAyuda* ayuda_sim_piezas();
    QWidget* acerca_de();
    QWidget* acerca_de_sim();

private:
    void espera_modelo();
    void pon_placa();
    void termina(quint32 motivo, qint32 codigo, quint64 t_sim_ns);
    void pon_aviso(quint32 nivel, quint64 t_sim_ns, const QString& origen,
                   const QString& texto);
    void pon_relojes(quint64 t_sim_ns, double t_pared_s, quint64 deltas);
    void pon_eco(quint64 t_sim_ns, quint16 pieza, quint16 mando, float valor,
                 quint32 resultado);
    void apaga_mandos()
    {
        if (panel_) panel_->activa_mandos(false);
        if (ilus_) ilus_->activa_mandos(false);
    }
    void ordena(quint16 pieza, quint16 mando, float v);
    void pon_controles();
    void pon_series();
    void llega_serie(quint16 pieza, const QByteArray& b);
    void suscribe();
    bool pon_dibujos(const QStringList& cuales, const QByteArray& svg, const QString& fichero,
                     QString* error = nullptr);
    void llega_dibujo(int i);
    void construye();
    void escucha();
    void consola(const QString& texto, const QString& color = QString());
    void hijo_termino(int codigo, bool estrellado);
    void closeEvent(QCloseEvent* e) override;
    // La ventana de la ilustración: se crea la primera vez que hace falta, y
    // se enseña -la primera vez, al lado de esta, si cabe- o se esconde
    void ver_ilustracion(bool si);
    // La vista 3D (F8 de la CNC): su ventana, que se crea al abrirla la
    // primera vez, con la escena de la placa (`escena3d.h`)
    void ver_3d(bool si);
    void pon_encima(QWidget* w, bool si);
    bool eventFilter(QObject* o, QEvent* e) override;

    Configuracion cfg_;
    ArgumentosCli args_;
    Sesion        ses_;
    Lanzador      lanz_;
    quint16       puerto_ = 0;
    bool          conecto_hijo_ = false;
    bool          editable_ = true;
    QTabWidget*   abajo_     = nullptr;
    QPlainTextEdit* consola_ = nullptr;
    QAction*      act_lanzar_ = nullptr;
    QAction*      act_otra_   = nullptr;
    QAction*      act_detener_ = nullptr;
    QAction*      act_encima_ = nullptr;
    QLabel*       resumen_   = nullptr;
    QScrollArea*  centro_    = nullptr;
    QPushButton*  arrancar_  = nullptr;
    QPushButton*  parar_     = nullptr;
    QComboBox*    ritmo_     = nullptr;
    QPushButton*  pausa_     = nullptr;
    QPushButton*  paso_      = nullptr;
    QSpinBox*     paso_ms_   = nullptr;
    Panel*        panel_     = nullptr;
    QWidget*      ventana_ilus_ = nullptr;   // la ventana aparte, con `ilus_`
    bool          ilus_colocada_ = false;     // ya se ha enseñado una vez
    VistaIlustracion* ilus_  = nullptr;
    QAction*      act_ver_ilus_ = nullptr;    // Vista ▸ Ilustración
    QAction*      act_ver_3d_ = nullptr;      // Vista ▸ 3D
    Escena3d*     escena3d_ = nullptr;      // la de la placa, si declara una
    QWidget*      ventana3d_ = nullptr;       // su ventana, con la Vista3d dentro
public:
    // Para las pruebas: la escena 3D y su ventana, si las hay
    Escena3d* escena3d() const { return escena3d_; }
    QWidget*  ventana3d() const { return ventana3d_; }
private:
    QAction*      act_dibujo_ = nullptr;
    // Los dibujos abiertos a mano, por el NOMBRE de la placa (`nucleo-f446re`)
    QHash<QString, QByteArray> dibujos_;
    QLabel*       relojes_   = nullptr;
    QListWidget*  avisos_    = nullptr;
    QVector<ConsolaSerie*> series_;
    QSplitter*    corte_     = nullptr;    // el panel arriba, las pestañas abajo
    Analizador*   analizador_ = nullptr;
    quint32       captura_   = 0;          // el id del último T_CAPTURA
    QMenu*        menu_ayuda_ = nullptr;
    QHash<QString, QPointer<VentanaAyuda>> ayudas_;
    QHash<QString, QString> ayuda_piezas_;  // `mcu-sim --help TIPO`, ya pedido
    VentanaAyuda* ventana_de_ayuda(const QString& clave, const QString& titulo);
};

} // namespace mcusim

#endif // MCU_SIM_GUI_VENTANA_PRINCIPAL_H
