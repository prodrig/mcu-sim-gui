// =============================================================================
// prueba_sistema.cpp — Los sistemas en mcu-sim-build (G12 de
// doc/analisis_build.md)
//
//   - los sistemas de MCU_SIM_SRC/placas: leídos y escritos sin cambios, los
//     mismos bytes; y sus tarjetas se leen, con los pines de sus hilos;
//   - uno editado -mover una placa, quitar y añadir un hilo, ocultar una
//     línea, cambiar el firmware, una ruta-: solo cambia eso, los
//     comentarios siguen, y mcu-sim lo valida;
//   - nucleo_f446re_servo.xml rehecho desde cero da el mismo netlist que el
//     original (mcu-sim --netlist), escrito en otra carpeta.
// =============================================================================
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTemporaryDir>

#include "carpetas_busqueda.h"
#include "comun.h"
#include "sistema.h"
#include "valida.h"

using namespace mcusim::build;
using prueba::comprueba;

namespace {
QString lee(const QString& r)
{
    QFile f(r);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
bool escribe(const QString& r, const QString& t)
{
    QFile f(r);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(t.toUtf8());
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    const QString src = qEnvironmentVariable("MCU_SIM_SRC");
    const QString sim = qEnvironmentVariable("MCU_SIM");
    if (src.isEmpty() || !QFileInfo(src + "/placas/nucleo_f446re_servo.xml").exists()) {
        std::printf("  [SALTA] sin MCU_SIM_SRC\n");
        return 77;
    }
    const QString placas = src + "/placas";
    QTemporaryDir tmp;

    std::printf("== los sistemas del repositorio: leer y escribir sin cambios\n");
    int n = 0, pines = 0, hallados = 0;
    QStringList sin_dibujo;
    for (const QString& fn : QDir(placas).entryList({"*.xml"}, QDir::Files, QDir::Name)) {
        const QString t = lee(placas + "/" + fn);
        if (!es_sistema(t)) continue;
        ++n;
        QString e;
        const Sistema s = lee_sistema(t, placas, &e);
        if (!comprueba(e.isEmpty() && !s.placas.isEmpty(), fn.toStdString() + ": se lee " + e.toStdString()))
            continue;
        const QString otra = texto_sistema(s, placas);
        if (!comprueba(otra == t, fn.toStdString() + ": y escrito sin cambios, los mismos bytes")) {
            const QStringList a = t.split('\n'), b = otra.split('\n');
            for (int k = 0; k < std::max(a.size(), b.size()); ++k)
                if (a.value(k) != b.value(k)) {
                    std::printf("       %d: %s\n    -> %s\n", k + 1, qPrintable(a.value(k)), qPrintable(b.value(k)));
                    break;
                }
        }
        // Las tarjetas, y los pines de conector que nombran sus hilos
        bool todas = true;
        QMap<QString, Tarjeta> ts;
        for (const PlacaSis& p : s.placas) {
            ts.insert(p.id, lee_tarjeta(p.ruta, p.texto_dentro, p.ilustracion, placas));
            todas = todas && ts[p.id].error.isEmpty();
            if (ts[p.id].generica) sin_dibujo << fn + ":" + p.id;
        }
        comprueba(todas, fn.toStdString() + ": sus tarjetas se leen");
        for (const HiloSis& h : s.hilos)
            for (const QString& r : {h.a, h.b}) {
                const Tarjeta& tj = ts[r.section('/', 0, 0)];
                const QString pin = r.section('/', 1);
                if (!tj.conectores.contains(pin.section('.', 0, 0))) continue;    // un nodo, no un pin
                ++pines;
                if (tj.pin(pin)) ++hallados;
                else std::printf("       (%s: %s no está en su dibujo)\n", qPrintable(fn), qPrintable(r));
            }
    }
    std::printf("  %d sistemas; %d de %d pines de conector de sus hilos, en el dibujo; sin dibujo: %s\n", n,
                hallados, pines, qPrintable(sin_dibujo.join(", ")));
    comprueba(n >= 25, "están los 25 sistemas");
    comprueba(hallados == pines, "cada pin de conector de un hilo está en el dibujo de su tarjeta");

    std::printf("== uno editado: solo cambia lo que cambia\n");
    const QString original = lee(placas + "/nucleo_f446re_servo.xml");
    Sistema s = lee_sistema(original, placas);
    const Tarjeta tn = lee_tarjeta(s.placa("N")->ruta);
    comprueba(tn.pin("CN9.6") && tn.pin("CN5.6") && tn.mcus == QStringList{"u0"},
              "la tarjeta de la Nucleo: sus pines CN9.6, CN5.6..., y su u0");
    comprueba(tn.tam.width() > 50 && tn.tam.height() > 50, "con su tamaño en mm");
    const QRectF cn = caja_placa(*s.placa("N"), tn);
    comprueba(cn.topLeft() == QPointF(0, 0) && std::abs(cn.width() - tn.tam.width()) < 1e-6,
              "la caja de N en el sistema: en (0, 0), sin girar");
    const Tarjeta tt = lee_tarjeta(s.placa("T")->ruta);
    const QRectF ct = caja_placa(*s.placa("T"), tt);
    comprueba(std::abs(ct.left() - 200) < 1e-6 && std::abs(ct.top() - 2) < 1e-6 &&
                  std::abs(ct.width() - tt.tam.height()) < 1e-6,
              "la de T, girada 90: en (200, 2), con el ancho de su alto");
    s.placa("S")->pos += QPointF(10, 0);
    s.hilos.removeAt(1);                                 // S/P1.VCC
    s.hilos.push_back({"S/P1.VCC", "N/CN7.18"});         // al 5V del morpho
    s.ocultas.insert("hilo K/P1.CLK N/CN9.3");
    s.mcu("N/u0")->pon("firmware", "otro.bin");
    s.rutas.push_back({"hilo S/P1.PWM N/CN9.6", false, {150, 20}});
    const QString editado = texto_sistema(s, placas);
    comprueba(editado.contains("<placa id=\"S\" fichero=\"servo_sg90.xml\" x=\"150\" y=\"0\"/>"),
              "S, movida: solo su x");
    comprueba(!editado.contains("b=\"N/CN6.5\"") && editado.contains("<hilo a=\"S/P1.VCC\" b=\"N/CN7.18\"/>"),
              "el hilo de VCC: fuera el viejo, y el nuevo con los demás");
    comprueba(editado.contains("firmware=\"otro.bin\""), "el firmware");
    comprueba(editado.contains("<ruta linea=\"hilo S/P1.PWM N/CN9.6\" eje=\"v\" codos=\"150 20\"/>"), "la ruta");
    comprueba(editado.contains("<build version=\"1\">") &&
                  editado.contains("<linea linea=\"hilo K/P1.CLK N/CN9.3\" visible=\"no\"/>"),
              "y el <build>, con la línea oculta");
    comprueba(editado.contains("UNA NUCLEO-F446RE CON UN SERVO") && editado.contains("<!-- D2,  PA10 -->") &&
                  editado.contains("<!-- El encoder -->"),
              "los comentarios, donde estaban");
    comprueba(!editado.contains("<!-- +5V, el del USB -->"), "menos el del hilo que se ha quitado");
    {
        const Sistema r = lee_sistema(editado, placas);
        comprueba(r.placas == s.placas && r.mcus == s.mcus && r.rutas == s.rutas && r.ocultas == s.ocultas &&
                      r.hilos.size() == s.hilos.size(),
                  "leído otra vez, es lo editado");
        comprueba(texto_sistema(r, placas) == editado, "y escrito sin cambios, los mismos bytes");
        Sistema q = r;
        q.ocultas.clear();
        comprueba(!texto_sistema(q, placas).contains("<build"), "sin líneas ocultas, sin <build>");
    }
    if (!sim.isEmpty()) {
        const QString r = tmp.path() + "/editado.xml";
        escribe(r, texto_sistema(s, tmp.path(), true));
        const Validacion v = valida_fichero(sim, r);
        if (!comprueba(v.valida, "mcu-sim valida el editado (una copia con rutas absolutas)"))
            std::printf("%s\n", qPrintable(v.texto()));
    }

    std::printf("== renombrar y quitar\n");
    {
        Sistema q = lee_sistema(original, placas);
        q.rutas.push_back({"hilo S/P1.PWM N/CN9.6", true, {150}});
        q.renombra("S", "SV");
        comprueba(q.placa("SV") && q.hilos[0].a == "SV/P1.PWM" && q.rutas.back().linea == "hilo SV/P1.PWM N/CN9.6",
                  "renombrar S: sus hilos y sus rutas");
        q.quita_placa("SV");
        comprueba(!q.placa("SV") && q.hilos.size() == 13 && q.rutas.isEmpty(), "quitarla: sus hilos y sus rutas");
        comprueba(motivo_id_placa(q, "N").size() > 0 && motivo_id_placa(q, "A/B").size() > 0 &&
                      motivo_id_placa(q, "X2").isEmpty(),
                  "los ids: ni repetidos ni con «/»");
    }

    std::printf("== rehecho desde cero: el mismo netlist\n");
    {
        const Sistema o = lee_sistema(original, placas);
        Sistema nuevo;
        nuevo.nombre = "servo-rehecho";
        for (const PlacaSis& p : o.placas) {
            PlacaSis q;
            q.id = p.id;
            q.ruta = p.ruta;
            q.con_sitio = true;
            q.pos = p.pos;
            q.giro = p.giro;
            nuevo.placas << q;
        }
        for (const HiloSis& h : o.hilos) nuevo.hilos << h;
        nuevo.mcus = o.mcus;
        const QString carpeta = tmp.path() + "/otra/carpeta";
        QDir().mkpath(carpeta);
        nuevo.carpeta = carpeta;
        const QString t = texto_sistema(nuevo, carpeta);
        comprueba(t.contains("<sistema nombre=\"servo-rehecho\">") &&
                      t.contains("fichero=\"" + mcusim::ruta_relativa(carpeta, placas + "/servo_sg90.xml") + "\""),
                  "uno nuevo, con los ficheros relativos a su carpeta");
        comprueba(t.count("<hilo ") == 16 && t.count("<placa id=\"") == 4, "sus 4 placas y sus 16 hilos");
        const QString r = carpeta + "/servo.xml";
        escribe(r, t);
        const Sistema l = lee_sistema(t, carpeta);
        comprueba(l.placa("S") && QFileInfo(l.placa("S")->ruta) == QFileInfo(placas + "/servo_sg90.xml"),
                  "y leído otra vez, sus placas están donde estaban");
        if (!sim.isEmpty()) {
            const Validacion a = valida_fichero(sim, placas + "/nucleo_f446re_servo.xml", 60000, true);
            const Validacion b = valida_fichero(sim, r, 60000, true);
            comprueba(b.valida, "mcu-sim lo valida");
            if (!comprueba(!a.redes.isEmpty() && a.redes == b.redes,
                           "y da el mismo netlist que el original (" + std::to_string(a.redes.size()) + " nodos)"))
                std::printf("%s\n", qPrintable(b.texto()));
        }
    }
    return prueba::resultado();
}
