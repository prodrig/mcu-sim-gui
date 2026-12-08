// =============================================================================
// prueba_analizador.cpp — El analizador lógico de la ventana (fase C)
//
// doc/analisis_analizador_logico.md de mcu-sim, fase C: lo que llega en
// T_CAMBIOS, guardado (`HistoriaOndas`), pintado (`VisorOndas`) y medido, y la
// pestaña que lo junta (`Analizador`) dentro de la ventana. Sin mcu-sim: con
// registros hechos a mano y, en A8, con un modelo falso. Contra el de verdad,
// `prueba_cruzada` G14.
//
//   A1  lo guardado: el valor de una digital, de una Z, de un escalón, de una
//       recta y de una exponencial en cualquier instante; a igual instante, el
//       último; lo de otra captura, fuera;
//   A2  las medidas de un reloj de 100 kHz al 30 %: periodo, frecuencia,
//       ciclo, pulsos; y los flancos de antes y de después;
//   A3  los huecos, y el presupuesto: lo más viejo se olvida y lo que queda
//       vale lo mismo que antes;
//   A4  exportar a VCD: la cabecera, los ámbitos y cada cambio;
//   A5  el visor: el 1 arriba, el 0 abajo, la Z en medio, una barra donde hay
//       más de un flanco por píxel, la rueda acerca alrededor del ratón,
//       arrastrar desplaza y un clic pone el cursor pegado al flanco;
//   A6  la pestaña: añadir y quitar sondas, pedir la captura, y las medidas
//       entre los cursores;
//   A7  en la ventana: las sondas recordadas se piden SOLAS con T_LISTO,
//       antes de T_ARRANCA; lo que llega se pinta; el autocompletado ofrece
//       los nodos y los observables de la placa; y lo que se elige o se quita
//       con el boton derecho en la ilustracion va a la pestaña, y al reves;
//   A8  con MCU_SIM y MCU_SIM_SRC (si no, se salta): la ventana entera contra
//       el mcu-sim de verdad y placas/sondas_demo.xml -un reloj, un contador,
//       el condensador del reset y un LED-, con las sondas pedidas desde la
//       pestaña antes de arrancar: llegan las cinco, la del condensador como
//       una exponencial, y ck mide 100 kHz. Con MCU_SIM_GUI_CAPTURAS, la
//       pestaña en un PNG.
// =============================================================================
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <cmath>

#include "analizador.h"
#include "comun.h"
#include "historia_ondas.h"
#include "ilustracion.h"
#include "ventana_principal.h"
#include "visor_ondas.h"

using namespace mcusim;
using namespace mcusim::proto;
using namespace prueba;

