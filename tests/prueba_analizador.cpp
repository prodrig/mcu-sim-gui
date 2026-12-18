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
//   A9  el disparo (fase D): el primer flanco de una digital, el cruce de un
//       nivel por una exponencial -en tau·ln 2, no en un registro- y por una
//       recta, un nivel que ya se cumple, y un patron de dos digitales;
//   A10 el disparador: unico -el primero, y se para-, normal -la ultima
//       adquisicion completa, y la que le falta lo de despues espera- y
//       automatico -sin disparo en una vista, lo ultimo-;
//   A11 el visor: una analogica con diez cambios por pixel llena su columna
//       del minimo al maximo; y la linea naranja del disparo;
//   A12 la pestaña con el disparo: el flanco, el modo unico que se para con
//       la vista alrededor, otra vez en marcha, y sin disparo vuelve a seguir;
//   A13 el retardo (dly): los tiempos que se leen, el dly del patron, el
//       disparo efectivo un dly despues de la condicion en los modos unico y
//       normal -tambien cuando el dly pasa de lo que ha llegado-, la pestaña
//       con «rst=1 dly=1ms» y la condicion a trazos en el visor;
//   A14 (fase E) el disparo como condicion de parada para el modelo: las
//       sondas por su numero en lo capturado, lo que no se puede, y la
//       pestaña con «Parar la simulacion» que lo pide al armarse, lo desarma
//       al quitarlo y dice donde se paro;
//   A15 (fase G) lo que trae la placa: el <analizador> de T_PLACA leido; la
//       fila del disparo como atributos, ida y vuelta, y lo que no vale; la
//       pestaña que avisa de cada cambio del disparo y «Los de la placa»; y
//       con MCU_SIM, la ventana con placas/sondas_demo.xml sin nada guardado
//       pone lo de la placa, guarda el disparo que se cambia, y «Los de la
//       placa» lo olvida;
//   A8  con MCU_SIM y MCU_SIM_SRC (si no, se salta): la ventana entera contra
//       el mcu-sim de verdad y placas/sondas_demo.xml -un reloj, un contador,
//       el condensador del reset y un LED-, con las sondas pedidas desde la
//       pestaña antes de arrancar: llegan las cinco, la del condensador como
//       una exponencial, y ck mide 100 kHz; con un disparo normal en qd
//       armado antes de arrancar, la vista alrededor de su ultima subida, y
//       el cruce de 3 V de la exponencial de CR.tension; y (fase E) otra
//       ejecucion con «Parar la simulacion» en el patron qa=1 qd=1 con
//       dly=7us: el modelo se pone en pausa justo en el disparo efectivo, el
//       mismo que encuentra la pestaña. Con MCU_SIM_GUI_CAPTURAS, la
//       pestaña en un PNG.
// =============================================================================
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <cmath>

