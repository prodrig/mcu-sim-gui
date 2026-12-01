// =============================================================================
// panel_sistema.h — Las propiedades de lo elegido en un sistema (G12 de
// doc/analisis_build.md)
//
//   - una placa: su id, su fichero, su giro (el de la placa o el del
//     montaje) y su escala; y el firmware de cada uno de sus MCU (<mcu ref>);
//   - una línea: un hilo o un acople (en espejo, o no), si se ve y su trazado;
//   - nada: el nombre del sistema y su lienzo.
// =============================================================================
#pragma once

#include <QWidget>

class QFormLayout;
class QLabel;

namespace mcusim::build {

class LienzoSistema;

class PanelSistema : public QWidget {
    Q_OBJECT
public:
    explicit PanelSistema(LienzoSistema* l, QWidget* padre = nullptr);
public slots:
    void actualiza();
private:
    void placa(const QString& id);
    void linea(const QString& l);
    void sistema();
    void limpia();
    LienzoSistema* l_;
    QWidget* cuerpo_;
    QFormLayout* form_;
    QLabel* titulo_;
};

} // namespace mcusim::build