namespace {
constexpr quint64 US = 1000000;   // 1 µs en ps

Cambio C(quint64 t, quint32 k, quint8 cl, float v = 0.f, float vi = 0.f, float tau = 0.f)
{
    Cambio c{t, k, cl, cl == CC_1 ? 1.f : v};
    c.v_inf = vi;
    c.tau_s = tau;
    return c;
}

// Un reloj de 100 kHz al 30 %: sube en k·10 µs, baja 3 µs después
std::vector<Cambio> reloj(quint32 k, int periodos)
{
    std::vector<Cambio> r{C(0, k, CC_0)};
    for (int i = 1; i <= periodos; ++i) {
        r.push_back(C(quint64(i) * 10 * US, k, CC_1));
        r.push_back(C(quint64(i) * 10 * US + 3 * US, k, CC_0));
    }
    return r;
}

QColor pixel(const QImage& im, double x, double y) { return im.pixelColor(int(x), int(y)); }
bool verdoso(const QColor& c) { return c.green() > 100 && c.red() < 100 && c.blue() < 140; }
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // -------------------------------------------------------------------------
    std::printf("A1 Lo guardado y su valor en cada instante\n");
    {
        HistoriaOndas h;
        h.empieza(7, {"ck", "x:analogica", "C1.tension:analogica", "f"});
        h.anade(7, 0, 50 * US, 0, 0,
                {C(0, 0, CC_0), C(0, 1, CC_ANALOGICA, 1.f), C(0, 2, CC_EXPONENCIAL, 0.f, 3.3f, 1e-3f),
                 C(0, 3, CC_Z), C(5 * US, 0, CC_1), C(5 * US, 0, CC_0), C(10 * US, 1, CC_RECTA, 3.f),
                 C(20 * US, 0, CC_1), C(20 * US, 3, CC_1)});
        h.anade(99, 0, 60 * US, 0, 0, {C(30 * US, 0, CC_0)});
        comprueba(h.captura() == 7 && h.n_sondas() == 4 && h.t_hasta() == 50 * US &&
                      h.nombre(0) == "ck" && h.nombre(1) == "x" && h.texto(1) == "x:analogica",
                  "cuatro sondas, con su nombre y su texto; lo de la captura 99, fuera");
        comprueba(h.registros(0).size() == 3 && h.valor(0, 5 * US).clase == CC_0 &&
                      h.valor(0, 20 * US).clase == CC_1 && h.valor(0, 19 * US).clase == CC_0,
                  "ck: a igual instante vale el ultimo -un 1 y un 0 en 5 us son un 0-; a 1 desde 20 us");
        comprueba(h.valor(3, 1 * US).z() && !h.valor(3, 25 * US).z() && !h.analogica(3) &&
                      !h.valor(0, -1).hay,
                  "f: Z hasta 20 us; antes del primer registro, nada");
        const double r5 = h.valor(1, 5 * US).v, r10 = h.valor(1, 10 * US).v, r30 = h.valor(1, 30 * US).v;
        comprueba(std::fabs(r5 - 2.0) < 1e-9 && std::fabs(r10 - 3.0) < 1e-9 && std::fabs(r30 - 3.0) < 1e-9 &&
                      h.analogica(1),
                  "x: una RECTA de 1 a 3 entre 0 y 10 us: 2 en 5 us, 3 en 10, y se queda");
        const double e = h.valor(2, 1e9).v;   // 1 ms = τ
        comprueba(std::fabs(e - 3.3 * (1 - std::exp(-1.0))) < 1e-5,
                  "C1.tension: una EXPONENCIAL hacia 3,3 V con τ = 1 ms vale 3,3·(1-1/e) en 1 ms: " +
                      std::to_string(e));
        double mn = 0, mx = 0;
        comprueba(h.extremos(1, 0, 50 * US, mn, mx) && std::fabs(mn - 1) < 1e-6 && std::fabs(mx - 3) < 1e-6,
                  "los extremos de x en lo que se ve: 1 y 3");
    }

    // -------------------------------------------------------------------------
    std::printf("A2 Las medidas de un reloj de 100 kHz al 30 %%\n");
    {
        HistoriaOndas h;
        h.empieza(1, {"ck"});
        h.anade(1, 0, 1000 * US, 0, 0, reloj(0, 99));
        const HistoriaOndas::Medidas m = h.mide(0, 0, 1000 * US);
        comprueba(m.subidas == 99 && m.bajadas == 99 && std::fabs(m.periodo_ps - 10 * US) < 1 &&
                      std::fabs(m.frecuencia_hz - 1e5) < 1e-3 && std::fabs(m.ciclo - 0.3) < 1e-9 &&
                      m.pulso_min_ps == 3 * US && m.pulso_max_ps == 3 * US,
                  "99 subidas, periodo 10 us, 100 kHz, ciclo 30 %, pulsos de 3 us");
        const HistoriaOndas::Medidas m2 = h.mide(0, 25 * US, 55 * US);
        comprueba(m2.subidas == 3 && std::fabs(m2.periodo_ps - 10 * US) < 1, "entre 25 y 55 us: 3 subidas");
        comprueba(h.flanco(0, 25 * US, false) == 30 * US && h.flanco(0, 25 * US, true) == 23 * US &&
                      h.flanco(0, 30 * US, false) == 33 * US && h.flanco(0, 5000 * US, false) < 0,
                  "el flanco siguiente y el anterior a 25 us: 30 y 23 us");
        comprueba(VisorOndas::tiempo(10 * US) == QString::fromUtf8("10 µs") &&
                      VisorOndas::tiempo(1500) == "1.5 ns" && VisorOndas::tiempo(2.5e9) == "2.5 ms",
                  "los tiempos con su unidad: 10 µs, 1.5 ns, 2.5 ms");
    }

