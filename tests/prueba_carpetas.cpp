// =============================================================================
// prueba_carpetas.cpp — Las carpetas de búsqueda de placas y sistemas
//
// carpetas_busqueda.h: un catálogo propio de placas y sistemas que nombra los
// de mcu-sim (u otros) por su NOMBRE, sin ruta en el XML.
//
//   K1  busca_placa: junto al sistema primero, luego cada carpeta en su
//       orden; con dos del mismo nombre, el de la primera; sin .xml; una
//       ruta absoluta; dónde se buscó cuando no está;
//   K2  el catálogo: las placas y los sistemas de cada carpeta, con su
//       nombre=, los que tapa otro de una carpeta anterior, y lo que no es
//       placa ni sistema, fuera;
//   K3  nombre_si_se_encuentra: el nombre solo si por él se llega al mismo
//       fichero;
//   K4  el diálogo: añadir, modificar, subir, bajar, quitar; el catálogo, al
//       día; elegir;
//   K5  la configuración de mcu-sim-gui (busqueda.carpetas) y la de
//       mcu-sim-build (carpetas_busqueda), con su omisión: placas/ de mcu-sim;
//   K6  mcu-sim-build: un sistema que nombra sus placas sin ruta se lee, y
//       al escribirlo, una placa que se encuentra por su nombre va así;
//   K7  el diálogo de lanzamiento: la placa del catálogo, por su nombre, y
//       las carpetas en la orden;
//   K8  con MCU_SIM y MCU_SIM_SRC: mcu-sim busca igual -un sistema propio con
//       las placas de mcu-sim por su nombre se valida; con otra del mismo
//       nombre delante, vale esa-; y la validación de mcu-sim-build.
// =============================================================================
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QTemporaryDir>
#include <QTreeWidget>

#include "carpetas_busqueda.h"
#include "carpetas_ui.h"
#include "comun.h"
#include "configuracion.h"
#include "construccion/sistema.h"
#include "construccion/valida.h"
#include "construccion/ventana_build.h"
#include "dialogo_lanzamiento.h"

using namespace mcusim;
using namespace prueba;

