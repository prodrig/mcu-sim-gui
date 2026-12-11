// =============================================================================
// carpetas_ui.h — El diálogo de las carpetas de búsqueda, y el catálogo
//
// El mismo en mcu-sim-gui y en mcu-sim-build (carpetas_busqueda.h): arriba la
// LISTA, en el orden en que se busca, con «Añadir…», «Modificar…», «Subir»,
// «Bajar» y «Quitar» (y arrastrando); abajo, el CATÁLOGO que sale de ella:
// cada placa y cada sistema de esas carpetas, y en gris los que otro del
// mismo nombre, en una carpeta anterior, tapa.
//
// Para elegir (`elegir`): un doble clic o «Aceptar» con uno del catálogo
// elegido lo devuelve en `elegida()`.
// =============================================================================
#ifndef MCU_SIM_GUI_CARPETAS_UI_H
#define MCU_SIM_GUI_CARPETAS_UI_H

#include <QDialog>

#include "carpetas_busqueda.h"

class QListWidget;
class QTreeWidget;
class QLabel;

namespace mcusim {

class DialogoCarpetas : public QDialog {
    Q_OBJECT
public:
    // `elegir`: además de la lista, elegir una placa o un sistema del catálogo
    DialogoCarpetas(const QStringList& lista, bool elegir = false, QWidget* padre = nullptr);
    QStringList lista() const;
    void pon_lista(const QStringList& l);
    // La placa o el sistema elegido del catálogo (con `elegir`); nada si ninguno
    const EntradaCatalogo* elegida() const;
    // Para las pruebas y los botones
    void anade(const QString& carpeta);
    void modifica(int fila, const QString& carpeta);
    void mueve(int fila, int delta);
    void quita(int fila);
    QListWidget* lista_widget() const { return lista_; }
    QTreeWidget* catalogo_widget() const { return arbol_; }
    const QVector<EntradaCatalogo>& entradas() const { return entradas_; }

private:
    void rehace_catalogo();
    QListWidget* lista_ = nullptr;
    QTreeWidget* arbol_ = nullptr;
    QLabel*      estado_ = nullptr;
    bool         elegir_ = false;
    QVector<EntradaCatalogo> entradas_;
};

} // namespace mcusim

#endif
