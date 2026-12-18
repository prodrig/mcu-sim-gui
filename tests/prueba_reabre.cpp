// =============================================================================
// prueba_reabre.cpp — Reabrir una placa hecha con mcu-sim-build (G11 de
// doc/analisis_build.md, §3.5 y §7)
//
// Una placa exportada, abierta y exportada otra vez sin tocarla, da los
// mismos bytes. Y editada a mano después: los comentarios de cabecera y los
// de justo encima de un elemento viajan con él (también al renombrarlo); el
// de otro sitio se anuncia y se pierde; un <componente> sin <instancia> va a
// la bandeja, unido como dice el XML; una <instancia> sin <componente> se
// descarta; las uniones las manda el XML; y una fuente que la biblioteca no
// tiene se dibuja con la pieza de su tipo o, si tampoco, con el glifo
// genérico. Los otros elementos de un <componente> que su ficha admite -los
// <retardo> de una Logica- viajan tal cual; los que no, se dicen y se
// pierden. Y lo que no son patillas -<ref>, <transmision>, <ilustracion>,
// <vista3d>, el dibujo propio-, con la fresadora 3020: se reconstruye con
// todo y sus comentarios, se renombra y se borra arrastrando lo que nombra a
// cada pieza, y lo referido se escribe antes.
// =============================================================================
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "carpetas_busqueda.h"
#include "abre.h"
#include "biblioteca.h"
#include "catalogo.h"
#include "comun.h"
#include "exporta_placa.h"
#include "importa.h"
#include "redes.h"
#include "valida.h"

using namespace mcusim::build;
using prueba::comprueba;
using prueba::abre_fichero;