#include "analizador.h"
#include "comun.h"
#include "disparo.h"
#include "placa.h"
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
        abre_fichero(fh, QIODevice::ReadOnly);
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
    std::printf("A9 El disparo: flanco, nivel y patron\n");
    {
        HistoriaOndas h;
        h.empieza(9, {"ck", "c:analogica", "r:analogica", "a", "b"});
        std::vector<Cambio> r = reloj(0, 10);
        r.push_back(C(0, 1, CC_EXPONENCIAL, 0.f, 3.3f, 1e-5f));     // tau = 10 us
        r.push_back(C(0, 2, CC_ANALOGICA, 0.f));
        r.push_back(C(10 * US, 2, CC_RECTA, 2.f));                   // de 0 a 2 en 10 us
        r.push_back(C(20 * US, 2, CC_ANALOGICA, 0.5f));              // y de golpe a 0,5
        for (const auto& x : {C(0, 3, CC_0), C(5 * US, 3, CC_1), C(30 * US, 3, CC_0), C(0, 4, CC_0),
                              C(12 * US, 4, CC_1), C(14 * US, 4, CC_0), C(40 * US, 4, CC_1)})
            r.push_back(x);
        std::sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        h.anade(9, 0, 200 * US, 0, 0, r);
        Disparo d;
        d.tipo = Disparo::FLANCO;
        d.sonda = "ck";
        auto busca = [&](double t0) { return busca_disparo(h, d, t0, 200 * US); };
        const double s1 = busca(0), s2 = busca(10 * US);
        d.sentido = Disparo::BAJA;
        const double b1 = busca(0);
        d.sentido = Disparo::AMBOS;
        const double a1 = busca(10 * US);
        comprueba(s1 == 10 * US && s2 == 20 * US && b1 == 13 * US && a1 == 13 * US,
                  "ck: sube en 10 us, y despues de 10 us en 20; baja en 13; cualquiera despues de 10, en 13");
        d.sonda = "c";
        d.nivel = 1.65;
        d.sentido = Disparo::SUBE;
        const double e = busca(0), esperado = 1e-5 * std::log(2.0) * 1e12;
        d.sentido = Disparo::BAJA;
        comprueba(std::fabs(e - esperado) < 10 && busca(0) < 0,
                  "c: la exponencial cruza 1,65 V subiendo en tau·ln 2 = " + std::to_string(e / 1e6) +
                      " us, al picosegundo; bajando, nunca");
        d.sonda = "r:analogica";
        d.nivel = 1.0;
        d.sentido = Disparo::SUBE;
        const double rs = busca(0);
        d.sentido = Disparo::BAJA;
        comprueba(std::fabs(rs - 5 * US) <= 1 && busca(0) == 20 * US,
                  "r: la recta cruza 1 V en 5 us; y baja de golpe en 20 us");
        d.tipo = Disparo::NIVEL;
        d.sentido = Disparo::SUBE;
        const double n1 = busca(0), n2 = busca(7 * US);
        d.sonda = "ck";
        d.sentido = Disparo::BAJA;
        comprueba(std::fabs(n1 - 5 * US) <= 1 && n2 == 7 * US && busca(10.5 * US) == 13 * US,
                  "nivel: r por encima de 1 V desde 5 us, y en 7 us ya lo esta; ck baja, en 13 us");
        d.tipo = Disparo::PATRON;
        QString err;
        comprueba(Disparo::lee_patron("a=1, b=1 ck=X", d.patron, &err) && d.patron.size() == 2 &&
                      !Disparo::lee_patron("a=2", d.patron, &err) && !err.isEmpty() &&
                      Disparo::lee_patron("a=1 b=1", d.patron),
                  "el patron se lee: NOMBRE=0, 1 o X");
        comprueba(busca(0) == 12 * US && busca(13 * US) < 0,
                  "patron a=1 b=1: empieza a cumplirse en 12 us; despues, nunca");
        d.patron = {{"a", 1}, {"no_esta", 1}};
        Disparo d2;
        d2.tipo = Disparo::FLANCO;
        d2.sonda = "no_esta";
        comprueba(busca(0) < 0 && busca_disparo(h, d2, 0, 200 * US) < 0, "una sonda que no esta: nunca");
    }

    // -------------------------------------------------------------------------
    std::printf("A10 El disparador: unico, normal y automatico\n");
    {
        std::vector<Cambio> todo = reloj(0, 30);
        todo.push_back(C(0, 1, CC_0));
        todo.push_back(C(0, 2, CC_0));
        todo.push_back(C(150 * US, 2, CC_1));
        std::sort(todo.begin(), todo.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        HistoriaOndas h;
        int trozo = 0;
        auto llega = [&] {
            // De 100 us en 100 us
            std::vector<Cambio> r;
            const quint64 a = quint64(trozo) * 100 * US, b = a + 100 * US;
            for (const Cambio& c : todo)
                if ((c.t_ps > a || (trozo == 0 && c.t_ps == 0)) && c.t_ps <= b) r.push_back(c);
            h.anade(10, a, b, 0, 0, r);
            ++trozo;
        };
        auto empieza = [&] {
            h.empieza(10, {"ck", "quieto", "tarde"});
            trozo = 0;
        };
        Disparo d;
        d.tipo = Disparo::FLANCO;
        d.sonda = "ck";
        Disparador g;
        g.pon(d);
        g.pon_modo(Disparador::UNICO);
        g.pon_antes(0.5);
        empieza();
        g.arma(0);
        double t0 = -1;
        llega();
        const bool u1 = g.mira(h, 20 * US, t0);
        llega();
        double t0b = -1;
        const bool u2 = g.mira(h, 20 * US, t0b);
        comprueba(u1 && t0 == 0 && g.t_disparo() == 10 * US && g.estado() == Disparador::PARADO && !u2,
                  "unico: el primer flanco, en 10 us, con la mitad de la vista antes; y se para");
        g.pon_modo(Disparador::NORMAL);
        empieza();
        g.arma(0);
        llega();
        const bool n1 = g.mira(h, 20 * US, t0);
        comprueba(n1 && g.t_disparo() == 90 * US && t0 == 80 * US && g.estado() == Disparador::DISPARADO &&
                      g.disparos() == 10,
                  "normal: hasta 100 us, la ultima completa es la de 90 us (la de 100 us espera lo de "
                  "despues); diez encontrados");
        llega();
        g.mira(h, 20 * US, t0);
        comprueba(g.t_disparo() == 190 * US && g.disparos() == 20, "y con 100 us mas, la de 190 us");
        d.sonda = "quieto";
        g.pon(d);
        empieza();
        g.arma(0);
        llega();
        const bool q1 = g.mira(h, 20 * US, t0);
        g.pon_modo(Disparador::AUTOMATICO);
        empieza();
        g.arma(0);
        llega();
        t0 = -1;
        const bool q2 = g.mira(h, 20 * US, t0);
        comprueba(!q1 && q2 && t0 == 80 * US && g.estado() == Disparador::SIN_DISPARO && g.t_disparo() < 0,
                  "sin disparo: el normal no se mueve; el automatico, pasada una vista, enseña lo ultimo");
        d.sonda = "tarde";
        g.pon(d);
        g.pon_modo(Disparador::UNICO);
        g.pon_antes(0.25);
        empieza();
        g.arma(0);
        llega();
        const bool t1 = g.mira(h, 20 * US, t0);
        const bool espera1 = g.estado() == Disparador::ESPERA;
        llega();
        const bool t2 = g.mira(h, 20 * US, t0);
        comprueba(!t1 && espera1 && t2 && g.t_disparo() == 150 * US && t0 == 145 * US,
                  "unico, con un disparo que llega mas tarde: espera, y luego con un cuarto de vista antes");
    }

    // -------------------------------------------------------------------------
    std::printf("A11 El visor: el minimo y el maximo por columna, y el disparo\n");
    {
        HistoriaOndas h;
        h.empieza(11, {"osc:analogica"});
        std::vector<Cambio> r;
        // 0 y 3,3 V cada 10 ns durante 10 us: diez cambios por pixel
        for (int i = 0; i < 1000; ++i) r.push_back(C(quint64(i) * 10000, 0, CC_ANALOGICA, i % 2 ? 3.3f : 0.f));
        r.push_back(C(10 * US, 0, CC_ANALOGICA, 0.f));
        h.anade(11, 0, 50 * US, 0, 0, r);
        VisorOndas v;
        v.resize(VisorOndas::ANCHO_NOMBRES + 500, 200);
        v.pon_historia(&h);
        v.pon_seguir(false);
        v.pon_vista(0, 50 * US);
        v.pon_disparo(25 * US);
        const QImage im = v.grab().toImage();
        const QRect f = v.fila(0);
        auto azul = [](const QColor& c) { return c.blue() > 150 && c.red() < 100; };
        int llenos = 0, total = 0;
        for (int y = f.top() + 10; y < f.bottom() - 10; ++y, ++total)
            if (azul(pixel(im, v.x_de(5 * US) + 0.5, y))) ++llenos;
        comprueba(llenos == total, "en 5 us, la columna llena de 0 a 3,3 V (" + std::to_string(llenos) + "/" +
                                       std::to_string(total) + "): se ve todo lo que oscila, no un punto");
        comprueba(!azul(pixel(im, v.x_de(30 * US) + 0.5, f.top() + 10)) &&
                      azul(pixel(im, v.x_de(30 * US) + 0.5, f.bottom() - 4 - 0.08 / 1.16 * (f.height() - 8))),
                  "en 30 us, quieta a 0 V: solo la linea de abajo");
        const QColor o = pixel(im, v.x_de(25 * US), f.center().y());
        comprueba(o.red() > 200 && o.green() > 90 && o.green() < 160 && o.blue() < 60,
                  "el disparo, en 25 us: una linea naranja");
    }

    // -------------------------------------------------------------------------
    std::printf("A12 La pestana con el disparo\n");
    {
        Analizador an;
        an.resize(1000, 400);
        an.pon_sondas({"ck", "otra"});
        an.empieza(12);
        an.visor()->pon_vista(0, 40 * US);
        Disparo d;
        d.tipo = Disparo::FLANCO;
        d.sonda = "ck";
        an.pon_modo_disparo(Disparador::UNICO);
        an.pon_antes(50);
        an.pon_disparo(d);
        auto* patron = an.findChild<QLineEdit*>("disparo_patron");
        auto* marcha = an.findChild<QPushButton*>("disparo_marcha");
        comprueba(an.en_marcha() && patron && patron->isHidden() && marcha && marcha->isChecked() &&
                      an.estado_disparo().startsWith("Esperando"),
                  "un flanco: armado, esperando, sin el patron a la vista");
        std::vector<Cambio> r = reloj(0, 20);
        r.push_back(C(0, 1, CC_0));
        std::sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        std::vector<Cambio> r1, r2;
        for (const Cambio& c : r) (c.t_ps <= 100 * US ? r1 : r2).push_back(c);
        an.llegan(12, 0, 100 * US, 0, 0, r1);
        comprueba(an.visor()->disparo() == 10 * US && an.visor()->t0() == -10.0 * US &&
                      an.visor()->t1() == 30 * US && !an.en_marcha() && !marcha->isChecked() &&
                      an.estado_disparo().contains(QString::fromUtf8("10 µs")) && !an.visor()->seguir(),
                  "unico: la vista, alrededor del flanco de 10 us, y parado: " + an.estado_disparo().toStdString());
        an.pon_en_marcha(true);
        an.llegan(12, 100 * US, 200 * US, 0, 0, r2);
        comprueba(an.visor()->disparo() == 110 * US && an.visor()->t0() == 90 * US && !an.en_marcha(),
                  "en marcha otra vez: busca desde lo que habia, y el siguiente es el de 110 us");
        d.tipo = Disparo::LIBRE;
        an.pon_disparo(d);
        auto* seguir = an.findChild<QCheckBox*>();
        comprueba(an.visor()->disparo() < 0 && seguir && seguir->isEnabled() && !an.en_marcha(),
                  "sin disparo: sin la linea, y se puede volver a seguir");
    }

    // -------------------------------------------------------------------------
    std::printf("A13 El retardo del disparo (dly)\n");
    {
        double ps = -1, p2 = -1, p3 = -1, p4 = -1, p5 = -1, p6 = -1;
        comprueba(Disparo::lee_tiempo("1ms", ps) && ps == 1e9 && Disparo::lee_tiempo("2.5 us", p2) &&
                      p2 == 2.5e6 && Disparo::lee_tiempo(QString::fromUtf8("250µs"), p3) && p3 == 2.5e8 &&
                      Disparo::lee_tiempo("40ns", p4) && p4 == 4e4 && Disparo::lee_tiempo("0", p5) && p5 == 0 &&
                      Disparo::lee_tiempo("1,5s", p6) && p6 == 1.5e12,
                  "los tiempos: 1ms, 2.5 us, 250µs, 40ns, 0 y 1,5s");
        comprueba(!Disparo::lee_tiempo("3", ps) && !Disparo::lee_tiempo("-1ms", ps) &&
                      !Disparo::lee_tiempo("1 hora", ps) && Disparo::texto_tiempo(1e9) == "1ms" &&
                      Disparo::texto_tiempo(2.5e6) == "2.5us",
                  "sin unidad, negativo o en horas, no; y se escriben como se leen");
        QVector<QPair<QString, int>> pat;
        double dly = 0;
        QString err;
        comprueba(Disparo::lee_patron("rst=1 dly=1ms", pat, &err, &dly) && pat.size() == 1 && dly == 1e9 &&
                      Disparo::lee_patron("a=0, dly=250 us, b=1", pat, &err, &dly) && pat.size() == 2 &&
                      dly == 2.5e8 && !Disparo::lee_patron("rst=1 dly=pronto", pat, &err, &dly) &&
                      err.contains("dly"),
                  "el patron con dly: «rst=1 dly=1ms», con la unidad aparte, y uno que no es un tiempo");
        // rst sube en 10 us; ck, el reloj de 10 us
        std::vector<Cambio> todo = reloj(0, 30);
        todo.push_back(C(0, 1, CC_0));
        todo.push_back(C(10 * US, 1, CC_1));
        std::sort(todo.begin(), todo.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        HistoriaOndas h;
        int trozo = 0;
        auto llega = [&] {
            std::vector<Cambio> r;
            const quint64 a = quint64(trozo) * 100 * US, b = a + 100 * US;
            for (const Cambio& c : todo)
                if ((c.t_ps > a || (trozo == 0 && c.t_ps == 0)) && c.t_ps <= b) r.push_back(c);
            h.anade(13, a, b, 0, 0, r);
            ++trozo;
        };
        Disparo d;
        d.tipo = Disparo::PATRON;
        Disparo::lee_patron("rst=1 dly=95us", d.patron, nullptr, &d.retardo_ps);
        Disparador g;
        g.pon(d);
        g.pon_modo(Disparador::UNICO);
        g.pon_antes(0.5);
        h.empieza(13, {"ck", "rst"});
        g.arma(0);
        double t0 = -1;
        llega();
        const bool u1 = g.mira(h, 20 * US, t0);
        const bool espera1 = g.estado() == Disparador::ESPERA && g.disparos() == 1;
        llega();
        const bool u2 = g.mira(h, 20 * US, t0);
        comprueba(!u1 && espera1 && u2 && g.t_condicion() == 10 * US && g.t_disparo() == 105 * US &&
                      t0 == 95 * US && g.estado() == Disparador::PARADO,
                  "unico, rst=1 dly=95us: la condicion en 10 us, y con lo llegado hasta 100 us espera; "
                  "con lo de 200 us, el disparo en 105 us");
        d.tipo = Disparo::FLANCO;
        d.sonda = "ck";
        d.retardo_ps = 3 * US;
        g.pon(d);
        g.pon_modo(Disparador::NORMAL);
        h.empieza(13, {"ck", "rst"});
        trozo = 0;
        g.arma(0);
        llega();
        g.mira(h, 20 * US, t0);
        comprueba(g.t_condicion() == 70 * US && g.t_disparo() == 73 * US && t0 == 63 * US && g.disparos() == 5,
                  "normal, ck sube con dly=3us: cada adquisicion acaba 10 us despues de su disparo, y la "
                  "subida que cae dentro no cuenta (10, 30, 50, 70 y 90 us); hasta 100 us, la ultima "
                  "completa es la de 70+3 us -la de 90+3 us no tiene lo de despues-");
        // La pestaña, con el ejemplo: rst=1 dly=1ms
        Analizador an;
        an.resize(1000, 400);
        an.pon_sondas({"rst"});
        an.empieza(14);
        an.visor()->pon_vista(0, 1000 * US);
        Disparo e;
        e.tipo = Disparo::PATRON;
        Disparo::lee_patron("rst=1 dly=1ms", e.patron, nullptr, &e.retardo_ps);
        an.pon_modo_disparo(Disparador::UNICO);
        an.pon_antes(50);
        an.pon_disparo(e);
        auto* ret = an.findChild<QLineEdit*>("disparo_retardo");
        auto* cpat = an.findChild<QLineEdit*>("disparo_patron");
        comprueba(ret && ret->text() == "1ms" && cpat && cpat->text() == "rst=1" &&
                      an.disparo().retardo_ps == 1e9,
                  "en la pestaña: el patron «rst=1» y el dly «1ms», aparte");
        an.llegan(14, 0, 2500 * US, 0, 0, {C(0, 0, CC_0), C(2000 * US, 0, CC_1)});
        const bool espera2 = an.en_marcha() && an.visor()->disparo() < 0;
        an.llegan(14, 2500 * US, 5000 * US, 0, 0, {});
        comprueba(espera2 && an.visor()->disparo() == 3000 * US && an.visor()->condicion() == 2000 * US &&
                      an.visor()->t0() == 2500 * US && !an.en_marcha() &&
                      an.estado_disparo().contains(QString::fromUtf8("1 ms después")),
                  "rst sube en 2 ms: hasta 2,5 ms espera; luego, el disparo en 3 ms: " +
                      an.estado_disparo().toStdString());
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            an.visor()->pon_vista(1500 * US, 3500 * US);
            an.grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_dly.png");
        }
        if (cpat) {
            cpat->setText("rst=1 dly=200us");
            QMetaObject::invokeMethod(cpat, "editingFinished");
        }
        comprueba(an.disparo().retardo_ps == 2e8, "el dly del patron manda sobre el del campo");
        an.pon_disparo(e);
        an.llegan(14, 5000 * US, 5000 * US, 0, 0, {});
        an.pon_en_marcha(false);
        an.visor()->pon_disparo(3000 * US, -1, 0, 2000 * US);
        an.visor()->pon_vista(1500 * US, 3500 * US);
        const QImage im = an.visor()->grab().toImage();
        int naranjas = 0;
        const int xc = int(an.visor()->x_de(2000 * US));
        for (int y = VisorOndas::ALTO_EJE; y < im.height(); ++y) {
            const QColor o = pixel(im, xc, y);
            if (o.red() > 200 && o.green() > 90 && o.green() < 160 && o.blue() < 60) ++naranjas;
        }
        comprueba(naranjas > 5 && naranjas < im.height() - VisorOndas::ALTO_EJE - 5,
                  "la condicion, en 2 ms: una linea naranja a trazos (" + std::to_string(naranjas) + " pixeles)");
    }

    // -------------------------------------------------------------------------
    std::printf("A14 El disparo para el modelo: Parar la simulacion\n");
    {
        HistoriaOndas h;
        h.empieza(20, {"ck", "qa", "qd", "CR.tension:analogica"});
        Disparo d;
        proto::CabParaSi c{};
        QVector<proto::PatronParaSi> p;
        QString e;
        d.tipo = Disparo::PATRON;
        Disparo::lee_patron("qa=1 qd=0 dly=7us", d.patron, nullptr, &d.retardo_ps);
        const bool b1 = para_si_de(h, d, 5, c, p, &e);
        comprueba(b1 && c.id == 5 && c.tipo == proto::PS_PATRON && c.n == 2 && p.size() == 2 && p[0].sonda == 1 &&
                      p[0].valor == 1 && p[1].sonda == 2 && p[1].valor == 0 && c.retardo_ps == 7000000,
                  "el patron qa=1 qd=0 dly=7us: las sondas 1 y 2, a 1 y a 0, con 7 us de retardo");
        d.tipo = Disparo::FLANCO;
        d.sonda = "CR.tension";
        d.sentido = Disparo::BAJA;
        d.nivel = 3.0;
        d.retardo_ps = 0;
        const bool b2 = para_si_de(h, d, 6, c, p, &e);
        comprueba(b2 && c.tipo == proto::PS_FLANCO && c.sonda == 3 && c.sentido == proto::PS_BAJA && c.nivel == 3.f &&
                      p.isEmpty() && c.retardo_ps == 0,
                  "un flanco de bajada de CR.tension por 3 V: la sonda 3");
        d.tipo = Disparo::NIVEL;
        d.sentido = Disparo::AMBOS;
        const bool b3 = para_si_de(h, d, 7, c, p, &e);
        d.sonda = "no_esta";
        const bool b4 = para_si_de(h, d, 8, c, p, &e);
        const QString e4 = e;
        d.tipo = Disparo::PATRON;
        d.patron = {{"CR.tension", 1}};
        const bool b5 = para_si_de(h, d, 9, c, p, &e);
        comprueba(b3 && !b4 && e4.contains("no_esta") && !b5 && e.contains("analogica"),
                  "un nivel; una sonda que no se captura y un patron con una analogica, no");
        const bool b6 = para_si_de(h, Disparo{}, 10, c, p, &e);
        comprueba(b6 && c.tipo == proto::PS_NADA, "sin disparo, PS_NADA: la desarma");

        Analizador an;
        an.resize(1000, 400);
        an.pon_sondas({"ck", "qa", "qd"});
        an.pon_modelo(true);
        an.empieza(21);
        QVector<proto::CabParaSi> pedidas;
        QObject::connect(&an, &Analizador::pide_parada,
                         [&](const proto::CabParaSi& x, const QVector<proto::PatronParaSi>&) { pedidas << x; });
        Disparo f;
        f.tipo = Disparo::FLANCO;
        f.sonda = "qd";
        f.retardo_ps = 3 * US;
        an.pon_modo_disparo(Disparador::UNICO);
        an.pon_disparo(f);
        const int sin = pedidas.size();
        an.pon_parar(true);
        comprueba(sin == 0 && pedidas.size() == 1 && pedidas[0].tipo == proto::PS_FLANCO && pedidas[0].sonda == 2 &&
                      pedidas[0].retardo_ps == 3000000 && an.parada_armada() &&
                      an.estado_disparo().contains(QString::fromUtf8("parará la simulación")),
                  "sin «Parar la simulacion», nada al modelo; con el, el flanco de qd (la 2), con su dly");
        an.parada_del_modelo(pedidas[0].id, 10 * US, 13 * US);
        comprueba(!an.parada_armada() &&
                      an.estado_disparo().contains(QString::fromUtf8("simulación parada en 13 µs (condición en 10 µs)")),
                  "el modelo se para: lo dice, con la condicion: " + an.estado_disparo().toStdString());
        an.pon_en_marcha(false);
        an.pon_en_marcha(true);
        comprueba(pedidas.size() == 2 && pedidas[1].id != pedidas[0].id && an.parada_armada(),
                  "«En marcha» lo vuelve a armar, con otro id");
        an.pon_parar(false);
        comprueba(pedidas.size() == 3 && pedidas[2].tipo == proto::PS_NADA && !an.parada_armada(),
                  "y quitar «Parar la simulacion» lo desarma");
        an.pon_parar(true);
        f.tipo = Disparo::PATRON;
        f.patron = {{"no_esta", 1}};
        an.pon_disparo(f);
        comprueba(an.estado_disparo().contains(QString::fromUtf8("no se puede parar la simulación")) &&
                      !an.parada_armada(),
                  "con una sonda que no se captura, lo dice y no arma nada: " + an.estado_disparo().toStdString());
    }

    // -------------------------------------------------------------------------
    std::printf("A15 Lo que trae la placa: su <analizador>\n");
    {
        const QByteArray xml =
            "<placa nombre=\"p\">\n"
            "  <analizador completa=\"si\">\n"
            "    <sonda ref=\"ck\"/>\n"
            "    <sonda ref=\"clr\" tipo=\"analogica\" banda=\"0.01\"/>\n"
            "    <sonda ref=\"qa\" umbral=\"2\"/>\n"
            "    <decodificador def=\"uart rx=ck baud=9600\"/>\n"
            "    <disparo tipo=\"patron\" patron=\"qa=1 qd=1\" dly=\"7us\" modo=\"unico\" antes=\"25\" para=\"si\"/>\n"
            "  </analizador>\n"
            "</placa>\n";
        PlacaGui pg;
        QString e;
        const bool ok = junta_placa(xml, {}, pg, e);
        const AnalizadorGui& a = pg.analizador;
        comprueba(ok && a.hay && a.hay_completa && a.completa &&
                      a.sondas == QStringList({"ck", "clr:analogica:0.01", "qa:digital:2"}) &&
                      a.decodificadores == QStringList{"uart rx=ck baud=9600"} &&
                      a.disparo.value("tipo") == "patron" && a.disparo.value("dly") == "7us",
                  "T_PLACA con su <analizador>: las sondas como --sonda, el decodificador y el disparo");
        ConfigDisparo c;
        comprueba(lee_config_disparo(a.disparo, c, &e) && c.d.tipo == Disparo::PATRON && c.d.patron.size() == 2 &&
                      c.d.retardo_ps == 7e6 && c.modo == Disparador::UNICO && c.antes == 25 && c.para,
                  "el disparo, leido: el patron, sus 7 us, unico, 25 % antes y parar la simulacion");
        ConfigDisparo c2;
        comprueba(lee_config_disparo(atributos_disparo(c), c2) && c2 == c && atributos_disparo(c) == QMap<QString, QString>(
                      {{"tipo", "patron"}, {"patron", "qa=1 qd=1"}, {"dly", "7us"}, {"modo", "unico"}, {"antes", "25"}, {"para", "si"}}),
                  "y escrito otra vez, los mismos atributos");
        ConfigDisparo n;
        comprueba(lee_config_disparo({{"tipo", "nivel"}, {"sonda", "clr"}, {"sentido", "debajo"}, {"nivel", "1.2"}}, n) &&
                      n.d.tipo == Disparo::NIVEL && n.d.sentido == Disparo::BAJA && n.d.nivel == 1.2 &&
                      n.modo == Disparador::NORMAL && n.antes == 50 && !n.para &&
                      atributos_disparo(n).value("sentido") == "debajo",
                  "un nivel por debajo de 1,2 V, con lo de siempre");
        QString e1, e2;
        comprueba(!lee_config_disparo({{"tipo", "raro"}}, n, &e1) && e1.contains("flanco, nivel o patron") &&
                      !lee_config_disparo({{"tipo", "flanco"}, {"sonda", "ck"}, {"dly", "pronto"}}, n, &e2) &&
                      e2.contains("dly") && lee_config_disparo({}, n) && n.d.tipo == Disparo::LIBRE &&
                      atributos_disparo(n).isEmpty(),
                  "lo que no vale; y sin atributos, sin disparo");

        Analizador an;
        an.resize(1000, 400);
        QVector<ConfigDisparo> avisos;
        int pide = 0;
        QObject::connect(&an, &Analizador::cambia_disparo, [&](const ConfigDisparo& x) { avisos << x; });
        QObject::connect(&an, &Analizador::pide_los_de_la_placa, [&] { ++pide; });
        an.pon_sondas({"ck", "qa", "qd"});
        an.pon_config_disparo(c);
        comprueba(avisos.isEmpty() && an.config_disparo() == c && an.parar() && an.modo_disparo() == Disparador::UNICO,
                  "poner la fila entera no avisa: es lo que ya hay guardado");
        an.pon_antes(40);
        comprueba(avisos.size() == 1 && avisos[0].antes == 40 && avisos[0].d.patron.size() == 2,
                  "cambiar la parte de antes avisa, con la fila entera");
        an.pon_parar(false);
        comprueba(avisos.size() == 2 && !avisos[1].para, "y quitar «Parar la simulacion», tambien");
        auto* boton = an.findChild<QPushButton*>("de_la_placa");
        const bool apagado = boton && !boton->isEnabled();
        an.pon_hay_de_placa(true);
        if (boton) boton->click();
        comprueba(apagado && boton && boton->isEnabled() && pide == 1,
                  "«Los de la placa», apagado si la placa no trae nada; con algo, lo pide");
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
        // El disparo, armado antes de arrancar: cada subida de qd, en normal
        an->visor()->pon_vista(0, 60 * US);
        Disparo dq;
        dq.tipo = Disparo::FLANCO;
        dq.sonda = "qd";
        an->pon_modo_disparo(Disparador::NORMAL);
        an->pon_antes(50);
        an->pon_disparo(dq);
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
        // La ultima subida de qd con 30 us detras: la que enseña el disparo
        double ultima = -1;
        for (double t = h.flanco(2, 0, false); t >= 0; t = h.flanco(2, t, false))
            if (h.valor(2, t).clase == CC_1 && t + 30 * US <= double(h.t_hasta())) ultima = t;
        comprueba(ultima > 0 && an->disparador().t_disparo() == ultima &&
                      std::fabs(an->visor()->t0() - (ultima - 30 * US)) < 1,
                  "disparo normal en qd: la vista, alrededor de su ultima subida completa, en " +
                      VisorOndas::tiempo(ultima).toStdString());
        Disparo dc;
        dc.tipo = Disparo::FLANCO;
        dc.sonda = "CR.tension";
        dc.nivel = 3.0;
        dc.sentido = Disparo::BAJA;
        const double tc = busca_disparo(h, dc, 0, double(h.t_hasta()));
        // De 3,3 V con tau = 10 k x 100 pF = 1 us: 3 V en 1 us x ln(3,3/3) = 95,3 ns
        comprueba(tc > 0 && std::fabs(h.valor(4, tc).v - 3.0) < 1e-3 &&
                      std::fabs(tc - 1e6 * std::log(3.3 / 3.0)) < 2000,
                  "CR.tension, al descargarse, cruza 3 V en " + VisorOndas::tiempo(tc).toStdString() +
                      ", en su exponencial: alli vale " + std::to_string(h.valor(4, tc).v));
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            auto* tabs = v.findChild<QTabWidget*>("abajo");
            tabs->setCurrentWidget(an);
            an->resize(1100, 520);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_disparo.png");
            Disparo libre;
            an->pon_disparo(libre);
            an->visor()->pon_vista(0, 60 * US);
            an->visor()->pon_cursores(10 * US, 30 * US);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_demo.png");
        }

        // Fase G: sin nada guardado para la placa, lo que trae su <analizador>
        {
            Configuracion c3;
            c3.puerto = 0;
            VentanaPrincipal v3(c3);
            QProcess p3;
            p3.setWorkingDirectory(src);
            p3.start(sim, {"placas/sondas_demo.xml", "--gui", v3.destino_gui()});
            auto* arr3 = v3.findChild<QPushButton*>("arrancar");
            espera([&] { return arr3 && arr3->isEnabled(); }, 20000);
            auto* an3 = v3.analizador();
            const ConfigDisparo cd = an3->config_disparo();
            comprueba(an3->sondas() == QStringList({"ck", "qa", "qd", "clr:analogica", "CR.tension"}) &&
                          cd.d.tipo == Disparo::FLANCO && cd.d.sonda == "qd" && cd.modo == Disparador::UNICO &&
                          cd.antes == 25 && an3->findChild<QPushButton*>("de_la_placa")->isEnabled(),
                      "sondas_demo sin nada guardado: sus cinco sondas y su disparo en la subida de qd");
            an3->pon_antes(60);
            an3->pon_sondas({"ck"});
            emit an3->cambian_sondas({"ck"}, false);
            const Configuracion& cf = v3.configuracion();
            comprueba(cf.disparos.value("placa sondas-demo").toObject().value("antes").toString() == "60" &&
                          cf.sondas.value("placa sondas-demo").toArray().size() == 1,
                      "lo que se cambia se guarda para la placa: el disparo con 60 % antes, y una sonda");
            an3->findChild<QPushButton*>("de_la_placa")->click();
            comprueba(!v3.configuracion().disparos.contains("placa sondas-demo") &&
                          !v3.configuracion().sondas.contains("placa sondas-demo") && an3->sondas().size() == 5 &&
                          an3->config_disparo().antes == 25,
                      "«Los de la placa»: lo guardado se olvida, y vuelven sus cinco sondas y su disparo");
            p3.kill();
            p3.waitForFinished(5000);
        }

        // Fase E: otra ejecucion, que se para en el disparo
        Configuracion c2;
        c2.puerto = 0;
        c2.ritmo = QStringLiteral("libre");
        c2.sondas.insert("placa sondas-demo", QJsonArray::fromStringList({"ck", "qa", "qd"}));
        VentanaPrincipal v2(c2);
        v2.resize(1100, 800);
        v2.show();
        QProcess p2;
        p2.setWorkingDirectory(src);
        p2.start(sim, {"placas/sondas_demo.xml", "--gui", v2.destino_gui()});
        auto* arr2 = v2.findChild<QPushButton*>("arrancar");
        espera([&] { return arr2 && arr2->isEnabled(); }, 20000);
        auto* an2 = v2.analizador();
        an2->visor()->pon_vista(0, 40 * US);
        Disparo pq;
        pq.tipo = Disparo::PATRON;
        Disparo::lee_patron("qa=1 qd=1 dly=7us", pq.patron, nullptr, &pq.retardo_ps);
        an2->pon_modo_disparo(Disparador::UNICO);
        an2->pon_antes(50);
        an2->pon_parar(true);
        an2->pon_disparo(pq);
        comprueba(an2->parada_armada(), "con «Parar la simulacion», armado antes de arrancar");
        double tpm = -1, tcm = -1;
        QObject::connect(&v2.sesion(), &Sesion::disparo, [&](quint32, quint64 c, quint64 p) { tcm = double(c); tpm = double(p); });
        arr2->click();
        auto* pausa2 = v2.findChild<QPushButton*>("pausa");
        const bool paro = espera([&] { return tpm >= 0 && v2.sesion().pausada(); }, 20000);
        espera([&] { return an2->visor()->disparo() >= 0; }, 3000);
        comprueba(paro && tpm == tcm + 7 * US && pausa2 && pausa2->text() == "Sigue",
                  "el modelo se pone en pausa 7 us despues de que qa=1 qd=1: condicion en " +
                      VisorOndas::tiempo(tcm).toStdString() + ", pausa en " + VisorOndas::tiempo(tpm).toStdString());
        comprueba(an2->visor()->disparo() == tpm && an2->disparador().t_condicion() == tcm &&
                      double(an2->historia().t_hasta()) == tpm &&
                      an2->estado_disparo().contains(QString::fromUtf8("simulación parada en")),
                  "y la pestaña encuentra el mismo disparo, con lo capturado justo hasta alli: " +
                      an2->estado_disparo().toStdString());
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS")) {
            an2->visor()->pon_vista(tpm - 20 * US, tpm + 20 * US);
            auto* tabs2 = v2.findChild<QTabWidget*>("abajo");
            tabs2->setCurrentWidget(an2);
            an2->resize(1100, 420);
            an2->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_parada.png");
        }
        auto* paso2 = v2.findChild<QPushButton*>("paso");
        auto* ms2 = v2.findChild<QSpinBox*>("paso_ms");
        if (ms2) ms2->setValue(1);
        const double antes_paso = double(an2->historia().t_hasta());
        if (paso2 && paso2->isEnabled()) paso2->click();
        espera([&] { return double(an2->historia().t_hasta()) >= antes_paso + 1e9 && v2.sesion().pausada(); }, 20000);
        comprueba(paso2 && double(an2->historia().t_hasta()) == antes_paso + 1e9,
                  "y «Paso» con ritmo libre (T_AVANZA): 1 ms justo, y otra vez en pausa");
        auto* parar2 = v2.findChild<QPushButton*>("parar");
        if (parar2) parar2->click();
        espera([&] { return p2.state() == QProcess::NotRunning; }, 20000);
    }

    return resultado();
}
