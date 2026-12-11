// =============================================================================
// visor_ondas.h — El visor del analizador lógico: las ondas, con su eje
//
// Fase C de doc/analisis_analizador_logico.md (mcu-sim), §4.3. Pinta lo que
// guarda una `HistoriaOndas`, a mano con QPainter:
//
//   * a la izquierda, el nombre de cada sonda; una se ELIGE con un clic en su
//     nombre (las medidas son de ella);
//   * arriba, el EJE de tiempo, con marcas de 1, 2 o 5 por potencia de diez y
//     su unidad (ps, ns, µs, ms, s);
//   * una DIGITAL, como en un analizador: arriba el 1, abajo el 0, en medio y
//     de otro color la Z. Con más de un cambio en una columna de píxeles, una
//     barra llena: se ve que ahí pasa mucho, y no cuesta más pintar un millón
//     de flancos que mil (una búsqueda binaria por columna);
//   * una ANALÓGICA, como en un osciloscopio: en cada columna de píxeles, del
//     mínimo al máximo de lo que cae en ella -sus tramos de la fase B2 ya
//     evaluados- (fase D), con la escala de lo que se ve;
//   * los DECODIFICADORES (fase F, decodificadores.h), cada uno en su fila
//     debajo de las sondas: cada trama, una caja con su valor si cabe -roja
//     con un error de paridad o de trama, o un NACK-; START y STOP, marcas;
//     y donde hay más tramas que píxeles, una barra;
//   * el DISPARO (fase D, disparo.h): una línea naranja con un triángulo en
//     el eje, y el nivel de una analógica, punteado; con un retardo (dly),
//     su condición en una línea naranja a trazos, unida al disparo abajo;
//   * los HUECOS que dijo el modelo, rayados;
//   * dos CURSORES: un clic pone el A, Mayúsculas+clic (o el botón derecho)
//     el B; cerca de un flanco de la sonda de esa fila (6 píxeles), se pega a
//     él;
//   * la RUEDA acerca y aleja alrededor del ratón; arrastrar desplaza;
//     «ajustar» enseña todo; con «seguir», el final de lo que hay a la derecha.
// =============================================================================
#ifndef MCU_SIM_GUI_VISOR_ONDAS_H
#define MCU_SIM_GUI_VISOR_ONDAS_H

#include <QWidget>

#include "decodificadores.h"
#include "historia_ondas.h"

namespace mcusim {

class VisorOndas : public QWidget {
    Q_OBJECT
public:
    explicit VisorOndas(QWidget* padre = nullptr);

    void pon_historia(const HistoriaOndas* h) { h_ = h; update(); }
    // Fase F: los decodificadores, una fila por cada una de sus filas, debajo
    // de las sondas. La fila k, desde n_sondas(), es de ellos
    void pon_decodificaciones(const QVector<Decodificacion>* d) { dec_ = d; update(); }
    int  n_filas() const;
    // La fila k, si es de un decodificador: cuál y cuál de sus filas
    bool fila_decodificada(int k, int& i, int& f) const;
    // Las tramas de la fila k que caen en [t0, t1]; nullptr si no es de un decodificador
    const QVector<Trama>* tramas(int k) const;
    // Los mensajes de la fila k, si es de un decodificador de segundo nivel
    const QVector<Paquete>* paquetes(int k) const;
    // Lo que se ve, en ps
    double t0() const { return t0_; }
    double t1() const { return t0_ + ancho_; }
    void   pon_vista(double t0, double t1);
    void   ajusta();                          // todo lo guardado
    void   pon_seguir(bool si) { seguir_ = si; if (si) sigue(); update(); }
    bool   seguir() const { return seguir_; }
    // Lo nuevo: con «seguir», la vista se va al final
    void   actualiza();
    void   zoom(double factor, double t_centro);

    // Los cursores, en ps; < 0 si no está
    double cursor_a() const { return ca_; }
    double cursor_b() const { return cb_; }
    void   pon_cursores(double a, double b) { ca_ = a; cb_ = b; emit cursores(); update(); }
    int    elegida() const { return elegida_; }
    // El instante del disparo (< 0, ninguno) y el nivel, en la sonda k (-1, ninguna)
    // `tc`: el de su condición, si va antes por un retardo (dly); < 0, ninguno
    void   pon_disparo(double t, int k = -1, double nivel = 0, double tc = -1)
    {
        td_ = t; nivel_sonda_ = k; nivel_ = nivel; tc_ = tc; update();
    }
    double condicion() const { return tc_; }
    double disparo() const { return td_; }
    void   elige(int k) { elegida_ = k; emit cambia_eleccion(k); update(); }

    // Geometría, para las pruebas
    static constexpr int ANCHO_NOMBRES = 150;
    static constexpr int ALTO_EJE = 24;
    static constexpr int ALTO_DIGITAL = 26;
    static constexpr int ALTO_ANALOGICA = 70;
    static constexpr int ALTO_DECODIFICADA = 26;
    double x_de(double t_ps) const;
    double t_de(double x) const;
    int    fila_en(int y) const;      // -1 si en ninguna
    QRect  fila(int k) const;

    // «1,5 µs», «20 ns»...
    static QString tiempo(double t_ps, int decimales = 3);

signals:
    void cursores();
    void cambia_eleccion(int k);
    void vista_cambiada();

protected:
    void paintEvent(QPaintEvent*) override;
    void wheelEvent(QWheelEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;

private:
    void sigue();
    int  ancho_ondas() const { return std::max(10, width() - ANCHO_NOMBRES); }
    void pinta_eje(QPainter& p);
    void pinta_digital(QPainter& p, int k, const QRect& r);
    void pinta_analogica(QPainter& p, int k, const QRect& r);
    void pinta_decodificada(QPainter& p, int k, const QRect& r);
    void pinta_paquetes(QPainter& p, int k, const QRect& r);
    double pega(int k, double t) const;

    const HistoriaOndas* h_ = nullptr;
    const QVector<Decodificacion>* dec_ = nullptr;
    double t0_ = 0, ancho_ = 1e9;          // 1 ms
    bool   seguir_ = true;
    double ca_ = -1, cb_ = -1;
    int    elegida_ = 0;
    double td_ = -1, nivel_ = 0, tc_ = -1;
    int    nivel_sonda_ = -1;
    bool   arrastra_ = false;
    Qt::MouseButton pulsado_ = Qt::NoButton;
    Qt::KeyboardModifiers mods_;
    int    x_arrastre_ = 0, y_pulsado_ = 0;
    double t0_arrastre_ = 0;
};

} // namespace mcusim

#endif // MCU_SIM_GUI_VISOR_ONDAS_H
