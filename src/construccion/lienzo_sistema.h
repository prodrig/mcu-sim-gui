// =============================================================================
// lienzo_sistema.h — El lienzo de un sistema (G12 de doc/analisis_build.md)
//
// Como el de una placa (lienzo.h), pero con tarjetas: cada placa, su dibujo
// -el SVG que viaja con ella, o uno genérico con sus conectores- en su sitio,
// girado y escalado como lo dibuja mcu-sim-gui, con un cuadradito en cada pin
// de conector. Lo que se hace:
//   - arrastrar una tarjeta de la biblioteca: se coloca, con un id;
//   - mover, girar 90°, borrar (con sus hilos y acoples);
//   - Ctrl+clic en pines: `une` los une con hilos, en estrella desde el
//     primero, en curva o en tramos (con su <ruta>); `acopla` enchufa los
//     conectores de los pines elegidos, uno de cada (dos, o una pila);
//   - ocultar una línea (el <build>), curva <-> tramos, arrastrar un tramo y
//     añadirle un codo con doble clic.
// Como en el de una placa, el sistema manda: se dibuja entero cada vez, y
// cada cambio sale por `cambiado` para la pila de deshacer.
// =============================================================================
#pragma once

#include <QGraphicsView>
#include <QHash>
#include <QMap>

#include "sistema.h"

namespace mcusim::build {

struct Entrada;
class Biblioteca;
class ItemTarjeta;
class ItemPinSis;
class ItemLineaSis;

class LienzoSistema : public QGraphicsView {
    Q_OBJECT
public:
    explicit LienzoSistema(const Biblioteca* b, QWidget* padre = nullptr);
    ~LienzoSistema() override;

    const Sistema& sistema() const { return s_; }
    void pon_sistema(const Sistema& s);
    // La tarjeta de una placa (se lee una vez)
    const Tarjeta& tarjeta(const PlacaSis& p) const;
    void olvida_tarjetas() { tarjetas_.clear(); }

    QStringList placas_elegidas() const;
    QStringList lineas_elegidas() const;
    QString linea_elegida() const;             // la única, o vacío
    void elige_placa(const QString& id);
    void elige_linea(const QString& linea);
    const QStringList& pines_elegidos() const { return pines_; }
    void elige_pin(const QString& ref);
    void olvida_pines();

    QString coloca(const Entrada& e, const QPointF& esquina, QString id = QString());
    bool une(bool tramos);
    bool acopla(bool espejo = false);
    bool gira(int grados = 90);
    bool borra();
    bool alterna_trazado();
    bool alterna_visible();
    void mostrar_ocultas(bool si);
    void ajusta_vista();
    void pon_zoom(double px_por_mm);
    double zoom() const;
    void cambia(const Sistema& s, const QString& que) { emit cambiado(s, que); }

    // Usadas por los elementos
    void placa_movida(ItemTarjeta* t);
    void suelta_placas();
    int orden_de(const QString& ref) const { return pines_.indexOf(ref); }
    // El punto de un extremo de una línea ("S/P1.PWM"), y hacia dónde sale
    QPointF punto_de(const QString& ref, QPointF* dir = nullptr, QRectF* caja = nullptr) const;

signals:
    void cambiado(const mcusim::build::Sistema& s, const QString& que);
    void seleccion_cambiada();
    void mensaje(const QString& texto);

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void drawBackground(QPainter* p, const QRectF& r) override;

private:
    void reconstruye();
    void actualiza_lineas(const QString& id = QString());
    // Los pines de un conector de una placa, en el sistema: su caja
    QRectF caja_conector(const QString& ref_conector, const QStringList& solo = QStringList()) const;
public:
    // La forma de un conector del sistema ("A/J1"), si su tarjeta la tiene
    const GeomCon* forma(const QString& ref_conector) const;
    // De un acople de dos de distinto tamaño (o con primer_pin): el grande
    // y sus pines que toca el pequeño, por su nombre; o el problema
    QString ocupados(const AcopleSis& a, QString& grande, QStringList& pines) const;
private:
    ItemLineaSis* linea_en(const QPointF& s) const;
    // Coloca las placas sin sitio, en fila, como la ventana
    void coloca_sin_sitio(Sistema& s) const;

    const Biblioteca* bib_;
    QGraphicsScene* escena_;
    Sistema s_;
    mutable QMap<QString, Tarjeta> tarjetas_;   // por ruta (o id, si está dentro)
    QHash<QString, ItemTarjeta*> items_;
    QHash<QString, ItemPinSis*> pins_;
    QVector<ItemLineaSis*> lineas_;
    QStringList pines_;
    bool ocultas_ = true;
    bool reconstruyendo_ = false;
    QString tramo_linea_;
    int tramo_k_ = -1;
};

} // namespace mcusim::build
