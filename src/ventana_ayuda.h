// =============================================================================
// ventana_ayuda.h — La ventana del menú «Ayuda» (plan §57)
//
// Una ventana aparte, que no bloquea la principal, con dos formas:
//
//   DOCUMENTO   un texto -Markdown de los recursos del programa, o HTML- con
//               su índice a la izquierda, hecho con sus títulos. Un enlace a
//               la web se abre en el navegador; uno a otro documento de la
//               ayuda, aquí; uno a algo que no viaja con el programa lo dice
//               abajo, sin dejar la página en blanco.
//   LISTA       a la izquierda, una lista con un filtro; a la derecha, lo que
//               se cuenta del elegido y, debajo, su dibujo SVG si lo tiene.
//               Lo de cada elemento se pide al elegirlo (`Detalle`), así que
//               una lista de doscientas piezas no ejecuta doscientas veces
//               mcu-sim al abrirse.
//
// La ventana principal guarda una por entrada del menú y la reutiliza.
// =============================================================================
#ifndef MCU_SIM_GUI_VENTANA_AYUDA_H
#define MCU_SIM_GUI_VENTANA_AYUDA_H

#include <QHash>
#include <QSvgRenderer>
#include <QUrl>
#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QTreeWidget;

namespace mcusim {

// Un SVG a escala, sin deformarlo, centrado
class VistaSvg : public QWidget {
    Q_OBJECT
public:
    explicit VistaSvg(QWidget* padre = nullptr);
    bool carga(const QString& fichero);     // false (y vacío) si no sirve
    void vacia();
    bool valido() const { return svg_.isValid(); }
    QSize sizeHint() const override { return {320, 240}; }

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    QSvgRenderer svg_;
};

class VentanaAyuda : public QWidget {
    Q_OBJECT
public:
    explicit VentanaAyuda(const QString& titulo, QWidget* padre = nullptr);

    // Un documento Markdown de los recursos (qrc:/ayuda/...), o de un fichero
    bool documento(const QUrl& fuente);
    // Un documento ya hecho, en HTML
    void html(const QString& h);

    // Una lista. `detalle(i, html, svg)` da lo que se enseña del elemento i:
    // el HTML y la ruta de su dibujo (vacía si no tiene)
    using Detalle = std::function<void(int, QString&, QString&)>;
    void lista(const QStringList& nombres, const QStringList& pistas, Detalle detalle,
               const QString& cabecera = QString());

    // Para las pruebas
    QTextBrowser* texto() const;
    QTreeWidget*  indice() const { return indice_; }
    QListWidget*  elementos() const { return lista_; }
    QLineEdit*    filtro() const { return filtro_; }
    VistaSvg*     dibujo() const { return dibujo_; }
    QLabel*       pie() const { return pie_; }
    QUrl          fuente() const { return fuente_; }
    // El índice -los títulos del documento, en orden- como texto
    QStringList titulos() const;
    void elige(int i);

private:
    void rehace_indice();
    void ir_a(int posicion);
    // El ancla de un título como la escribe GitHub: «Anexo A. La línea de
    // órdenes» -> «anexo-a-la-línea-de-órdenes»
    static QString ancla(const QString& titulo);
public:
    bool ir_al_ancla(const QString& a);     // false si no hay un título así
private:
    void sigue_enlace(const QUrl& u);
    void filtra(const QString& t);

    QStackedWidget* pila_   = nullptr;
    // Documento
    QTreeWidget*  indice_   = nullptr;
    QTextBrowser* doc_      = nullptr;
    QHash<QString, int> anclas_;           // las de sus títulos, a su posición
    QUrl          fuente_;                 // el documento que se enseña
    // Lista
    QLabel*       cabecera_ = nullptr;
    QLineEdit*    filtro_   = nullptr;
    QListWidget*  lista_    = nullptr;
    QTextBrowser* ficha_    = nullptr;
    VistaSvg*     dibujo_   = nullptr;
    QSplitter*    derecha_  = nullptr;
    Detalle       detalle_;
    QLabel*       pie_      = nullptr;
};

} // namespace mcusim

#endif