namespace {
void escribe(const QString& ruta, const QString& t)
{
    QDir().mkpath(QFileInfo(ruta).path());
    QFile f(ruta);
    abre_fichero(f, QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(t.toUtf8());
}
QString placa(const QString& nombre)
{
    return QStringLiteral("<?xml version=\"1.0\"?>\n<!-- una cabecera\n  <placa nombre=\"no\"> dentro del comentario -->\n"
                          "<placa nombre=\"%1\">\n</placa>\n").arg(nombre);
}
QString lee(const QString& r)
{
    QFile f(r);
    abre_fichero(f, QIODevice::ReadOnly);
    return QString::fromUtf8(f.readAll());
}
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString A = tmp.path() + "/a", B = tmp.path() + "/b", S = tmp.path() + "/sis";
    escribe(A + "/x.xml", placa("x de a"));
    escribe(B + "/x.xml", placa("x de b"));
    escribe(B + "/y.xml", placa("y de b"));
    escribe(B + "/z.xml", "<sistema nombre=\"z\">\n</sistema>\n");
    escribe(B + "/pieza.xml", "<pieza tipo=\"Led\"/>\n");
    escribe(B + "/roto.xml", "no es xml");
    escribe(S + "/propia.xml", placa("propia"));

    // -------------------------------------------------------------------------
    std::printf("K1 busca_placa\n");
    {
        comprueba(busca_placa("x.xml", S, {A, B}) == A + "/x.xml" && busca_placa("x.xml", S, {B, A}) == B + "/x.xml",
                  "dos x.xml: vale el de la primera carpeta de la lista, en un orden y en el otro");
        comprueba(busca_placa("y", S, {A, B}) == B + "/y.xml", "sin .xml, con el: y -> b/y.xml");
        escribe(S + "/x.xml", placa("x junto al sistema"));
        comprueba(busca_placa("x.xml", S, {A, B}) == S + "/x.xml", "junto al sistema, antes que la lista");
        QFile::remove(S + "/x.xml");
        QStringList donde;
        comprueba(busca_placa("w.xml", S, {A, B}, &donde).isEmpty() && donde == QStringList({S + "/", A + "/", B + "/"}),
                  "una que no esta: vacio, y se dice donde se busco");
        comprueba(busca_placa(B + "/y.xml", S, {A}) == B + "/y.xml" && busca_placa("b/y.xml", tmp.path(), {}) == B + "/y.xml",
                  "una ruta absoluta va tal cual; una relativa con carpeta, tambien desde la lista");
        comprueba(argumentos_buscar({A, "", B}) == QStringList({"--buscar", A, "--buscar", B}),
                  "para mcu-sim: --buscar por cada una, en orden, sin las vacias");
    }

    // -------------------------------------------------------------------------
    std::printf("K2 El catalogo\n");
    {
        QString n;
        comprueba(raiz_xml(A + "/x.xml", &n) == "placa" && n == "x de a" && raiz_xml(B + "/z.xml") == "sistema" &&
                      raiz_xml(B + "/roto.xml").isEmpty(),
                  "la raiz y su nombre=, saltando la cabecera y lo que hay dentro del comentario");
        const QVector<EntradaCatalogo> c = catalogo({A, B, tmp.path() + "/no_existe"});
        QStringList l;
        for (const EntradaCatalogo& e : c) l << e.fichero + (e.sistema ? "(s)" : "") + (e.tapada_por.isEmpty() ? "" : "*");
        comprueba(l == QStringList({"x.xml", "x.xml*", "y.xml", "z.xml(s)"}) && c[1].tapada_por == A + "/x.xml",
                  "x de a, x de b tapada por la de a, y, y el sistema z; ni la pieza ni lo roto: " +
                      l.join(" ").toStdString());
    }

    // -------------------------------------------------------------------------
    std::printf("K3 nombre_si_se_encuentra\n");
    comprueba(nombre_si_se_encuentra(A + "/x.xml", S, {A, B}) == "x.xml" &&
                  nombre_si_se_encuentra(B + "/x.xml", S, {A, B}).isEmpty() &&
                  nombre_si_se_encuentra(B + "/y.xml", S, {A}).isEmpty() &&
                  nombre_si_se_encuentra(S + "/propia.xml", S, {}) == "propia.xml",
              "solo el nombre si por el se llega a ese mismo fichero: la tapada y la de una carpeta que no "
              "esta en la lista, no; la de junto al sistema, si");

    // -------------------------------------------------------------------------
    std::printf("K4 El dialogo\n");
    {
        DialogoCarpetas d({A});
        d.anade(B);
        d.anade(B);
        comprueba(d.lista() == QStringList({A, B}) && d.entradas().size() == 4,
                  "añadir b (dos veces: una); el catalogo, con lo de las dos");
        d.mueve(1, -1);
        comprueba(d.lista() == QStringList({B, A}) && d.entradas()[0].ruta == B + "/x.xml" &&
                      d.entradas()[3].tapada_por == B + "/x.xml",
                  "subir b: ahora la x de b tapa la de a");
        d.mueve(0, -1);
        comprueba(d.lista() == QStringList({B, A}), "subir la primera: nada");
        d.modifica(1, S);
        comprueba(d.lista() == QStringList({B, S}) && d.entradas().size() == 4, "modificar a -> sis");
        d.quita(0);
        comprueba(d.lista() == QStringList({S}) && d.entradas().size() == 1 && d.entradas()[0].fichero == "propia.xml",
                  "quitar b");
        DialogoCarpetas e({A, B}, true);
        e.catalogo_widget()->setCurrentItem(e.catalogo_widget()->topLevelItem(2));
        comprueba(e.elegida() && e.elegida()->ruta == B + "/y.xml", "elegir del catalogo: la y");
        const QTreeWidgetItem* tap = e.catalogo_widget()->topLevelItem(1);
        comprueba(tap->foreground(0).color() == QColor(Qt::gray) && tap->toolTip(0).contains("tapada"),
                  "la tapada, en gris y con por que");
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            e.show();
            app.processEvents();
            e.grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/carpetas_busqueda.png");
        }
    }

