// =============================================================================
// prueba_build.cpp — La ventana de mcu-sim-build, sin pantalla (G9 y G10 de
// doc/analisis_build.md)
//
// Una placa nueva de principio a fin, como la haría el usuario: la
// biblioteca importada de MCU_SIM_SRC, un MCU y un LED colocados, unidos
// con Ctrl+clic (de verdad, con eventos de ratón) y con las acciones,
// movidos, girados, deshacer y rehacer, el marco, ocultar, curva y tramos,
// y exportarla -validada por mcu-sim si hay MCU_SIM- y volverla a abrir. Y
// los <retardo> de una Logica, escritos en el panel de propiedades.
// =============================================================================
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsItem>
#include <QDir>
#include <QRegularExpression>
#include <QListWidget>
#include <QComboBox>
#include <QFormLayout>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QUndoStack>

#include "carpetas_busqueda.h"
#include "biblioteca.h"
#include "comun.h"
#include "exporta_placa.h"
#include "lienzo.h"
#include "lienzo_sistema.h"
#include "sistema.h"
#include "panel_biblioteca.h"
#include "ventana_build.h"

using namespace mcusim::build;
using prueba::comprueba;
using prueba::abre_fichero;

namespace {

QGraphicsItem* item_con(QGraphicsView* l, int rol, const QVariant& v)
{
    for (QGraphicsItem* it : l->scene()->items())
        if (it->data(rol) == v) return it;
    return nullptr;
}

// Un clic de verdad, con Ctrl, en el terminal `ref`
bool ctrl_clic(QGraphicsView* l, const QString& ref)
{
    QGraphicsItem* t = item_con(l, 1, ref);
    if (!t) return false;
    l->centerOn(t);
    const QPoint p = l->mapFromScene(t->sceneBoundingRect().center());
    QMouseEvent pulsa(QEvent::MouseButtonPress, p, l->viewport()->mapToGlobal(p), Qt::LeftButton,
                      Qt::LeftButton, Qt::ControlModifier);
    QApplication::sendEvent(l->viewport(), &pulsa);
    QMouseEvent suelta(QEvent::MouseButtonRelease, p, l->viewport()->mapToGlobal(p), Qt::LeftButton,
                       Qt::NoButton, Qt::ControlModifier);
    QApplication::sendEvent(l->viewport(), &suelta);
    return true;
}

const Entrada* entrada(VentanaBuild& v, Entrada::Clase c, const QString& n)
{
    return v.biblioteca()->busca(c, n);
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    const QString src = qEnvironmentVariable("MCU_SIM_SRC");
    if (src.isEmpty() || !QFileInfo(src + "/biblioteca/piezas/Led.pieza.xml").exists()) {
        std::printf("  [SALTA] sin MCU_SIM_SRC no hay biblioteca\n");
        return 77;
    }
    QTemporaryDir tmp;
    VentanaBuild v(tmp.path() + "/datos", tmp.path() + "/config.json");
    // Sin carpetas de búsqueda: las placas de los sistemas, con su ruta
    // relativa (con las de omisión -placas/ de mcu-sim- irían por su nombre;
    // eso, al final de «un sistema del repositorio»)
    v.pon_carpetas({});
    v.resize(1200, 800);
    v.show();
    Lienzo* l = v.lienzo();

    std::printf("== la biblioteca (G9)\n");
    comprueba(v.biblioteca()->carpetas().size() == 2, "sin carpetas, importa la de mcu-sim: biblioteca y placas");
    comprueba(v.panel_biblioteca()->cuantas_piezas() > 100, "más de cien piezas en la pestaña Piezas (" +
                                                                std::to_string(v.panel_biblioteca()->cuantas_piezas()) + ")");
    comprueba(v.panel_biblioteca()->cuantas_tarjetas() > 20, "y las placas en Tarjetas");
    for (int i = 0; i < 20; ++i) QApplication::processEvents();
    QListWidgetItem* primera = v.panel_biblioteca()->lista_piezas()->item(0);
    comprueba(primera && !primera->icon().isNull() && !primera->toolTip().isEmpty(),
              "con su miniatura y su resumen");

    std::printf("== colocar\n");
    const Entrada* mcu = entrada(v, Entrada::Mcu, "STM32F446RE");
    const Entrada* led = entrada(v, Entrada::Pieza, "Led");
    comprueba(l->coloca(*mcu, {40, 40}, "u0") == "u0", "el MCU, u0");
    comprueba(l->coloca(*led, {80, 30}, "LD1") == "LD1", "un LED, LD1");
    comprueba(l->coloca(*led, {80, 50}, "P1").isEmpty(), "con id P1, no: P1.1 sería PB1");
    comprueba(l->coloca(*led, {80, 50}, "LD1").isEmpty(), "ni repetido");
    comprueba(v.documento().instancias.size() == 2 && v.deshacer()->count() == 2, "dos piezas, dos pasos de deshacer");
    comprueba(prefijo_id(*v.documento().instancia("LD1")) == "LD" &&
                  prefijo_id(*v.documento().instancia("u0")) == "u",
              "los prefijos: LD y u");

    std::printf("== unir\n");
    comprueba(ctrl_clic(l, "u0.21") && ctrl_clic(l, "LD1.anodo"), "Ctrl+clic en u0.21 y en LD1.anodo");
    comprueba(l->terminales_elegidos() == QStringList({"u0.21", "LD1.anodo"}), "elegidos, en orden");
    comprueba(l->une(false) && v.documento().conexiones.size() == 1, "unidos con una curva");
    comprueba(l->terminales_elegidos().isEmpty(), "y se olvidan");
    l->elige_terminal("LD1.catodo");
    l->elige_terminal("u0.31");
    l->elige_terminal("u0.47");
    comprueba(l->une(true) && v.documento().conexiones.size() == 3, "tres terminales: dos conexiones en estrella");
    const Conexion c1 = v.documento().conexiones[1];
    comprueba(c1.a == "LD1.catodo" && c1.b == "u0.31" && c1.tramos && c1.codos.size() == 1,
              "desde el primero, en tramos y con un codo");
    comprueba(l->redes().nodo_de.value("LD1.anodo") == "PA5", "LD1.anodo va a PA5");
    comprueba(l->redes().errores.isEmpty(), "sin errores (" + l->redes().errores.join("; ").toStdString() + ")");
    QGraphicsItem* t21 = item_con(l, 1, "u0.21");
    comprueba(t21 && t21->toolTip().contains("PA5") && t21->toolTip().contains("TIM2_CH1"),
              "el terminal dice su patilla y sus funciones");

    std::printf("== deshacer\n");
    v.deshacer()->undo();
    comprueba(v.documento().conexiones.size() == 1, "deshacer: una conexión");
    v.deshacer()->redo();
    comprueba(v.documento().conexiones.size() == 3, "rehacer: tres");

    std::printf("== mover, girar, el marco\n");
    QGraphicsItem* pl = item_con(l, 0, "LD1");
    pl->setPos(90.04, 32);
    l->suelta_piezas();
    comprueba(v.documento().instancia("LD1")->pos == QPointF(90, 32), "mover: a 0,1 mm");
    l->elige_instancia("LD1");
    comprueba(l->gira() && v.documento().instancia("LD1")->giro == 90, "girar 90°");
    comprueba(l->marco_a_mano(true) && v.documento().marco.isValid(), "el marco a mano");
    v.deshacer()->undo();
    comprueba(!v.documento().marco.isValid(), "y otra vez el automático");

    std::printf("== una conexión\n");
    l->scene()->clearSelection();
    item_con(l, 2, 0)->setSelected(true);
    comprueba(l->conexion_elegida() == 0, "elegida la primera");
    comprueba(l->alterna_trazado() && v.documento().conexiones[0].tramos, "curva → tramos");
    item_con(l, 2, 0)->setSelected(true);
    comprueba(l->alterna_visible() && !v.documento().conexiones[0].visible, "oculta");
    comprueba(l->redes().nodo_de.value("LD1.anodo") == "PA5", "y une igual");

    std::printf("== exportar y reabrir\n");
    const QString ruta = tmp.path() + "/mi_placa.xml";
    if (!v.config().mcu_sim.isEmpty()) std::printf("  (validando con %s)\n", qPrintable(v.config().mcu_sim));
    comprueba(v.exporta_a(ruta), "se exporta");
    comprueba(QFileInfo::exists(ruta) && QFileInfo::exists(tmp.path() + "/mi_placa.svg"), "el XML y el SVG");
    comprueba(v.deshacer()->isClean() && v.ruta() == ruta, "sin cambios pendientes");
    if (!qEnvironmentVariableIsEmpty("PRUEBA_CAPTURA")) {     // para mirarla
        l->ajusta_vista();
        l->elige_terminal("u0.5");
        l->elige_terminal("LD1.catodo");
        for (int i = 0; i < 50; ++i) QApplication::processEvents();
        v.grab().save(qEnvironmentVariable("PRUEBA_CAPTURA"));
        l->olvida_terminales();
    }
    const Documento antes = v.documento();
    v.nuevo();
    comprueba(v.documento().instancias.isEmpty(), "nueva: vacía");
    QString e;
    comprueba(v.abre(ruta, &e), "se reabre " + e.toStdString());
    const Documento d = v.documento();
    comprueba(d.instancias.size() == 2 && d.instancia("LD1")->giro == 90 &&
                  d.instancia("LD1")->pos == QPointF(90, 32),
              "con las piezas donde estaban");
    comprueba(d.conexiones == antes.conexiones, "y las mismas conexiones");

    std::printf("== una placa del repositorio, sin <build>\n");
    comprueba(v.abre(src + "/placas/servo_sg90.xml", &e, VentanaBuild::Reconstruir),
              "servo_sg90 se reconstruye " + e.toStdString());
    comprueba(!v.deshacer()->isClean() && v.ruta().isEmpty(), "y queda por exportar");

    std::printf("== borrar\n");
    v.abre(ruta, &e);
    l->elige_instancia("LD1");
    comprueba(l->borra() && v.documento().instancias.size() == 1 && v.documento().conexiones.isEmpty(),
              "borrar LD1 se lleva sus conexiones");

    std::printf("== los <retardo> de una Logica, en las propiedades\n");
    {
        v.nuevo();
        Documento n = v.documento();
        const Catalogo* cat = l->catalogo();
        Instancia u1 = cat->nueva(*cat->biblioteca()->busca(Entrada::Pieza, "Logica"));
        u1.id = "U1";
        u1.pos = QPointF(30, 30);
        u1.atributos.insert("ref", "74HC125");
        n.instancias << u1;
        l->cambia(n, "U1");
        l->elige_instancia("U1");
        QApplication::processEvents();
        QPlainTextEdit* t = nullptr;
        for (QPlainTextEdit* x : v.findChildren<QPlainTextEdit*>())
            if (x->placeholderText().startsWith("<retardo") && x->isVisibleTo(&v)) t = x;
        QPushButton* ap = nullptr;
        for (QPushButton* x : v.findChildren<QPushButton*>())
            if (x->text() == "Aplicar" && x->isVisibleTo(&v)) ap = x;
        comprueba(t && ap && t->toPlainText().isEmpty() && !t->toolTip().isEmpty(),
                  "U1 elegida: el cuadro <retardo>, vacío, con la ayuda de la ficha");
        if (t && ap) {
            t->setPlainText("<retardo pin=\"1OE\" tpzh=\"18\"/>\n<retardo pin=\"*\" tpd=\"6\"/>");
            ap->click();
            const Instancia* i = v.documento().instancia("U1");
            comprueba(i && i->hijos.size() == 2 && i->hijos[0].atributos.value(1).second == "18",
                      "Aplicar: dos <retardo> en la instancia");
            comprueba(xml_placa(v.documento(), *cat, l->redes()).contains("    <retardo pin=\"*\" tpd=\"6\"/>\n"), "y en el XML que se exportaría");
            v.deshacer()->undo();
            comprueba(v.documento().instancia("U1")->hijos.isEmpty(), "y se deshace");
        }
        l->elige_instancia("U1");
        QApplication::processEvents();
        t = nullptr;
        ap = nullptr;
        for (QPlainTextEdit* x : v.findChildren<QPlainTextEdit*>())
            if (x->placeholderText().startsWith("<retardo") && x->isVisibleTo(&v)) t = x;
        for (QPushButton* x : v.findChildren<QPushButton*>())
            if (x->text() == "Aplicar" && x->isVisibleTo(&v)) ap = x;
        if (t && ap) {
            t->setPlainText("<retardo pin=\"1OE\"");
            ap->click();
            comprueba(v.documento().instancia("U1")->hijos.isEmpty(), "un XML roto no se aplica");
        }
    }

    std::printf("== la fresadora 3020: reconstruida, con su dibujo y lo que no son patillas\n");
    {
        QString e;
        comprueba(v.abre(src + "/placas/fresadora_3020.xml", &e, VentanaBuild::Reconstruir),
                  "se reconstruye " + e.toStdString());
        const Documento& d = v.documento();
        comprueba(QFileInfo(d.dibujo) == QFileInfo(src + "/placas/fresadora_3020.svg"),
                  "con su dibujo propio, el de al lado");
        comprueba(d.transmisiones.size() == 3 && !d.ilustracion.isEmpty() && !d.vista3d.isEmpty() &&
                      d.cabecera_propia,
                  "sus cadenas, su <ilustracion>, su <vista3d> y su cabecera");
        l->elige_instancia("FX");
        QApplication::processEvents();
        QComboBox* cb = nullptr;
        for (QComboBox* x : v.findChildren<QComboBox*>())
            if (x->isVisibleTo(&v) && x->findData("CX") >= 0) cb = x;
        QStringList ofrece;
        for (int k = 0; cb && k < cb->count(); ++k) ofrece << cb->itemData(k).toString();
        comprueba(cb && ofrece == QStringList({"", "CX", "CY", "CZ"}) && cb->currentData().toString() == "CX",
                  "FX: su carro, CX, y solo los Carro a elegir (" + ofrece.join(",").toStdString() + ")");
        if (cb) {
            cb->setCurrentIndex(cb->findData("CY"));
            emit cb->activated(cb->currentIndex());
            comprueba(v.documento().instancia("FX")->ref("carro") == "CY", "a CY");
            v.deshacer()->undo();
            comprueba(v.documento().instancia("FX")->ref("carro") == "CX", "y se deshace");
        }
        l->scene()->clearSelection();
        QApplication::processEvents();
        QPlainTextEdit* tt = nullptr;
        QPushButton* ap = nullptr;
        for (QPlainTextEdit* x : v.findChildren<QPlainTextEdit*>())
            if (x->isVisibleTo(&v) && x->toPlainText().contains("<transmision id=\"TX\"")) tt = x;
        comprueba(tt != nullptr, "la placa: sus <transmision> en el panel");
        if (tt) {
            // El «Aplicar» de ese cuadro: el botón de la fila de debajo
            QFormLayout* fl = qobject_cast<QFormLayout*>(tt->parentWidget()->layout());
            int fila = -1;
            QFormLayout::ItemRole rol;
            if (fl) fl->getWidgetPosition(tt, &fila, &rol);
            if (fl && fila >= 0) ap = qobject_cast<QPushButton*>(fl->itemAt(fila + 1, QFormLayout::LabelRole)->widget());
            tt->setPlainText(tt->toPlainText() + "\n<transmision id=\"TQ\" cadena=\"NOESTA\"/>");
            if (ap) ap->click();
            comprueba(ap && v.documento().transmisiones.size() == 3, "una cadena con una pieza que no está no se aplica");
            tt->setPlainText("<transmision id=\"TX\" cadena=\"MOTX AX HX CX\"/>");
            if (ap) ap->click();
            comprueba(v.documento().transmisiones.size() == 1, "y quitar dos, sí");
            v.deshacer()->undo();
        }
        const QString ruta_f = tmp.path() + "/fresadora_editada.xml";
        comprueba(v.exporta_a(ruta_f, false), "se exporta");
        QFile f(ruta_f);
        abre_fichero(f, QIODevice::ReadOnly);
        const QString x = QString::fromUtf8(f.readAll());
        comprueba(!QFileInfo::exists(tmp.path() + "/fresadora_editada.svg") &&
                      // Relativa con las carpetas como están en el disco (en macOS,
                      // el temporal está bajo /var, que es /private/var)
                      x.contains("ilustracion=\"" + mcusim::ruta_relativa(tmp.path(), src + "/placas/fresadora_3020.svg") + "\""),
                  "sin escribir su SVG: la placa nombra el dibujo de siempre");
        comprueba(x.count("<transmision ") == 3 && x.count("<ref ") == 13 && x.contains("<vista3d"),
                  "con sus cadenas, sus 13 <ref> y su vista 3D");
        comprueba(v.abre(ruta_f, &e) && v.documento().transmisiones.size() == 3, "y se reabre como suya " + e.toStdString());
    }

    std::printf("== un sistema nuevo (G12)\n");
    v.nuevo_sistema();
    LienzoSistema* ls = v.lienzo_sistema();
    comprueba(v.modo() == VentanaBuild::EnSistema && v.sistema().placas.isEmpty(), "vacío, en el lienzo de sistemas");
    const Entrada* nucleo = entrada(v, Entrada::Tarjeta, "nucleo_f446re");
    const Entrada* servo = entrada(v, Entrada::Tarjeta, "servo_sg90");
    const Entrada* shield = entrada(v, Entrada::Tarjeta, "shield_leds");
    comprueba(nucleo && servo && shield, "las tarjetas, en la biblioteca");
    comprueba(ls->coloca(*nucleo, {0, 0}, "N") == "N" && ls->coloca(*servo, {140, 0}, "S") == "S" &&
                  ls->coloca(*shield, {0, 120}, "H") == "H",
              "la Nucleo, el servo y el shield, colocados");
    comprueba(ls->coloca(*led, {0, 0}, "L").isEmpty(), "un LED no: en un sistema van placas");
    comprueba(ls->coloca(*servo, {0, 0}, "A/B").isEmpty() && ls->coloca(*servo, {0, 0}, "N").isEmpty(),
              "ni un id con «/», ni uno repetido");
    comprueba(item_con(ls, 1, "N/CN9.6") && item_con(ls, 1, "S/P1.PWM"), "con sus pines, del dibujo");
    comprueba(ctrl_clic(ls, "S/P1.PWM") && ctrl_clic(ls, "N/CN9.6") && ls->pines_elegidos().size() == 2,
              "Ctrl+clic en S/P1.PWM y N/CN9.6");
    comprueba(ls->une(false) && v.sistema().hilos.size() == 1 && v.sistema().hilos[0].a == "S/P1.PWM",
              "unidos: un hilo");
    ls->elige_pin("S/P1.VCC");
    ls->elige_pin("N/CN6.5");
    comprueba(ls->une(true) && v.sistema().ruta("hilo S/P1.VCC N/CN6.5"), "en tramos: el hilo y su <ruta>");
    ls->elige_pin("S/P1.GND");
    ls->elige_pin("N/CN6.7");
    ls->une(false);
    ls->elige_pin("H/J5.1");
    ls->elige_pin("N/CN5.1");
    comprueba(ls->acopla() && v.sistema().acoples.size() == 1 &&
                  v.sistema().acoples[0].conectores == QStringList({"H/J5", "N/CN5"}),
              "acoplar: un pin de cada conector, y los conectores enteros");
    ls->elige_pin("H/J6.1");
    ls->elige_pin("N/CN6.1");
    ls->acopla();
    ls->elige_pin("H/J8.1");
    ls->elige_pin("N/CN8.1");
    ls->acopla();
    ls->elige_pin("H/J9.1");
    ls->elige_pin("N/CN9.1");
    ls->acopla();
    comprueba(v.sistema().acoples.size() == 4, "los cuatro del shield");
    ls->elige_pin("N/CN9.2");
    ls->elige_pin("H/J9.2");
    comprueba(!ls->acopla(), "un conector va en un acople solo");
    ls->olvida_pines();
    ls->elige_pin("N/CN7.1");
    ls->elige_pin("H/J6.1");
    comprueba(!ls->acopla() && v.sistema().acoples.size() == 4,
              "ni dos con perfiles distintos (B14): st_morpho.cn7 con arduino_uno_r3.alimentacion");
    ls->olvida_pines();
    {
        // Dos de distinto tamano: un 74HC00 (DIP14) en un zocalo de 20. Los
        // pines elegidos dicen donde: el 1 del chip sobre el 4 del zocalo
        const Entrada* zocalo = entrada(v, Entrada::Tarjeta, "zocalo_dip20");
        const Entrada* chip = entrada(v, Entrada::Tarjeta, "74hc00");
        comprueba(zocalo && chip && ls->coloca(*zocalo, {300, 0}, "Z") == "Z" &&
                      ls->coloca(*chip, {300, 120}, "U") == "U",
                  "el zocalo de 20 y el 74HC00, colocados");
        ls->elige_pin("U/J1.1");
        ls->elige_pin("Z/ZIF.5");
        comprueba(!ls->acopla() && v.sistema().acoples.size() == 4,
                  "con su 1 en el 5 del zocalo, el DIP14 se sale: no se acopla");
        ls->olvida_pines();
        ls->elige_pin("U/J1.14");
        ls->elige_pin("Z/ZIF.17");
        comprueba(ls->acopla() && v.sistema().acoples.size() == 5 &&
                      v.sistema().acoples[4].primer_pin == "4",
                  "su 14 sobre el 17 del zocalo: primer_pin=\"4\", calculado de los pines elegidos");
        QString grande;
        QStringList toca;
        comprueba(ls->ocupados(v.sistema().acoples[4], grande, toca).isEmpty() && grande == "Z/ZIF" &&
                      toca == QStringList({"4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17"}),
                  "y toca del 4 al 10 y del 11 al 17 del zocalo (en U)");
        Sistema n = v.sistema();
        n.acoples[4].primer_pin = "5";
        comprueba(!ls->ocupados(n.acoples[4], grande, toca).isEmpty(), "con primer_pin=5 se saldria, y lo dice");
        v.deshacer()->undo();
        v.deshacer()->undo();
        v.deshacer()->undo();
        comprueba(v.sistema().acoples.size() == 4 && !v.sistema().placa("Z") && !v.sistema().placa("U"),
                  "deshecho: el sistema de antes");
    }
    ls->elige_placa("S");
    comprueba(ls->gira() && v.sistema().placa("S")->giro == 90, "girar el servo");
    v.deshacer()->undo();
    comprueba(!v.sistema().placa("S")->giro, "deshacer");
    ls->elige_linea("hilo S/P1.GND N/CN6.7");
    comprueba(ls->alterna_visible() && v.sistema().ocultas.contains("hilo S/P1.GND N/CN6.7"), "ocultar un hilo");
    QGraphicsItem* ts = item_con(ls, 0, "S");
    ts->setPos(5, 2);
    ls->suelta_placas();
    comprueba(v.sistema().placa("S")->pos == QPointF(145, 2), "mover el servo");
    const QString sdir = tmp.path() + "/sistemas";
    QDir().mkpath(sdir);
    const QString rs = sdir + "/servo_y_shield.xml";
    comprueba(v.exporta_a(rs), "se guarda" + std::string(v.config().mcu_sim.isEmpty() ? "" : ", validado"));
    QFile fs(rs);
    abre_fichero(fs, QIODevice::ReadOnly);
    const QString ts_ = QString::fromUtf8(fs.readAll());
    fs.close();
    comprueba(ts_.contains("fichero=\"" + mcusim::ruta_relativa(sdir, src + "/placas/servo_sg90.xml") + "\"") &&
                  ts_.count("<hilo ") == 3 && ts_.count("<acopla ") == 4 && ts_.contains("<ruta ") &&
                  ts_.contains("visible=\"no\""),
              "con sus ficheros relativos, 3 hilos, 4 acoples, la ruta y la línea oculta");
    comprueba(v.abre(rs, &e) && v.modo() == VentanaBuild::EnSistema && v.sistema().placas.size() == 3,
              "y se reabre " + e.toStdString());
    comprueba(v.exporta_a(rs), "guardado otra vez sin cambios");
    abre_fichero(fs, QIODevice::ReadOnly);
    comprueba(QString::fromUtf8(fs.readAll()) == ts_, "los mismos bytes");
    fs.close();

    std::printf("== un sistema del repositorio\n");
    comprueba(v.abre(src + "/placas/nucleo_f446re_servo.xml", &e) && v.sistema().placas.size() == 4 &&
                  item_con(ls, 0, "T") && item_con(ls, 1, "T/P1.SCK"),
              "nucleo_f446re_servo: sus cuatro tarjetas, con sus pines " + e.toStdString());
    if (!qEnvironmentVariableIsEmpty("PRUEBA_CAPTURA")) {
        ls->ajusta_vista();
        ls->elige_linea("hilo T/P1.SCK N/CN5.6");
        for (int i = 0; i < 50; ++i) QApplication::processEvents();
        v.grab().save(qEnvironmentVariable("PRUEBA_CAPTURA").replace(".png", "_sistema.png"));
    }
    ls->elige_placa("K");
    ls->gira();
    const QString otra = sdir + "/copia.xml";
    comprueba(v.exporta_a(otra), "girado K, se guarda en otra carpeta");
    fs.setFileName(otra);
    abre_fichero(fs, QIODevice::ReadOnly);
    const QString co = QString::fromUtf8(fs.readAll());
    comprueba(co.contains("UNA NUCLEO-F446RE CON UN SERVO") && co.contains("<!-- D2,  PA10 -->") &&
                  co.contains("giro=\"90\"") &&
                  co.contains("fichero=\"" + mcusim::ruta_relativa(sdir, src + "/placas/ky040.xml") + "\""),
              "con sus comentarios, el giro y los ficheros relativos a la carpeta nueva");
    // Con placas/ de mcu-sim en las carpetas de búsqueda: por su nombre, sin
    // ruta; mcu-sim lo valida con --buscar, y se reabre igual
    v.pon_carpetas({src + "/placas"});
    comprueba(v.abre(src + "/placas/nucleo_f446re_servo.xml", &e), "otra vez nucleo_f446re_servo");
    const QString por_nombre = sdir + "/catalogo/por_nombre.xml";
    QDir().mkpath(sdir + "/catalogo");
    comprueba(v.exporta_a(por_nombre), "con placas/ en las carpetas de busqueda, se guarda" +
                                           std::string(v.config().mcu_sim.isEmpty() ? "" : ", validado"));
    fs.setFileName(por_nombre);
    abre_fichero(fs, QIODevice::ReadOnly);
    const QString pn = QString::fromUtf8(fs.readAll());
    fs.close();
    comprueba(pn.contains("fichero=\"ky040.xml\"") && pn.contains("fichero=\"nucleo_f446re.xml\"") &&
                  !pn.contains(QRegularExpression("fichero=\"[^\"]*/")),
              "con las placas por su nombre, sin ruta");
    comprueba(v.abre(por_nombre, &e) && v.sistema().placas.size() == 4 &&
                  v.sistema().placa("K")->ruta == QDir::cleanPath(src + "/placas/ky040.xml"),
              "y se reabre, cada una de placas/ " + e.toStdString());
    v.pon_carpetas({});

    std::printf("== una placa sin <build>, como sistema\n");
    comprueba(v.abre(src + "/placas/servo_sg90.xml", &e, VentanaBuild::ComoSistema) &&
                  v.modo() == VentanaBuild::EnSistema && v.sistema().placas.size() == 1,
              "servo_sg90: un sistema de una tarjeta");

    std::printf("== primer_pin: se lee y se escribe en su sitio\n");
    {
        const QString t = "<sistema nombre=\"z\">\n"
                          "  <placa id=\"Z\" fichero=\"zocalo_dip20.xml\"/>\n"
                          "  <placa id=\"U\" fichero=\"logica/74hc00.xml\"/>\n"
                          "  <!-- el chip, en el zocalo -->\n"
                          "  <acopla a=\"Z/ZIF\" b=\"U/J1\" primer_pin=\"1\"/>\n"
                          "</sistema>\n";
        QString err;
        Sistema z = lee_sistema(t, src + "/placas", &err);
        comprueba(err.isEmpty() && z.acoples.size() == 1 && z.acoples[0].primer_pin == "1" &&
                      texto_sistema(z, src + "/placas") == t,
                  "leido, con primer_pin=\"1\", y escrito sin cambios: los mismos bytes");
        z.acoples[0].primer_pin = "4";
        const QString t4 = texto_sistema(z, src + "/placas");
        comprueba(t4.contains("<acopla a=\"Z/ZIF\" b=\"U/J1\" primer_pin=\"4\"/>") &&
                      t4.contains("<!-- el chip, en el zocalo -->"),
                  "con otro primer_pin, cambia solo ese atributo");
        z.acoples[0].primer_pin.clear();
        comprueba(texto_sistema(z, src + "/placas").contains("<acopla a=\"Z/ZIF\" b=\"U/J1\"/>"),
                  "y sin el, el atributo se va");
    }

    std::printf("== giro=\"180\": una placa vista desde abajo\n");
    {
        const QString t = "<sistema nombre=\"g\">\n"
                          "  <placa id=\"Z\" fichero=\"zocalo_dip20.xml\"/>\n"
                          "  <placa id=\"U\" fichero=\"logica/74hc00.xml\"/>\n"
                          "  <acopla a=\"Z/ZIF\" b=\"U/J1\" primer_pin=\"20\" giro=\"180\"/>\n"
                          "</sistema>\n";
        QString err;
        Sistema z = lee_sistema(t, src + "/placas", &err);
        comprueba(err.isEmpty() && z.acoples.size() == 1 && z.acoples[0].giro &&
                      texto_sistema(z, src + "/placas") == t,
                  "leido, con giro=\"180\", y escrito sin cambios");
        z.acoples[0].giro = false;
        comprueba(texto_sistema(z, src + "/placas").contains("<acopla a=\"Z/ZIF\" b=\"U/J1\" primer_pin=\"20\"/>"),
                  "sin girar, el atributo se va");
        comprueba(placas_del_acople(z.acoples[0]) == qMakePair(QString("U"), QString("Z")) &&
                      giro_entre(z, "Z", "U") == 0 && giro_entre(z, "Z", "X") == -1,
                  "las placas del acople (en orden) y el giro entre ellas");
        // La cuenta, girada: un DIP14 girado en el zocalo de 20, con su 1 en el
        // 14 (girado, su 1 queda arriba a la derecha)
        GeomCon g, p;
        g.filas = 2; g.columnas = 10; g.numeracion = "dip";
        p.filas = 2; p.columnas = 7; p.numeracion = "dip";
        for (int k = 1; k <= 20; ++k) g.nombres << QString::number(k);
        for (int k = 1; k <= 14; ++k) p.nombres << QString::number(k);
        QVector<int> m;
        comprueba(g.gira(1) == 11 && p.gira(1) == 8 &&
                      coloca_acople(g, p, false, "14", m, true).isEmpty() && m.value(0) == 14 && m.value(7) == 1 &&
                      m.value(13) == 7,
                  "girado: el 1 del DIP14 en el 14 del zocalo, su 8 en el 1 y su 14 en el 7");
        comprueba(!coloca_acople(g, p, false, "1", m, true).isEmpty(), "y girado con el 1 en el 1, se sale");
        // Dos acoples entre las mismas placas, con distinto giro: se dice
        Sistema d;
        AcopleSis a1, a2, a3;
        a1.conectores = QStringList{"A/J1", "B/J1"};
        a1.giro = true;
        a2.conectores = QStringList{"B/J2", "A/J2"};
        a3.conectores = QStringList{"A/J3", "C/J1"};
        d.acoples = {a1, a2, a3};
        comprueba(giro_incoherente(d).contains("entre A y B"), "uno girado y otro no entre A y B: incoherente");
        d.acoples[1].giro = true;
        comprueba(giro_incoherente(d).isEmpty(), "los dos girados (y A-C sin girar): bien");
        AcopleSis pila;
        pila.conectores = QStringList{"A/J4", "B/J4", "D/J1"};
        pila.pila = true;
        d.acoples.push_back(pila);
        comprueba(!giro_incoherente(d).isEmpty(), "una pila (sin girar) entre A y B, que van girados: incoherente");
    }
    return prueba::resultado();
}