    // -------------------------------------------------------------------------
    std::printf("A3 Los huecos y el presupuesto\n");
    {
        HistoriaOndas h;
        h.empieza(2, {"ck", "e:analogica"});
        h.anade(2, 0, 100 * US, 0, 0, reloj(0, 9));
        h.anade(2, 100 * US, 300 * US, 120 * US, 200 * US, {C(200 * US, 0, CC_1)});
        comprueba(h.huecos().size() == 1 && h.en_hueco(150 * US, 160 * US) && !h.en_hueco(50 * US, 60 * US),
                  "el hueco de 120 a 200 us, dicho");
        HistoriaOndas g;
        g.empieza(3, {"ck", "e:analogica"});
        std::vector<Cambio> r = reloj(0, 999);
        r.insert(r.begin() + 1, C(0, 1, CC_EXPONENCIAL, 0.f, 3.3f, 1e-3f));
        std::sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        g.anade(3, 0, 10000 * US, 0, 0, r);
        const auto antes = g.valor(1, 9000 * US).v;
        const auto clase = g.valor(0, 9001 * US).clase;
        g.pon_presupuesto(1000 * sizeof(Cambio));
        comprueba(g.olvidados() > 0 && g.t_inicio() > 0 &&
                      (g.registros(0).size() + g.registros(1).size()) <= 1000,
                  "con un presupuesto de 1000 registros (y 2000 guardados), se olvidan " + std::to_string(g.olvidados()) +
                      " y lo guardado empieza en " + VisorOndas::tiempo(double(g.t_inicio())).toStdString());
        comprueba(std::fabs(g.valor(1, 9000 * US).v - antes) < 1e-6 && g.valor(0, 9001 * US).clase == clase &&
                      g.valor(1, double(g.t_inicio())).hay,
                  "y lo que queda vale lo mismo: la exponencial, movida al corte con su valor alli");
    }

    // -------------------------------------------------------------------------
    std::printf("A4 Exportar a VCD\n");
    {
        HistoriaOndas h;
        h.empieza(4, {"N/u0.PA5", "x:analogica"});
        h.anade(4, 0, 30 * US, 0, 0,
                {C(0, 0, CC_0), C(0, 1, CC_ANALOGICA, 1.5f), C(10 * US, 0, CC_1), C(20 * US, 0, CC_Z),
                 C(20 * US, 1, CC_ANALOGICA, 2.5f)});
        QTemporaryDir d;
        const QString f = d.filePath("o.vcd");
        QString e;
        const bool ok = h.exporta_vcd(f, &e);
        QFile fh(f);
        fh.open(QIODevice::ReadOnly);
        const QString t = QString::fromUtf8(fh.readAll());
        comprueba(ok && t.contains("$timescale 1ps $end") && t.contains("$scope module N $end") &&
                      t.contains("$scope module u0 $end") && t.contains("$var wire 1 ! PA5 $end") &&
                      t.contains("$var real 64 \" x $end"),
                  "la cabecera: 1 ps, N > u0 > PA5 como wire y x como real");
        comprueba(t.contains("#0\n0!\nr1.5 \"\n") && t.contains("#10000000\n1!\n") &&
                      t.contains("#20000000\nz!\nr2.5 \"\n") && t.endsWith("#30000000\n"),
                  "y cada cambio en su instante, hasta donde se sabe");
    }

