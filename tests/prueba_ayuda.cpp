// =============================================================================
// prueba_ayuda.cpp — El menú «Ayuda» y las versiones en «Avisos» (plan §57)
//
//   A1 Las dos versiones, en texto
//   A2 El resumen de una placa y de un sistema, de su XML
//   A3 Las opciones de mcu-sim como tabla
//   A4 La ventana: al conectarse, las dos versiones en «Avisos»
//   A5 El menú sin mcu-sim: guías, compilación y «Acerca de», con su raya
//   A6 Los documentos: dentro del programa, con su índice, sus anclas, sus
//      imágenes y sus enlaces
//   A7 «Acerca de»
//   A8 Con un mcu-sim falso (no en Windows): las entradas de mcu-sim, en su
//      sitio, y cada una con lo que dice él
//   A9 Con MCU_SIM y MCU_SIM_SRC: lo mismo contra el de verdad
// =============================================================================
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTreeWidget>

#include "ayuda.h"
#include "comun.h"
#include "ventana_ayuda.h"
#include "ventana_principal.h"

using namespace mcusim;
using namespace mcusim::proto;
using namespace prueba;

namespace {

bool escribe(const QString& ruta, const QByteArray& t)
{
    QDir().mkpath(QFileInfo(ruta).path());
    QFile f(ruta);
    if (!abre_fichero(f, QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return f.write(t) == t.size();
}

const char* const SVG =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 40 20\" width=\"40mm\" height=\"20mm\">"
    "<rect x=\"1\" y=\"1\" width=\"38\" height=\"18\" fill=\"#2a6\"/></svg>\n";

const char* const PLACA =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!-- ==================================================================\n"
    "     UNA PLACA DE PRUEBA\n"
    "\n"
    "     Con un LED y dos botones:\n"
    "         ./build/mcu-sim placas/demo.xml --ms=800\n"
    "     ================================================================== -->\n"
    "<placa nombre=\"demo\" ilustracion=\"dibujo_demo.svg\">\n"
    "  <mcu tipo=\"STM32F446RE\" id=\"u0\"/>\n"
    "  <componente tipo=\"Led\" id=\"LD1\"><pin nombre=\"anodo\" nodo=\"PA5\"/></componente>\n"
    "  <componente tipo=\"Button\" id=\"B1\"><pin nombre=\"pin\" nodo=\"PC13\"/></componente>\n"
    "  <componente tipo=\"Button\" id=\"B2\"><pin nombre=\"pin\" nodo=\"PC14\"/></componente>\n"
    "  <!-- un comentario dentro no es la cabecera -->\n"
    "</placa>\n";

const char* const SISTEMA =
    "<?xml version=\"1.0\"?>\n"
    "<!-- Dos placas de prueba, unidas por un hilo -->\n"
    "<sistema nombre=\"montaje\">\n"
    "  <placa id=\"A\" fichero=\"demo.xml\"/>\n"
    "  <placa id=\"B\" fichero=\"demo\"/>\n"
    "  <hilo a=\"A/u0.PA5\" b=\"B/u0.PA6\"/>\n"
    "</sistema>\n";

const char* const ARGUMENTOS =
    "<argumentos programa=\"mcu-sim\" version=\"9.9.9-falso\">\n"
    "  <posicional nombre=\"placa\" tipo=\"fichero\" filtro=\"*.xml\" obligatorio=\"si\" ayuda=\"la placa\"/>\n"
    "  <opcion nombre=\"--ms\" forma=\"valor\" tipo=\"numero\" omision=\"100\" unidad=\"ms\" ejemplo=\"2000\" ayuda=\"tiempo simulado\"/>\n"
    "  <opcion nombre=\"--gdb-dap\" forma=\"bandera\" grupo=\"gdb\" ayuda=\"GDB por el DAP &amp; deprisa\"/>\n"
    "  <opcion nombre=\"--port\" forma=\"valor\" tipo=\"entero\" omision=\"3333\" grupo=\"gdb\" ayuda=\"puerto\"/>\n"
    "  <opcion nombre=\"--help\" forma=\"accion\" ayuda=\"ayuda\"/>\n"
    "</argumentos>\n";

// Con MCU_SIM_GUI_CAPTURAS, la ventana como se ve, para mirarla
void captura(QWidget* w, const QString& nombre)
{
    const QString d = qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS");
    if (d.isEmpty() || !w) return;
    QDir().mkpath(d);
    w->resize(1100, 720);
    QCoreApplication::processEvents();
    w->grab().save(QDir(d).filePath(nombre + QStringLiteral(".png")));
}

QStringList nombres_del_menu(QMenu* m)
{
    QStringList l;
    for (QAction* a : m->actions()) l << (a->isSeparator() ? QStringLiteral("|") : a->objectName());
    return l;
}

QStringList elementos(VentanaAyuda* v)
{
    QStringList l;
    for (int i = 0; i < v->elementos()->count(); ++i) l << v->elementos()->item(i)->text();
    return l;
}

int fila(VentanaAyuda* v, const QString& t)
{
    for (int i = 0; i < v->elementos()->count(); ++i)
        if (v->elementos()->item(i)->text() == t) return i;
    return -1;
}

QString ficha(VentanaAyuda* v)
{
    auto* b = v->findChild<QTextBrowser*>(QStringLiteral("ayuda_ficha"));
    return b ? b->toPlainText() : QString();
}

QString doc(VentanaAyuda* v)
{
    auto* b = v->findChild<QTextBrowser*>(QStringLiteral("ayuda_texto"));
    return b ? b->toPlainText() : QString();
}

// Las entradas de mcu-sim con el mcu-sim de `c`; `real` dice si es el de verdad
void prueba_con_mcu_sim(const Configuracion& c, bool real, const QString& placa_ejemplo,
                        const QString& sistema_ejemplo)
{
    VentanaPrincipal v(c);
    v.rehace_menu_ayuda();
    const QStringList m = nombres_del_menu(v.menu_ayuda());
    comprueba(m == QStringList({"ayuda_rapida", "ayuda_referencia", "ayuda_compilacion", "|",
                                "ayuda_sim_guia", "ayuda_sim_sistemas", "ayuda_sim_placas",
                                "ayuda_sim_piezas", "ayuda_sim_acerca", "|", "ayuda_acerca"}),
              "conocido mcu-sim, sus cinco entradas, entre «Compilación» y «Acerca de», con su raya: " +
                  m.join(' ').toStdString());

    VentanaAyuda* g = v.ayuda_sim_guia();
    const QString tg = g ? doc(g) : QString();
    comprueba(g && tg.contains("--gdb-dap") && tg.contains("--port") &&
                  tg.contains("Toda la ayuda: mcu-sim --help") &&
                  (real ? tg.contains("sim placa.xml --gdb-dap") : tg.contains("uso: sim placa.xml")),
              "«mcu-sim guía»: la tabla de --argumentos, y debajo --help entero");
    if (real) captura(g, "ayuda_sim_guia");
    comprueba(g && g->titulos().contains("Toda la ayuda: mcu-sim --help"), "con su índice");

    VentanaAyuda* p = v.ayuda_sim_catalogo(false);
    const int ip = p ? fila(p, placa_ejemplo) : -1;
    comprueba(p && ip >= 0 && (real ? p->elementos()->count() > 40 : p->elementos()->count() == 1),
              "«mcu-sim placas»: las de las carpetas de búsqueda y las de mcu-sim (" +
                  std::to_string(p ? p->elementos()->count() : 0) + ")");
    if (p && ip >= 0) {
        p->elige(ip);
        const QString t = ficha(p);
        comprueba(t.contains("STM32F446RE") && t.contains("Led") && p->dibujo()->valido(),
                  "elegida " + placa_ejemplo.toStdString() + ": su MCU, sus piezas y su dibujo");
        if (real) captura(p, "ayuda_placas");
        if (!real)
            comprueba(t.contains("UNA PLACA DE PRUEBA") && t.contains("2 × Button") &&
                          !t.contains("un comentario dentro"),
                      "con su comentario de cabecera, y las piezas contadas por tipo");
    }
    p->filtro()->setText(QStringLiteral("zzz-no-hay"));
    int visibles = 0;
    for (int i = 0; i < p->elementos()->count(); ++i) visibles += p->elementos()->item(i)->isHidden() ? 0 : 1;
    comprueba(visibles == 0, "el filtro las esconde");
    p->filtro()->clear();

    VentanaAyuda* s = v.ayuda_sim_catalogo(true);
    const int is = s ? fila(s, sistema_ejemplo) : -1;
    comprueba(s && is >= 0 && fila(s, placa_ejemplo) < 0,
              "«mcu-sim sistemas»: los sistemas, sin las placas (" +
                  elementos(s).join(' ').left(200).toStdString() + ")");
    if (s && is >= 0) {
        s->elige(is);
        const QString t = ficha(s);
        comprueba(t.contains("Sistema") && t.contains("Placas") && t.contains("Hilos") &&
                      t.contains("(STM32F446RE)") && !t.contains("no se encuentra"),
                  "elegido " + sistema_ejemplo.toStdString() + ": sus placas y sus hilos");
        if (real) captura(s, "ayuda_sistemas");
    }

    VentanaAyuda* z = v.ayuda_sim_piezas();
    const int il = z ? fila(z, QStringLiteral("Led")) : -1;
    comprueba(z && il >= 0 && (real ? z->elementos()->count() > 50 : z->elementos()->count() == 2),
              "«mcu-sim piezas»: las que exporta mcu-sim (" +
                  std::to_string(z ? z->elementos()->count() : 0) + ")");
    if (z && il >= 0) {
        z->elige(il);
        const QString t = ficha(z);
        comprueba((real ? t.contains("Led") && t.size() > 200 : t.contains("Led: una pieza de prueba")) &&
                      z->dibujo()->valido(),
                  "elegido Led: lo que dice «mcu-sim --help Led», y su dibujo de la biblioteca");
        if (real) captura(z, "ayuda_piezas");
    }

    QWidget* a = v.acerca_de_sim();
    auto* mb = qobject_cast<QMessageBox*>(a);
    comprueba(mb && mb->text().contains(real ? "mcu-sim " : "mcu-sim 9.9.9-falso") &&
                  mb->text().contains("github.com/prodrig/mcu-sim"),
              "«mcu-sim acerca de»: su versión, de --version, y de dónde es el código");
    if (mb) mb->close();
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    // -------------------------------------------------------------------------
    std::printf("A1 Las dos versiones\n");
    {
        const QString t = texto_versiones({{"mcu_sim", "0.9.0"}, {"pid", "1"}});
        comprueba(t.startsWith("mcu-sim-gui ") && t.endsWith(" · mcu-sim 0.9.0") &&
                      t.contains(version_gui()) && !version_gui().isEmpty(),
                  "la de la ventana y la de mcu-sim: " + t.toStdString());
        comprueba(texto_versiones({}).endsWith("mcu-sim (versión desconocida)"),
                  "un mcu-sim que no la dice, desconocida");
    }

    QTemporaryDir tmp;
    const QString base = tmp.path();

    // -------------------------------------------------------------------------
    std::printf("A2 El resumen de una placa y de un sistema\n");
    {
        escribe(base + "/sim/placas/demo.xml", PLACA);
        escribe(base + "/sim/placas/dibujo_demo.svg", SVG);
        escribe(base + "/sim/placas/montaje.xml", SISTEMA);
        const ResumenXml r = resume_xml(base + "/sim/placas/demo.xml");
        comprueba(r.raiz == "placa" && r.nombre == "demo" && r.mcus == QStringList{"u0: STM32F446RE"} &&
                      r.piezas.size() == 2 && r.piezas[0].first == "Led" && r.piezas[1].second == 2,
                  "la placa: su raíz, su nombre, su MCU y sus piezas por tipo");
        comprueba(r.comentario.startsWith("UNA PLACA DE PRUEBA") && r.comentario.contains("\n\nCon un LED") &&
                      r.comentario.contains("\n    ./build/mcu-sim placas/demo.xml --ms=800") &&
                      !r.comentario.contains("===="),
                  "su comentario de cabecera, sin las rayas ni la sangría común, y con su «--», que "
                  "no es XML pero mcu-sim acepta: \"" +
                      r.comentario.toStdString() + "\"");
        comprueba(r.svg.endsWith("dibujo_demo.svg"), "su dibujo: el de ilustracion=");
        const QString h = html_resumen(r);
        comprueba(h.contains("<h2>demo</h2>") && h.contains("2 × Button") && h.contains("UNA PLACA"),
                  "y en HTML");
        const ResumenXml s = resume_xml(base + "/sim/placas/montaje.xml");
        comprueba(s.raiz == "sistema" &&
                      s.placas == QStringList({"A: demo.xml (STM32F446RE)", "B: demo (STM32F446RE)"}) &&
                      s.mcus == QStringList({"A/u0: STM32F446RE", "B/u0: STM32F446RE"}) && s.hilos == 1 &&
                      s.comentario == "Dos placas de prueba, unidas por un hilo" && s.svg.isEmpty(),
                  "el sistema: sus placas, buscadas como mcu-sim, con sus MCUs; sus hilos y su comentario; "
                  "sin dibujo propio");
        escribe(base + "/otro.xml", "<pieza tipo=\"x\"/>");
        comprueba(!resume_xml(base + "/otro.xml").error.isEmpty() &&
                      !resume_xml(base + "/no_esta.xml").error.isEmpty(),
                  "lo que no es placa ni sistema, o no está, lo dice");
    }

    // -------------------------------------------------------------------------
    std::printf("A3 Las opciones de mcu-sim\n");
    {
        ArgumentosCli a;
        QString e;
        comprueba(lee_argumentos(ARGUMENTOS, a, e), "se leen");
        const QString h = html_opciones(a);
        comprueba(h.contains("<code>placa</code>") && h.contains("<code>--ms</code>") &&
                      h.contains("numero ms") && h.contains("&amp; deprisa") && h.contains("<h3>gdb</h3>") &&
                      h.contains("9.9.9-falso"),
                  "una tabla por grupo, con el valor, la omisión y lo que hace, escapado");
    }

    // -------------------------------------------------------------------------
    std::printf("A4 Al conectarse, las dos versiones en «Avisos»\n");
    {
        VentanaPrincipal v(0);
        v.show();
        ModeloFalso m;
        m.conecta(v.sesion().puerto());
        m.manda(T_HOLA, "protocolo_max=1\nmcu_sim=0.9.0-prueba\nplaca=placas/discovery.xml\n"
                        "mcu=STM32F407VG\nfirmware=blinky.bin\n");
        comprueba(m.espera_leidos(1) && m.leido[0].tipo == T_VERSION, "el saludo");
        auto* avisos = v.findChild<QListWidget*>("avisos");
        comprueba(espera([&] { return avisos && avisos->count() >= 1; }) &&
                      avisos->item(0)->text() ==
                          "[info] mcu-sim-gui " + version_gui() + " · mcu-sim 0.9.0-prueba" &&
                      avisos->item(0)->data(Qt::UserRole).toString() == "versiones",
                  "la primera línea de «Avisos»: " +
                      (avisos && avisos->count() ? avisos->item(0)->text().toStdString() : std::string()));
        m.version(1);
        m.manda(T_PLACA, PLACA_XML);
        m.manda(T_CATALOGO, CATALOGO_XML);
        m.manda(T_AVISO, bytes(CabAviso{N_AVISO, 5, 0}) + "placa" + "un aviso de la placa");
        comprueba(espera([&] { return avisos->count() >= 2; }) &&
                      avisos->item(0)->data(Qt::UserRole).toString() == "versiones",
                  "los avisos de la placa van detrás");
    }

    // -------------------------------------------------------------------------
    std::printf("A5 El menú sin mcu-sim\n");
    {
        Configuracion c;
        c.ejecutable = base + "/no_hay/mcu-sim";
        VentanaPrincipal v(c);
        comprueba(v.ejecutable_mcu_sim().isEmpty(), "el ejecutable no existe");
        v.rehace_menu_ayuda();
        const QStringList m = nombres_del_menu(v.menu_ayuda());
        comprueba(m == QStringList({"ayuda_rapida", "ayuda_referencia", "ayuda_compilacion", "|",
                                    "ayuda_acerca"}),
                  "las tres guías, una raya y «Acerca de»: " + m.join(' ').toStdString());
        QStringList textos;
        for (QAction* a : v.menu_ayuda()->actions())
            if (!a->isSeparator()) textos << a->text().remove('&');
        comprueba(textos == QStringList({"Guía rápida", "Guía de referencia", "Compilación", "Acerca de"}),
                  "con sus nombres: " + textos.join(", ").toStdString());
        comprueba(v.menu_ayuda()->title().remove('&') == "Ayuda", "el menú se llama «Ayuda»");
    }

    // -------------------------------------------------------------------------
    std::printf("A6 Los documentos\n");
    {
        comprueba(QFile::exists(":/ayuda/guia_rapida.md") && QFile::exists(":/ayuda/guia_de_usuario.md") &&
                      QFile::exists(":/ayuda/compilacion.md") && QFile::exists(":/ayuda/notas_release.md") &&
                      QFile::exists(":/ayuda/img/analizador.png"),
                  "van dentro del programa, con las imágenes de la guía");
        VentanaPrincipal v(0);
        VentanaAyuda* r = v.ayuda_documento("rapida");
        comprueba(r && r->titulos().contains("Lanzar una simulación en cuatro pasos") &&
                      r->titulos().contains("Los campos de la vista simplificada") &&
                      doc(r).contains("--gdb-dap") && doc(r).contains("A mano"),
                  "la guía rápida, con su índice y las opciones de la vista simplificada");
        comprueba(v.ayuda_documento("rapida") == r && v.ventana_ayuda("rapida") == r,
                  "otra vez, la misma ventana");
        VentanaAyuda* g = v.ayuda_documento("referencia");
        comprueba(g && g->titulos().contains("Anexo A. La línea de órdenes") &&
                      g->titulos().contains("4.5 El analizador lógico") && g->titulos().size() > 20,
                  "la guía de referencia: la guía de usuario entera (" +
                      std::to_string(g ? g->titulos().size() : 0) + " títulos)");
        captura(r, "ayuda_rapida");
        auto* b = g->findChild<QTextBrowser*>("ayuda_texto");
        g->ir_al_ancla("4-durante-la-simulación");
        captura(g, "ayuda_referencia");
        comprueba(!b->document()->resource(QTextDocument::ImageResource, QUrl("img/analizador.png")).isNull() &&
                      doc(g).contains("<retardo>") && doc(g).contains("Anexo B"),
                  "con sus imágenes; y un <retardo> del texto no se traga el resto");
        comprueba(g->ir_al_ancla("anexo-a-la-línea-de-órdenes") &&
                      b->textCursor().block().text() == "Anexo A. La línea de órdenes",
                  "sus anclas, como las de GitHub, llevan a su título");
        emit b->anchorClicked(QUrl("#a2-las-opciones-de-mcu-sim-en-el-diálogo"));
        comprueba(b->textCursor().block().text() == "A.2 Las opciones de mcu-sim en el diálogo",
                  "y también al pulsar su enlace");
        emit b->anchorClicked(QUrl("../README.md"));
        comprueba(!g->pie()->isHidden() && g->pie()->text().contains("README.md") &&
                      g->titulos().contains("Anexo A. La línea de órdenes"),
                  "un enlace a algo que no viaja con la ayuda lo dice abajo, y la página sigue");
        emit b->anchorClicked(QUrl("notas_release.md"));
        comprueba(g->fuente().toString() == "qrc:/ayuda/notas_release.md" && doc(g).contains("Cómo se arranca") &&
                      g->pie()->isHidden(),
                  "uno a las notas de los paquetes, que sí viajan, las abre");
        VentanaAyuda* k = v.ayuda_documento("compilacion");
        comprueba(k && doc(k).contains("https://github.com/prodrig/mcu-sim-gui") &&
                      doc(k).contains("git clone") && k->titulos().contains("Windows: MSYS2, entorno UCRT64") &&
                      k->titulos().contains("Qué hace falta"),
                  "la compilación: de dónde se obtiene, cómo se descarga, qué hace falta y cómo");
    }

    // -------------------------------------------------------------------------
    std::printf("A7 «Acerca de»\n");
    {
        VentanaPrincipal v(0);
        auto* m = qobject_cast<QMessageBox*>(v.acerca_de());
        comprueba(m && m->isVisible() && m->text().contains("mcu-sim-gui " + version_gui()) &&
                      m->text().contains("AGPLv3"),
                  "una descripción breve y la versión, sin bloquear la ventana");
        if (m) m->close();
    }

    // -------------------------------------------------------------------------
    std::printf("A8 Con un mcu-sim falso\n");
#ifdef Q_OS_WIN
    std::printf("  (en Windows no: el falso es un guion de sh)\n");
#else
    {
        const QString exe = base + "/sim/mcu-sim";
        escribe(exe, QByteArray("#!/bin/sh\n"
                                "case \"$1\" in\n"
                                "  --argumentos) cat <<'FIN'\n") +
                         ARGUMENTOS +
                         "FIN\n"
                         "  ;;\n"
                         "  --version) echo 'mcu-sim 9.9.9-falso' ;;\n"
                         "  --help) if [ -n \"$2\" ]; then echo \"$2: una pieza de prueba\"; echo '  terminales: a, b';\n"
                         "          else echo 'uso: sim placa.xml [firmware.bin] [ms]'; fi ;;\n"
                         "  --exporta-piezas) echo '<pieza/>' > \"$2/Led.pieza.xml\"; echo '<pieza/>' > \"$2/Button.pieza.xml\" ;;\n"
                         "  *) exit 1 ;;\n"
                         "esac\n");
        QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        escribe(base + "/sim/biblioteca/piezas/Led.svg", SVG);
        Configuracion c;
        c.ejecutable = exe;
        c.directorio = base + "/sim";
        prueba_con_mcu_sim(c, false, "demo.xml", "montaje.xml");
    }
#endif

    // -------------------------------------------------------------------------
    std::printf("A9 Con el mcu-sim de verdad\n");
    {
        const QString sim = qEnvironmentVariable("MCU_SIM");
        const QString src = qEnvironmentVariable("MCU_SIM_SRC");
        if (sim.isEmpty() || src.isEmpty()) {
            std::printf("  (sin MCU_SIM y MCU_SIM_SRC: se salta)\n");
        } else {
            Configuracion c;
            c.ejecutable = sim;
            c.directorio = src;
            prueba_con_mcu_sim(c, true, "nucleo_f446re.xml", "barra8_en_nucleo.xml");
        }
    }

    return resultado();
}