    // -------------------------------------------------------------------------
    std::printf("K5 Las configuraciones\n");
    {
        const QString exe = tmp.path() + "/mcusim/build/mcu-sim";
        escribe(exe, "#!/bin/sh\n");
        QDir().mkpath(tmp.path() + "/mcusim/placas");
        comprueba(carpetas_por_omision(exe) == QStringList({tmp.path() + "/mcusim/placas"}),
                  "por omision, placas/ junto a build/mcu-sim");
        const QString rc = tmp.path() + "/gui.json";
        escribe(rc, QString("{\"mcu_sim\": {\"ejecutable\": \"%1\"}}").arg(exe));
        Configuracion c;
        QString err;
        Configuracion::lee(rc, c, err);
        comprueba(!c.carpetas_dadas && c.carpetas_absolutas() == QStringList({tmp.path() + "/mcusim/placas"}),
                  "mcu-sim-gui sin busqueda.carpetas: la de omision");
        c.carpetas_busqueda = {B, "a"};
        c.carpetas_dadas = true;
        c.guarda(err);
        Configuracion c2;
        Configuracion::lee(rc, c2, err);
        comprueba(c2.carpetas_dadas && c2.carpetas_busqueda == QStringList({B, "a"}) &&
                      c2.carpetas_absolutas() == QStringList({B, A}) &&
                      c2.argumentos_busqueda() == QStringList({"--buscar", B, "--buscar", A}),
                  "guardada y leida, en orden; una relativa, respecto al fichero");
        c2.carpetas_busqueda.clear();
        c2.guarda(err);
        Configuracion c3;
        Configuracion::lee(rc, c3, err);
        comprueba(c3.carpetas_dadas && c3.carpetas_absolutas().isEmpty(), "una lista vacia se queda vacia, sin omision");

        const QString rb = tmp.path() + "/build.json";
        build::ConfigBuild b = build::ConfigBuild::lee(rb);
        b.mcu_sim = exe;
        comprueba(b.carpetas_absolutas() == QStringList({tmp.path() + "/mcusim/placas"}), "mcu-sim-build, igual");
        b.carpetas = {A, B};
        b.carpetas_dadas = true;
        b.guarda();
        comprueba(build::ConfigBuild::lee(rb).carpetas_absolutas() == QStringList({A, B}),
                  "y guardada en carpetas_busqueda");
    }

    // -------------------------------------------------------------------------
    std::printf("K6 mcu-sim-build: leer y escribir sistemas\n");
    {
        pon_carpetas_globales({A, B});
        const QString t = "<sistema nombre=\"m\">\n  <placa id=\"P\" fichero=\"y\"/>\n  <placa id=\"Q\" fichero=\"x.xml\"/>\n</sistema>\n";
        QString e;
        build::Sistema s = build::lee_sistema(t, S, &e);
        comprueba(e.isEmpty() && s.placa("P")->ruta == B + "/y.xml" && s.placa("Q")->ruta == A + "/x.xml",
                  "fichero=\"y\" y \"x.xml\", sin ruta: de b y de a");
        comprueba(build::texto_sistema(s, S) == t, "escrito otra vez, sin cambios");
        // Tres placas nuevas: una que se encuentra por su nombre, una tapada
        // y otra de una carpeta que no esta en la lista
        const QString C = tmp.path() + "/c";
        escribe(C + "/w.xml", placa("w"));
        build::Sistema n;
        n.nombre = "n";
        for (auto [id, ruta] : {std::pair<QString, QString>{"A1", A + "/x.xml"}, {"B1", B + "/x.xml"}, {"C1", C + "/w.xml"}}) {
            build::PlacaSis p;
            p.id = id;
            p.ruta = ruta;
            n.placas.push_back(p);
        }
        const QString tn = build::texto_sistema(n, S);
        comprueba(tn.contains("<placa id=\"A1\" fichero=\"x.xml\"") && tn.contains("<placa id=\"B1\" fichero=\"../b/x.xml\"") &&
                      tn.contains("<placa id=\"C1\" fichero=\"../c/w.xml\""),
                  "al escribir: la que se encuentra por su nombre, solo el nombre; la tapada y la de fuera, con "
                  "su ruta");
        pon_carpetas_globales({});
    }