namespace {
Instancia pieza(const Catalogo& c, Entrada::Clase k, const QString& tipo, const QString& id, QPointF p)
{
    Instancia i = c.nueva(*c.biblioteca()->busca(k, tipo));
    i.id = id;
    i.pos = p;
    return i;
}
Conexion con(const QString& a, const QString& b)
{
    Conexion x;
    x.a = a;
    x.b = b;
    return x;
}
QString texto(const Documento& d, const Catalogo& c) { return xml_placa(d, c, calcula_redes(d, c)); }
bool tiene(const Documento& d, const QString& a, const QString& b)
{
    for (const Conexion& k : d.conexiones)
        if ((k.a == a && k.b == b) || (k.a == b && k.b == a)) return true;
    return false;
}
// Sustituye una vez, y dice si estaba
bool cambia(QString& t, const QString& de, const QString& a)
{
    const int i = int(t.indexOf(de));
    if (i < 0) return false;
    t.replace(i, de.size(), a);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QString src = qEnvironmentVariable("MCU_SIM_SRC");
    const QString sim = qEnvironmentVariable("MCU_SIM");
    if (src.isEmpty() || !QFileInfo(src + "/biblioteca/piezas/Led.pieza.xml").exists()) {
        std::printf("  [SALTA] sin MCU_SIM_SRC\n");
        return 77;
    }
    QTemporaryDir tmp;
    Biblioteca bi(tmp.path() + "/datos");
    bi.anade_carpeta(src + "/biblioteca");
    bi.abre();
    Catalogo c(&bi);

    Documento d;
    d.nombre = QStringLiteral("dos-leds");
    Instancia u = pieza(c, Entrada::Mcu, "STM32F446RE", "u0", {30, 30});
    d.instancias << u << pieza(c, Entrada::Pieza, "Led", "LD1", {70, 20})
                 << pieza(c, Entrada::Pieza, "Led", "LD2", {70, 40});
    const QString vss = c.posicion_mcu(u, "VSS");
    const QString pa5 = c.posicion_mcu(u, "PA5"), pa6 = c.posicion_mcu(u, "PA6"),
                  pa7 = c.posicion_mcu(u, "PA7");
    d.conexiones << con("LD1.anodo", "u0." + pa5) << con("LD1.catodo", "u0." + vss)
                 << con("LD2.anodo", "u0." + pa6) << con("LD2.catodo", "LD1.catodo");
    const QString original = texto(d, c);

    std::printf("== sin tocarla\n");
    {
        const Abierta a = abre_placa(original, c);
        comprueba(a.vale() && a.avisos.isEmpty() && a.bandeja.isEmpty() && a.perdidos.isEmpty(),
                  "se abre sin avisos (" + a.avisos.join("; ").toStdString() + ")");
        comprueba(texto(a.doc, c) == original, "y exportada otra vez da los mismos bytes");
        comprueba(!a.doc.cabecera_propia && a.doc.prefijos.isEmpty(),
                  "la cabecera y el comentario del <build> son los de siempre: no se guardan");
    }

    std::printf("== los comentarios (§3.5)\n");
    QString t = original;
    const int fin_cab = int(t.indexOf("<placa"));
    const int ini_cab = int(t.indexOf("?>\n")) + 3;
    t.replace(ini_cab, fin_cab - ini_cab, "<!-- Mi placa: dos LED, a mano -->\n\n");
    comprueba(cambia(t, "  <componente tipo=\"Led\" id=\"LD1\">",
                     "\n  <!-- LD1: el verde.\n       Con su resistencia de 330. -->\n"
                     "  <componente tipo=\"Led\" id=\"LD1\">"),
              "(se añade un comentario encima de LD1)");
    comprueba(cambia(t, "    <pin nombre=\"catodo\"", "    <!-- este se pierde -->\n    <pin nombre=\"catodo\""),
              "(y otro dentro de LD1)");
    comprueba(cambia(t, "<mcu tipo=\"STM32F446RE\" id=\"u0\"/>",
                     "<mcu tipo=\"STM32F446RE\" id=\"u0\"/>\n\n  <!-- suelto, con una línea en blanco debajo -->\n"),
              "(y uno suelto, separado de lo de abajo)");
    {
        const Comentarios cm = comentarios_de(t);
        comprueba(cm.cabecera == "<!-- Mi placa: dos LED, a mano -->\n\n", "la cabecera, tal cual");
        comprueba(cm.prefijos.value("componente:LD1").contains("el verde") &&
                      cm.prefijos.value("componente:LD1").startsWith("\n") &&
                      cm.prefijos.value("componente:LD1").endsWith("Con su resistencia de 330. -->\n"),
                  "el de encima de LD1, con su línea en blanco de antes");
        comprueba(cm.prefijos.contains("build"), "el del <build>, también");
        comprueba(cm.perdidos.size() == 2 && cm.perdidos.filter("este se pierde").size() == 1 &&
                      cm.perdidos.filter("suelto").size() == 1,
                  "y se pierden dos: el de dentro y el suelto (" + cm.perdidos.join(" | ").toStdString() + ")");
    }
    const Abierta a1 = abre_placa(t, c);
    comprueba(a1.vale() && a1.perdidos.size() == 2 && !a1.avisos.filter("se pierden").isEmpty(),
              "al abrirla, se dice qué comentarios se pierden");
    const QString t1 = texto(a1.doc, c);
    comprueba(t1.contains("<!-- Mi placa: dos LED, a mano -->\n\n<placa nombre=\"dos-leds\">"),
              "exportada: la cabecera, tal cual");
    comprueba(t1.contains("\n  <!-- LD1: el verde.\n       Con su resistencia de 330. -->\n  <componente tipo=\"Led\" id=\"LD1\">"),
              "el de LD1, encima de LD1");
    comprueba(!t1.contains("este se pierde") && !t1.contains("suelto"), "los otros dos, no");
    {
        const Abierta a2 = abre_placa(t1, c);
        comprueba(a2.avisos.isEmpty() && texto(a2.doc, c) == t1, "y reabierta, los mismos bytes");
        Documento r = a2.doc;
        r.renombra("LD1", "LD5");
        comprueba(texto(r, c).contains("Con su resistencia de 330. -->\n  <componente tipo=\"Led\" id=\"LD5\">"),
                  "renombrar LD1 a LD5: el comentario viaja con él");
        r.quita("LD5");
        comprueba(!texto(r, c).contains("el verde"), "y borrarlo se lo lleva");
    }

    std::printf("== editada a mano: el XML manda\n");
    QString m = t1;
    // LD2 se quita del XML y queda su <instancia>; LD9 se añade sin
    // <instancia>; el ánodo de LD1 pasa de PA5 a PA7
    const int i2 = int(m.indexOf("  <componente tipo=\"Led\" id=\"LD2\">"));
    const int f2 = int(m.indexOf("</componente>\n", i2)) + 14;
    m.remove(i2, f2 - i2);
    comprueba(cambia(m, "<pin nombre=\"anodo\" nodo=\"PA5\"/>", "<pin nombre=\"anodo\" nodo=\"PA7\"/>"),
              "(LD1.anodo a PA7, a mano)");
    comprueba(cambia(m, "\n  <!-- Lo que sigue",
                     "  <componente tipo=\"Led\" id=\"LD9\" vf=\"3.1\">\n"
                     "    <pin nombre=\"anodo\" nodo=\"PA6\"/>\n  </componente>\n\n  <!-- Lo que sigue"),
              "(LD9, a mano, sin <instancia>)");
    const Abierta a3 = abre_placa(m, c);
    const Documento& d3 = a3.doc;
    comprueba(a3.vale(), "se abre: " + a3.error.toStdString());
    comprueba(!d3.instancia("LD2") && !a3.avisos.filter("LD2: tiene <instancia>").isEmpty(),
              "la <instancia> de LD2, sin su <componente>: se descarta, y se dice");
    comprueba(a3.bandeja == QStringList{"LD9"} && d3.instancia("LD9") &&
                  d3.instancia("LD9")->atributos.value("vf") == "3.1",
              "LD9 va a la bandeja, con sus atributos");
    comprueba(d3.instancia("LD9") && d3.instancia("LD9")->pos.x() < marco_efectivo(a1.doc, c).left(),
              "a la izquierda del marco");
    comprueba(tiene(d3, "LD9.anodo", "u0." + pa6), "y unida a PA6, como dice su <pin>");
    comprueba(!tiene(d3, "LD1.anodo", "u0." + pa5) && tiene(d3, "LD1.anodo", "u0." + pa7),
              "LD1.anodo: fuera la conexión a PA5, y una nueva a PA7");
    comprueba(!a3.avisos.filter("se quitan").isEmpty() && !a3.avisos.filter("se añaden").isEmpty(),
              "y se dice");
    const QString t3 = texto(d3, c);
    comprueba(t3.contains("<instancia id=\"LD9\"") && !t3.contains("id=\"LD2\""),
              "exportada: LD9 con su <instancia>, LD2 en ningún sitio");
    {
        const Abierta a4 = abre_placa(t3, c);
        comprueba(a4.avisos.isEmpty() && a4.bandeja.isEmpty() && texto(a4.doc, c) == t3,
                  "y reabierta, ya sin avisos y con los mismos bytes");
    }
    if (!sim.isEmpty()) {
        const QString r = tmp.path() + "/a_mano.xml";
        QFile f(r);
        abre_fichero(f, QIODevice::WriteOnly);
        f.write(t3.toUtf8());
        f.close();
        const Validacion v = valida_fichero(sim, r);
        if (!comprueba(v.valida, "mcu-sim la valida")) std::printf("%s\n", qPrintable(v.texto()));
    }

    std::printf("== fuentes que ya no están\n");
    {
        QString x = t1;
        comprueba(cambia(x, "fuente=\"piezas/Led\"", "fuente=\"piezas/LedViejo\""), "(una fuente cambiada)");
        const Abierta a = abre_placa(x, c);
        comprueba(a.vale() && a.doc.instancia("LD1") && a.doc.instancia("LD1")->fuente == "piezas/Led" &&
                      !a.avisos.filter("se usa piezas/Led").isEmpty(),
                  "una fuente que no está: la pieza de su tipo, y se dice");
        QString y = t1;
        comprueba(cambia(y, "<componente tipo=\"Led\" id=\"LD1\">", "<componente tipo=\"Cosa\" id=\"LD1\">"),
                  "(un tipo que la biblioteca no tiene)");
        const Abierta b = abre_placa(y, c);
        const Instancia* i = b.doc.instancia("LD1");
        comprueba(b.vale() && i && i->sueltos == QStringList({"anodo", "catodo"}) &&
                      !b.avisos.filter("glifo genérico").isEmpty(),
                  "un tipo que no está: el glifo genérico, con los terminales de sus <pin>");
        const Dibujo g = i ? c.dibujo(*i) : Dibujo();
        comprueba(g.valido() && g.anclas.size() == 2 && g.ancla("catodo"), "que se dibuja, con un ancla por terminal");
        comprueba(i && tiene(b.doc, "LD1.anodo", "u0." + pa5), "y unido como antes");
        const Abierta mal = abre_placa(QString(t1).replace("tipo=\"STM32F446RE\"", "tipo=\"STM32F999ZZ\""), c);
        comprueba(!mal.vale(), "un MCU que no está, no se abre: " + mal.error.toStdString());
    }

    std::printf("== los otros elementos de un <componente>: los <retardo> de una Logica\n");
    {
        const FichaPieza* fl = c.pieza("Logica");
        comprueba(fl && fl->admite_hijo("retardo") && !fl->hijos.front().texto.isEmpty(),
                  "la ficha de Logica admite <retardo>, con su texto (el <hijo> del .pieza.xml)");
        comprueba(c.pieza("Led") && !c.pieza("Led")->admite_hijo("retardo"), "la de un Led, no");

        QString e;
        const QVector<Hijo> hs = lee_hijos("<retardo pin=\"1OE 2OE\" tpzh=\"18\" tphz=\"12\"/>\n"
                                           "<retardo pin=\"*\" tpd=\"6\" escala_vcc=\"si\"/>", "retardo", &e);
        comprueba(e.isEmpty() && hs.size() == 2 && hs[0].atributos.size() == 3 &&
                      hs[0].atributos[1] == qMakePair(QString("tpzh"), QString("18")),
                  "lee_hijos: dos, con sus atributos en orden");
        comprueba(xml_hijo(hs[0]) == "<retardo pin=\"1OE 2OE\" tpzh=\"18\" tphz=\"12\"/>",
                  "y xml_hijo los vuelve a escribir igual");
        lee_hijos("<pin nombre=\"1\"/>", "retardo", &e);
        comprueba(e.contains("solo van <retardo>"), "otro elemento: error (" + e.toStdString() + ")");
        lee_hijos("<retardo pin=\"1\"", "retardo", &e);
        comprueba(!e.isEmpty(), "XML roto: error");
        lee_hijos("<retardo pin=\"1\"><x/></retardo>", "retardo", &e);
        comprueba(e.contains("dentro"), "con algo dentro: error");

        Documento dl;
        dl.nombre = QStringLiteral("con-125");
        Instancia ul = pieza(c, Entrada::Mcu, "STM32F446RE", "u0", {30, 30});
        Instancia lg = pieza(c, Entrada::Pieza, "Logica", "U1", {80, 30});
        lg.atributos.insert("ref", "74HC125");
        lg.n_serie = 14;
        lg.hijos = hs;
        dl.instancias << ul << lg;
        dl.conexiones << con("U1.14", "u0." + c.posicion_mcu(ul, "VDD"))
                      << con("U1.7", "u0." + c.posicion_mcu(ul, "VSS"));
        const QString tl = texto(dl, c);
        comprueba(tl.contains("    <retardo pin=\"1OE 2OE\" tpzh=\"18\" tphz=\"12\"/>\n"
                              "    <retardo pin=\"*\" tpd=\"6\" escala_vcc=\"si\"/>\n  </componente>"),
                  "exportada: los <retardo> tras los <pin>, tal cual");
        const Abierta al = abre_placa(tl, c);
        comprueba(al.vale() && al.avisos.isEmpty() && al.doc.instancia("U1") &&
                      al.doc.instancia("U1")->hijos == hs,
                  "reabierta: sin avisos, con sus <retardo> (" + al.avisos.join("; ").toStdString() + ")");
        comprueba(texto(al.doc, c) == tl, "y exportada otra vez, los mismos bytes");
        if (!sim.isEmpty()) {
            const QString r = tmp.path() + "/con_125.xml";
            QFile f(r);
            abre_fichero(f, QIODevice::WriteOnly);
            f.write(tl.toUtf8());
            f.close();
            const Validacion v = valida_fichero(sim, r);
            if (!comprueba(v.valida, "mcu-sim la valida, con sus <retardo>")) std::printf("%s\n", qPrintable(v.texto()));
        }

        // Sin <build>: se reconstruye con ellos
        QString sb = tl.left(int(tl.indexOf("\n  <!-- Lo que sigue"))) + "\n</placa>\n";
        QString mot;
        const Documento rd = reconstruye(lee_placa(sb), c, &mot);
        comprueba(mot.isEmpty() && rd.instancia("U1") && rd.instancia("U1")->hijos == hs,
                  "sin <build>, reconstruida con sus <retardo> (" + mot.toStdString() + ")");

        // Un <retardo> en un Led: se dice, y se pierde
        QString led = t1;
        comprueba(cambia(led, "<componente tipo=\"Led\" id=\"LD1\">",
                         "<componente tipo=\"Led\" id=\"LD1\">\n    <retardo pin=\"*\" tpd=\"3\"/>"),
                  "(un <retardo> en LD1, a mano)");
        const Abierta ab = abre_placa(led, c);
        comprueba(ab.vale() && !ab.avisos.filter("LD1: lleva <retardo>, que un Led no admite").isEmpty() &&
                      ab.doc.instancia("LD1") && ab.doc.instancia("LD1")->hijos.isEmpty() &&
                      !texto(ab.doc, c).contains("<retardo"),
                  "un <retardo> en un Led: se dice al abrir, y no se exporta");
        QString sbl = led.left(int(led.indexOf("\n  <!-- Lo que sigue"))) + "\n</placa>\n";
        reconstruye(lee_placa(sbl), c, &mot);
        comprueba(mot.contains("no admite"), "y sin <build> no se reconstruye: " + mot.toStdString());
        const PlacaLeida pr = lee_placa(QStringLiteral("<placa><componente tipo=\"Logica\" id=\"U\"><ref nombre=\"a\" "
                                                       "componente=\"b\"/></componente></placa>"));
        comprueba(pr.no_soportado.isEmpty() && pr.componentes.size() == 1 && pr.componentes[0].hijos.isEmpty() &&
                      pr.componentes[0].refs.size() == 1 && pr.componentes[0].refs[0].componente == "b",
                  "<ref> es una referencia, no un <hijo>");
    }

    std::printf("== el <analizador> (fase G del analizador logico): protocolos_f407\n");
    {
        const QString ruta = src + "/placas/protocolos_f407.xml";
        QFile f(ruta);
        abre_fichero(f, QIODevice::ReadOnly);
        const QString orig = QString::fromUtf8(f.readAll());
        const PlacaLeida p = lee_placa(orig);
        comprueba(p.analizador.startsWith("<analizador>") && p.analizador.endsWith("</analizador>") &&
                      p.analizador.count("<sonda ") == 6 && p.analizador.count("<decodificador ") == 3,
                  "el <analizador>, tal cual: sus seis sondas y sus tres decodificadores");
        // Una placa escrita a mano, sin <build>: se importa (se reconstruye)
        QString mot;
        Documento d = reconstruye(p, c, &mot);
        pon_comentarios(orig, d);
        const QString x = texto(d, c);
        comprueba(mot.isEmpty() && x.contains("  " + p.analizador + "\n") &&
                      d.prefijos.value("analizador").contains("El analizador logico"),
                  "importada y exportada: el <analizador> tal cual, con el comentario de encima (" +
                      mot.toStdString() + ")");
        const Abierta b = abre_placa(x, c);
        comprueba(b.vale() && texto(b.doc, c) == x, "reabierto, con los mismos bytes");
        if (!sim.isEmpty()) {
            const QString r = tmp.path() + "/protocolos_f407.xml";
            QFile g(r);
            abre_fichero(g, QIODevice::WriteOnly);
            g.write(x.toUtf8());
            g.close();
            const Validacion v = valida_fichero(sim, r, 60000, true);
            comprueba(v.valida && v.texto().contains("[sonda de la placa] PB7"),
                      "y mcu-sim la valida, con sus sondas de la placa");
        }
    }

    std::printf("== lo que no son patillas: la fresadora 3020\n");
    {
        const QString ruta = src + "/placas/fresadora_3020.xml";
        QFile f(ruta);
        abre_fichero(f, QIODevice::ReadOnly);
        const QString orig = QString::fromUtf8(f.readAll());
        const PlacaLeida p = lee_placa(orig);
        comprueba(p.transmisiones.size() == 3 && p.transmisiones[0].id == "TX" &&
                      p.transmisiones[0].cadena == QStringList({"MOTX", "AX", "HX", "CX"}),
                  "las tres <transmision>, con su cadena");
        comprueba(p.ilustracion_tabla.startsWith("<ilustracion>") && p.ilustracion_tabla.endsWith("</ilustracion>") &&
                      p.ilustracion_tabla.contains("<!-- Por orden"),
                  "la <ilustracion>, tal cual, con sus comentarios");
        comprueba(p.vista3d.startsWith("<vista3d camara=") && p.vista3d.endsWith("</vista3d>") &&
                      p.vista3d.count("<solido") == 20 && p.vista3d.contains("<!-- La bancada"),
                  "y la <vista3d>, con sus 20 sólidos y sus comentarios");
        QString mot;
        Documento d = reconstruye(p, c, &mot);
        comprueba(mot.isEmpty() && d.instancia("PZA") && d.instancia("PZA")->ref("z") == "CZ" &&
                      d.instancia("FX")->ref("carro") == "CX",
                  "se reconstruye, con las <ref> de cada pieza (" + mot.toStdString() + ")");
        const QStringList perdidos = pon_comentarios(orig, d);
        comprueba(d.cabecera_propia && d.cabecera.contains("LA FRESADORA 3020") &&
                      d.prefijos.value("vista3d").contains("LA VISTA 3D") &&
                      d.prefijos.value("componente:PZA").contains("La pieza"),
                  "y sus comentarios: la cabecera, el de la <vista3d>, el de la pieza");
        comprueba(perdidos.isEmpty(), "sin perder ninguno (" + perdidos.join(" | ").toStdString() + ")");
        const QString x = texto(d, c);
        comprueba(x.contains("  <transmision id=\"TX\" cadena=\"MOTX AX HX CX\"/>\n") &&
                      x.indexOf("id=\"CX\"") < x.indexOf("<transmision id=\"TX\"") &&
                      x.indexOf("<transmision id=\"TX\"") < x.indexOf("id=\"MY\""),
                  "exportada: cada <transmision> tras la última pieza de su cadena");
        comprueba(x.contains("    <ref nombre=\"carro\" componente=\"CX\"/>\n") &&
                      x.contains("  " + p.ilustracion_tabla + "\n") && x.contains("  " + p.vista3d + "\n"),
                  "las <ref>, y la <ilustracion> y la <vista3d> tal cual");
        const Abierta a = abre_placa(x, c);
        comprueba(a.vale() && a.avisos.isEmpty() && texto(a.doc, c) == x,
                  "reabierta, sin avisos y con los mismos bytes (" + a.avisos.join("; ").toStdString() + ")");
        if (!sim.isEmpty()) {
            const QString r = tmp.path() + "/fresadora.xml";
            QFile g(r);
            abre_fichero(g, QIODevice::WriteOnly);
            g.write(x.toUtf8());
            g.close();
            const Validacion v = valida_fichero(sim, r, 60000, true);
            const Validacion o = valida_fichero(sim, ruta, 60000, true);
            if (!comprueba(v.valida && v.redes == o.redes, "mcu-sim la valida, con el netlist de la original"))
                std::printf("%s\n", qPrintable(v.texto()));
        }

        // Renombrar y borrar arrastran lo que nombra a la pieza
        Documento r = d;
        r.renombra("CX", "CARRO_X");
        comprueba(r.instancia("FX")->ref("carro") == "CARRO_X" && r.instancia("PZA")->ref("x") == "CARRO_X" &&
                      r.transmisiones[0].cadena.last() == "CARRO_X" &&
                      r.ilustracion.contains("pieza=\"CARRO_X\" elemento=\"CX\"") &&
                      !r.vista3d.contains("pieza=\"CX\"") && r.vista3d.count("pieza=\"CARRO_X\"") == 3,
                  "renombrar CX: sus <ref>, su cadena, y pieza= en la <ilustracion> y la <vista3d> (elemento= no)");
        comprueba(motivo_id_invalido(r, "TY").contains("transmisión"), "un id no puede ser el de una <transmision>");
        r.quita("CARRO_X");
        comprueba(r.instancia("FX")->refs.isEmpty() && r.transmisiones[0].cadena == QStringList({"MOTX", "AX", "HX"}) &&
                      !r.ilustracion.contains("CARRO_X") && !r.vista3d.contains("CARRO_X") &&
                      r.vista3d.count("<solido") == 17 && r.ilustracion.count("<enlace") == 14,
                  "borrarlo: fuera sus <ref>, su sitio en la cadena y sus enlaces y sólidos");
        r.quita("MOTX"); r.quita("AX"); r.quita("HX");
        comprueba(r.transmision("TX") < 0 && r.transmisiones.size() == 2, "y una cadena vacía se va");

        // Lo referido va antes: una <ref> hacia delante se reordena
        Documento o = d;
        const int i_fx = o.indice("FX"), i_cx = o.indice("CX");
        o.instancias.move(i_fx, 0);
        comprueba(o.indice("FX") < i_cx, "(FX, a mano, antes que su carro)");
        const QString xo = texto(o, c);
        comprueba(xo.indexOf("id=\"CX\"") < xo.indexOf("id=\"FX\""), "al exportar, CX va antes que FX");

        // El dibujo propio
        Documento dp = d;
        dp.dibujo = src + "/placas/fresadora_3020.svg";
        QTemporaryDir otra;
        const QString destino = otra.path() + "/mi_fresadora.xml";
        comprueba(exporta(dp, c, destino).isEmpty() && !QFileInfo::exists(otra.path() + "/mi_fresadora.svg"),
                  "con dibujo propio no se escribe el compuesto");
        QFile h(destino);
        abre_fichero(h, QIODevice::ReadOnly);
        const QString xd = QString::fromUtf8(h.readAll());
        // Relativa con las carpetas como están en el disco (en macOS el
        // temporal está bajo /var, que es /private/var)
        const QString rel = mcusim::ruta_relativa(otra.path(), dp.dibujo);
        comprueba(xd.contains("<placa nombre=\"fresadora-3020\" ilustracion=\"" + rel + "\">"),
                  "y la placa lo nombra, relativo a ella: " + rel.toStdString());
        const Abierta ad = abre_placa(xd, c, otra.path());
        comprueba(ad.vale() && QFileInfo(ad.doc.dibujo) == QFileInfo(dp.dibujo),
                  "reabierta desde su carpeta: el mismo dibujo");
        if (!sim.isEmpty()) {
            const Validacion v = valida_fichero(sim, destino);
            if (!comprueba(v.valida, "y mcu-sim la valida")) std::printf("%s\n", qPrintable(v.texto()));
        }
    }
    return prueba::resultado();
}