    // -------------------------------------------------------------------------
    std::printf("A5 El visor\n");
    {
        HistoriaOndas h;
        h.empieza(5, {"ck", "z", "rapido"});
        std::vector<Cambio> r = reloj(0, 99);
        r.push_back(C(0, 1, CC_Z));
        // 1000 flancos en 10 us: mas de uno por pixel
        for (int i = 0; i < 1000; ++i) r.push_back(C(quint64(i) * 10000, 2, i % 2 ? CC_1 : CC_0));
        std::sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        h.anade(5, 0, 1000 * US, 0, 0, r);
        VisorOndas v;
        v.resize(VisorOndas::ANCHO_NOMBRES + 500, 200);
        v.pon_historia(&h);
        v.pon_seguir(false);
        v.pon_vista(0, 50 * US);      // 10 ps por... 100 ns por pixel
        const QImage im = v.grab().toImage();
        const QRect f0 = v.fila(0), f1 = v.fila(1), f2 = v.fila(2);
        const double x1 = v.x_de(11 * US), x0 = v.x_de(15 * US);
        comprueba(verdoso(pixel(im, x1, f0.top() + 5)) && !verdoso(pixel(im, x1, f0.bottom() - 5)) &&
                      verdoso(pixel(im, x0, f0.bottom() - 5)) && !verdoso(pixel(im, x0, f0.top() + 5)),
                  "ck: a 1 en 11 us, la linea arriba; a 0 en 15 us, abajo");
        const QColor zc = pixel(im, v.x_de(20 * US), (f1.top() + f1.bottom()) / 2.0);
        comprueba(zc.red() > 150 && zc.green() > 100 && zc.blue() < 80, "z: en medio y amarilla");
        int llenos = 0;
        for (int y = f2.top() + 6; y < f2.bottom() - 6; ++y)
            if (pixel(im, v.x_de(5 * US), y).green() > 150) ++llenos;
        comprueba(llenos > (f2.height() - 12) / 2, "rapido: mas de un flanco por pixel, una barra llena");
        // La rueda: acerca alrededor del raton
        const double tc = 20 * US;
        QWheelEvent w(QPointF(v.x_de(tc), f0.center().y()), QPointF(), QPoint(), QPoint(0, 120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&v, &w);
        comprueba(std::fabs((v.t1() - v.t0()) - 40 * US) < 1 && std::fabs(v.t_de(v.x_de(tc)) - tc) < 1 &&
                      v.t0() > 0,
                  "la rueda acerca un 20 % sin mover el instante del raton");
        // Un clic cerca de un flanco: el cursor A se pega a el
        const double cerca = 30 * US + 2 * (v.t1() - v.t0()) / 500;   // 2 pixeles despues
        QMouseEvent p(QEvent::MouseButtonPress, QPointF(v.x_de(cerca), f0.center().y()), QPointF(),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent s(QEvent::MouseButtonRelease, QPointF(v.x_de(cerca), f0.center().y()), QPointF(),
                      Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&v, &p);
        QCoreApplication::sendEvent(&v, &s);
        comprueba(v.cursor_a() == 30 * US, "un clic a 2 pixeles del flanco de 30 us pone A en el");
        QMouseEvent p2(QEvent::MouseButtonPress, QPointF(v.x_de(40 * US), f0.center().y()), QPointF(),
                       Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
        QMouseEvent s2(QEvent::MouseButtonRelease, QPointF(v.x_de(40 * US), f0.center().y()), QPointF(),
                       Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&v, &p2);
        QCoreApplication::sendEvent(&v, &s2);
        comprueba(v.cursor_b() == 40 * US, "Mayusculas+clic pone B (en 40 us, otro flanco)");
        // Arrastrar desplaza
        const double t0 = v.t0();
        QMouseEvent a1(QEvent::MouseButtonPress, QPointF(300, f0.center().y()), QPointF(),
                       Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent a2(QEvent::MouseMove, QPointF(200, f0.center().y()), QPointF(), Qt::NoButton,
                       Qt::LeftButton, Qt::NoModifier);
        QMouseEvent a3(QEvent::MouseButtonRelease, QPointF(200, f0.center().y()), QPointF(),
                       Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&v, &a1);
        QCoreApplication::sendEvent(&v, &a2);
        QCoreApplication::sendEvent(&v, &a3);
        comprueba(std::fabs(v.t0() - (t0 + 100.0 / 500 * (v.t1() - v.t0()))) < 1 && v.cursor_b() == 40 * US,
                  "arrastrar 100 pixeles a la izquierda adelanta la vista, sin tocar los cursores");
        v.ajusta();
        comprueba(v.t0() == 0 && v.t1() >= 1000 * US, "ajustar: todo lo guardado");
    }

    // -------------------------------------------------------------------------
    std::printf("A6 La pestana\n");
    {
        Analizador a;
        a.resize(900, 300);
        QStringList cambiadas;
        QStringList pedidas;
        bool completa = false;
        QObject::connect(&a, &Analizador::cambian_sondas, [&](const QStringList& l, bool) { cambiadas = l; });
        QObject::connect(&a, &Analizador::pide_captura, [&](const QStringList& l, bool c) {
            pedidas = l;
            completa = c;
        });
        auto* e = a.findChild<QLineEdit*>("sonda");
        e->setText("ck");
        QMetaObject::invokeMethod(e, "returnPressed");
        comprueba(a.anade("qa") && !a.anade("qa") && !a.anade("  ") && cambiadas == QStringList{"ck", "qa"} &&
                      e->text().isEmpty(),
                  "añadir: con Intro y con anade(); repetidas y vacias, no");
        a.pon_completa(true);
        auto* cap = a.findChild<QPushButton*>("capturar");
        comprueba(cap && !cap->isEnabled(), "sin modelo, «Capturar» apagado");
        a.pon_modelo(true);
        cap->click();
        comprueba(pedidas == QStringList{"ck", "qa"} && completa, "«Capturar» pide las dos, completa");
        a.empieza(11);
        a.llegan(11, 0, 200 * US, 0, 0, reloj(0, 19));
        a.visor()->pon_cursores(30 * US, 70 * US);
        a.visor()->elige(0);
        const QString m = a.medidas();
        comprueba(m.contains(QString::fromUtf8("Δt 40 µs")) && m.contains("entre A y B") &&
                      m.contains("4 subidas") && m.contains(QString::fromUtf8("periodo 10 µs")) &&
                      m.contains("100000 Hz") && m.contains("ciclo 30.0 %"),
                  "las medidas entre los cursores: " + m.toStdString());
        // Con MCU_SIM_GUI_CAPTURAS=dir, la pestaña en un PNG, para verla
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            a.visor()->ajusta();
            a.grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador.png");
        }
        a.quita(1);
        comprueba(a.sondas() == QStringList{"ck"} && cambiadas == QStringList{"ck"}, "quitar qa");
    }

    // -------------------------------------------------------------------------
    std::printf("A7 En la ventana\n");
    {
        Configuracion c;
        c.puerto = 0;
        c.sondas.insert("placa discovery", QJsonArray::fromStringList({"PD12", "LD4.encendido"}));
        VentanaPrincipal v(c);
        v.show();
        ModeloFalso m;
        m.conecta(v.sesion().puerto());
        saluda_hasta_listo(m);
        auto* an = v.analizador();
        int ic = -1;
        espera([&] {
            m.lee();
            for (size_t i = 0; i < m.leido.size(); ++i)
                if (m.leido[i].tipo == T_CAPTURA) ic = int(i);
            return ic >= 0;
        });
        bool antes_de_arrancar = ic >= 0;
        for (int i = 0; i < ic; ++i) antes_de_arrancar = antes_de_arrancar && m.leido[size_t(i)].tipo != T_ARRANCA;
        comprueba(an && ic >= 0 && antes_de_arrancar &&
                      m.leido[size_t(ic)].cuerpo.mid(int(sizeof(CabCaptura))) == "PD12\nLD4.encendido\n",
                  "las sondas recordadas de la placa se piden solas con T_LISTO, antes de arrancar");
        comprueba(an->candidatos().contains("PD12") && an->candidatos().contains("LD4.encendido") &&
                      an->candidatos().contains("B1.pulsado"),
                  "el autocompletado ofrece los nodos y los observables de la placa");
        CabCaptura cc{};
        if (ic >= 0) std::memcpy(&cc, m.leido[size_t(ic)].cuerpo.constData(), sizeof cc);
        std::string regs;
        uint64_t t = 0;
        pon_cambio(regs, t, C(0, 0, CC_0));
        pon_cambio(regs, t, C(0, 1, CC_0));
        pon_cambio(regs, t, C(5 * US, 0, CC_1));
        m.manda(T_CAMBIOS, bytes(CabCambios{0, 10 * US, 0, 0, cc.id, 3}) + regs);
        comprueba(espera([&] { return an->historia().t_hasta() == 10 * US; }) &&
                      an->historia().valor(0, 6 * US).clase == CC_1,
                  "lo que llega en T_CAMBIOS se guarda en la pestaña");
        // El boton derecho en la ilustracion (prueba_ilustracion I30): lo que
        // elige va a la pestaña, y lo que se quita en la pestaña, a la ilustracion
        auto* il = v.findChild<VistaIlustracion*>();
        if (il) {
            QMetaObject::invokeMethod(il, "alterna_sonda", Q_ARG(QString, "B1.pulsado"), Q_ARG(bool, true));
            QMetaObject::invokeMethod(il, "alterna_sonda", Q_ARG(QString, "PD12"), Q_ARG(bool, false));
        }
        VistaPlaca* vp = il ? il->vista(QString()) : nullptr;
        comprueba(il && an->sondas() == QStringList({"LD4.encendido", "B1.pulsado"}) && vp &&
                      vp->sondas() == an->sondas(),
                  "lo elegido y lo quitado con el boton derecho en la ilustracion va a la pestaña, "
                  "y la ilustracion sabe cuales son");
        an->anade("PD13");
        comprueba(vp && vp->sondas().contains("PD13"), "y lo que se añade en la pestaña, a la ilustracion");
        auto* tabs = v.findChild<QTabWidget*>("abajo");
        bool hay = false;
        for (int i = 0; tabs && i < tabs->count(); ++i) hay = hay || tabs->widget(i) == an;
        comprueba(hay, "abajo, en su pestaña «Analizador»");
    }

    // -------------------------------------------------------------------------
    std::printf("A8 La ventana entera contra mcu-sim\n");
    const QString sim = qEnvironmentVariable("MCU_SIM"), src = qEnvironmentVariable("MCU_SIM_SRC");
    if (sim.isEmpty() || src.isEmpty()) {
        std::printf("  (sin MCU_SIM y MCU_SIM_SRC: se salta)\n");
    } else {
        Configuracion c;
        c.puerto = 0;
        c.sondas.insert("placa sondas-demo",
                        QJsonArray::fromStringList({"ck", "qa", "qd", "clr:analogica", "CR.tension:analogica",
                                                    "LD1.encendido"}));
        VentanaPrincipal v(c);
        v.resize(1100, 800);
        v.show();
        QProcess p;
        p.setWorkingDirectory(src);
        p.start(sim, {"placas/sondas_demo.xml", "--ms=0.3", "--gui", v.destino_gui()});
        auto* arr = v.findChild<QPushButton*>("arrancar");
        comprueba(espera([&] { return arr && arr->isEnabled(); }, 20000), "mcu-sim saluda y espera");
        auto* an = v.analizador();
        comprueba(an->sondas().size() == 6, "con las seis sondas recordadas de la placa");
        arr->click();
        espera([&] { return p.state() == QProcess::NotRunning; }, 30000);
        espera([&] { return an->historia().t_hasta() >= 300 * US; }, 5000);
        const HistoriaOndas& h = an->historia();
        bool todas = h.n_sondas() == 6;
        for (int k = 0; k < h.n_sondas(); ++k) todas = todas && !h.registros(k).empty();
        comprueba(todas && h.t_hasta() >= 300 * US, "llega algo de las seis, hasta 0,3 ms");
        bool exp = false;
        for (const Cambio& x : h.registros(4)) exp = exp || x.clase == CC_EXPONENCIAL;
        comprueba(exp && h.analogica(3) && h.analogica(4), "CR.tension, como una exponencial; clr, analogica");
        comprueba(std::fabs(h.mide(0, 0, 300 * US).frecuencia_hz - 1e5) < 1e-3, "ck mide 100 kHz");
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            auto* tabs = v.findChild<QTabWidget*>("abajo");
            tabs->setCurrentWidget(an);
            an->resize(1100, 520);
            an->visor()->pon_vista(0, 60 * US);
            an->visor()->pon_cursores(10 * US, 30 * US);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_demo.png");
        }
    }

    return resultado();
}