    // -------------------------------------------------------------------------
    std::printf("K7 El dialogo de lanzamiento\n");
    {
        Configuracion c;
        c.carpetas_busqueda = {A, B};
        c.carpetas_dadas = true;
        c.directorio = S;
        ArgumentosCli ya;
        ya.programa = "mcu-sim";
        PosicionalCli pl;
        pl.nombre = "placa";
        pl.tipo = "fichero";
        ya.posicionales << pl;
        DialogoLanzamiento d(c, "localhost:3360", &ya);
        auto* e = d.findChild<QLineEdit*>("arg:placa");
        comprueba(e && d.findChild<QWidget*>("catalogo"), "el campo de la placa, con su boton «Catalogo…»");
        if (e) {
            d.pon_del_catalogo(e, B + "/y.xml");
            comprueba(e->text() == "y.xml", "una del catalogo que se encuentra por su nombre: «y.xml»");
            d.pon_del_catalogo(e, B + "/x.xml");
            comprueba(e->text() == B + "/x.xml", "la tapada: con su ruta");
            d.pon_del_catalogo(e, S + "/propia.xml");
            comprueba(e->text() == "propia.xml", "la del directorio de trabajo: por su nombre");
        }
        comprueba(d.configuracion().argumentos_busqueda() == QStringList({"--buscar", A, "--buscar", B}),
                  "y las carpetas, para la orden");
    }

    // -------------------------------------------------------------------------
    std::printf("K8 Contra mcu-sim\n");
    const QString sim = qEnvironmentVariable("MCU_SIM"), src = qEnvironmentVariable("MCU_SIM_SRC");
    if (sim.isEmpty() || src.isEmpty()) {
        std::printf("  (sin MCU_SIM y MCU_SIM_SRC: se salta)\n");
        return resultado();
    }
    {
        // Un catálogo propio: un sistema con las placas de mcu-sim por su nombre
        const QString cat = tmp.path() + "/catalogo";
        escribe(cat + "/mi_montaje.xml",
                "<sistema nombre=\"mi-montaje\">\n  <placa id=\"N\" fichero=\"nucleo_f446re\"/>\n"
                "  <placa id=\"T\" fichero=\"tft_128x160.xml\"/>\n</sistema>\n");
        const QString placas = src + "/placas";
        auto corre = [&](const QStringList& a) {
            QProcess p;
            p.setWorkingDirectory(src);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(sim, a);
            p.waitForFinished(60000);
            return std::make_pair(p.exitCode(), QString::fromUtf8(p.readAll()));
        };
        auto [rc1, s1] = corre({"mi_montaje", "--valida"});
        comprueba(rc1 != 0, "sin carpetas, mi_montaje no se encuentra");
        auto [rc2, s2] = corre(argumentos_buscar({cat, placas}) + QStringList{"mi_montaje", "--valida"});
        comprueba(rc2 == 0, "con --buscar catalogo --buscar placas: el sistema por su nombre, y sus placas por el "
                            "suyo, se validan" + (rc2 ? (": " + s2.right(300)).toStdString() : std::string()));
        // Otra nucleo_f446re.xml delante, rota: vale esa, y mcu-sim lo dice
        escribe(cat + "/nucleo_f446re.xml", "<placa nombre=\"rota\"><esto no cierra></placa>");
        auto [rc3, s3] = corre(argumentos_buscar({cat, placas}) + QStringList{"mi_montaje", "--valida"});
        comprueba(rc3 != 0, "con otra nucleo_f446re.xml en la primera carpeta, vale esa (y esta rota)");
        // ...que la ventana y mcu-sim-build tambien eligen
        comprueba(busca_placa("nucleo_f446re", cat, {cat, placas}) == cat + "/nucleo_f446re.xml",
                  "busca_placa dice lo mismo");
        QFile::remove(cat + "/nucleo_f446re.xml");
        auto [rc4, s4] = corre(argumentos_buscar({placas, cat}) + QStringList{"mi_montaje", "--valida"});
        comprueba(rc4 == 0, "quitada, vuelve a validarse");
        auto [rc5, s5] = corre({"--buscar", cat, "nucleo_f446re_no_hay", "--valida"});
        comprueba(rc5 != 0 && s5.contains("se ha buscado en"), "una que no esta: mcu-sim dice donde busco");
        // La validación de mcu-sim-build pasa las carpetas
        pon_carpetas_globales({cat, placas});
        const build::Validacion v = build::valida_fichero(sim, cat + "/mi_montaje.xml");
        comprueba(v.valida, "mcu-sim-build valida el sistema con sus carpetas");
        pon_carpetas_globales({});
        const build::Validacion v2 = build::valida_fichero(sim, cat + "/mi_montaje.xml");
        comprueba(!v2.valida, "y sin ellas, no");
    }
    return resultado();
}
