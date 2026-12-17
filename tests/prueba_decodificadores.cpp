// =============================================================================
// prueba_decodificadores.cpp — UART, SPI e I²C en lo capturado (fase F)
//
// doc/analisis_analizador_logico.md de mcu-sim, §17: los decodificadores
// (`decodificadores.h`) sobre registros hechos a mano, su fila en el visor, la
// pestaña y, con MCU_SIM y MCU_SIM_SRC, contra el mcu-sim de verdad con
// placas/protocolos_f407.xml y tres firmwares de verdad.
//
//   D1  lo que se escribe: los tres tipos con sus opciones, lo que no se
//       entiende, y texto() que lee lee();
//   D2  UART: «Hola!» a 1 Mbaud 8N1, cada byte en su instante; 7E1 con una
//       paridad mal, 8N2 con un bit de parada a 0, la línea invertida y MSB
//       primero; un pico que no es un arranque; y los baudios sugeridos;
//   D3  incremental: lo mismo llegando a trozos que cortan bytes por la
//       mitad da las mismas tramas, sin repetir ni perder ninguna;
//   D4  SPI en los cuatro modos, con MOSI y MISO, LSB primero, 12 bits, y con
//       CS: la palabra a medias cuando CS se suelta se tira;
//   D5  I²C: START, la dirección 0x50 W con ACK, el puntero y los datos,
//       START repetido, 0x50 R, un byte con NACK y STOP; también a trozos;
//   D6  sin las sondas, o con una analógica: el error;
//   D7  el visor: la fila de cada decodificador, una caja por byte con su
//       valor, roja con un error; la barra donde hay más bytes que píxeles;
//       el cursor que se pega al borde de una trama;
//   D8  la pestaña: «Decodificar», las sondas que faltan añadidas, las
//       medidas de la fila elegida, «Quitar», exportar a CSV y la ventana que
//       los recuerda por placa;
//   D9  con MCU_SIM: vcp_demo por la USART2 -lo mismo que el T_SERIE del
//       puente-, spi_demo -«SPI-CMSI» por MOSI y cada byte negado por MISO- e
//       i2c_demo -la escritura de «I2C!» en la EEPROM 0x50 y la relectura con
//       START repetido-.
// =============================================================================
#include <QApplication>
#include <QImage>
#include <QJsonArray>
#include <QLineEdit>
#include <QMouseEvent>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <cmath>

#include "analizador.h"
#include "comun.h"
#include "decodificadores.h"
#include "historia_ondas.h"
#include "sesion.h"
#include "ventana_principal.h"
#include "visor_ondas.h"

using namespace mcusim;
using namespace mcusim::proto;
using namespace prueba;

namespace {
constexpr quint64 US = 1000000;   // 1 µs en ps

// Una línea digital hecha de niveles: añade un registro solo si cambia
struct Linea {
    quint32 k;
    int ultimo = -1;
    std::vector<Cambio> r;
    void pon(double t, int b)
    {
        if (b == ultimo) return;
        r.push_back(Cambio{quint64(std::llround(t)), k, quint8(b ? CC_1 : CC_0), b ? 1.f : 0.f});
        ultimo = b;
    }
};

// Bytes por UART desde t0: reposo alto, arranque, datos, paridad y parada
void uart(Linea& l, double t0, double baud, const QByteArray& bytes, int bits = 8, char paridad = 'N',
          int parada = 1, bool inv = false, bool msb = false, double hueco = 0)
{
    const double T = 1e12 / baud;
    double t = t0;
    auto pon = [&](int b) {
        l.pon(t, inv ? 1 - b : b);
        t += T;
    };
    l.pon(t0 - T, inv ? 0 : 1);
    for (char c : bytes) {
        const int v = quint8(c);
        pon(0);
        int unos = 0;
        for (int i = 0; i < bits; ++i) {
            const int b = msb ? (v >> (bits - 1 - i)) & 1 : (v >> i) & 1;
            unos += b;
            pon(b);
        }
        if (paridad == 'E') pon(unos % 2);
        if (paridad == 'O') pon(1 - unos % 2);
        for (int i = 0; i < parada; ++i) pon(1);
        t += hueco;
    }
    l.pon(t, inv ? 0 : 1);
}

std::vector<Cambio> junta(std::initializer_list<const Linea*> ls)
{
    std::vector<Cambio> r;
    for (const Linea* l : ls) r.insert(r.end(), l->r.begin(), l->r.end());
    std::stable_sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
    return r;
}

QString texto_de(const QVector<Trama>& f)
{
    QString s;
    for (const Trama& t : f) s += QChar(t.valor);
    return s;
}

QVector<Trama> decodifica_todo(const HistoriaOndas& h, const QString& d, QString* e = nullptr, int fila = 0)
{
    Decodificador dd;
    Decodificador::lee(d, dd, e);
    QVector<QVector<Trama>> f;
    double r;
    decodifica(h, dd, double(h.t_inicio()), double(h.t_hasta()), f, r, e);
    return f.value(fila);
}

QColor pixel(const QImage& im, double x, double y) { return im.pixelColor(int(x), int(y)); }
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // -------------------------------------------------------------------------
    std::printf("D1 Lo que se escribe\n");
    {
        Decodificador d;
        QString e;
        const bool u = Decodificador::lee("uart rx=PA2 baud=9600 7E2 inv msb ver=ascii", d, &e);
        comprueba(u && d.tipo == Decodificador::UART && d.rx == "PA2" && d.baudios == 9600 && d.bits == 7 &&
                      d.paridad == 'E' && d.parada == 2 && d.invertida && d.msb && d.ver == Decodificador::ASCII,
                  "uart rx=PA2 baud=9600 7E2 inv msb ver=ascii");
        Decodificador d2;
        comprueba(Decodificador::lee(d.texto(), d2) && d2.texto() == d.texto() && d.texto().startsWith("uart rx=PA2"),
                  "y texto() lo escribe como se lee: " + d.texto().toStdString());
        const bool s = Decodificador::lee("spi sclk=SCK mosi=MOSI miso=MISO cs=CS modo=3 bits=12 lsb csalto", d, &e);
        comprueba(s && d.tipo == Decodificador::SPI && d.sclk == "SCK" && d.cs == "CS" && d.modo == 3 && d.bits == 12 &&
                      !d.msb && d.cs_alto && d.filas() == QStringList({"spi MOSI MOSI", "spi MISO MISO"}),
                  "spi con todo, y sus dos filas");
        comprueba(Decodificador::lee("i2c scl=PB6 sda=PB7", d, &e) && d.tipo == Decodificador::I2C &&
                      d.filas() == QStringList{"i2c PB6/PB7"} && d.sondas() == QStringList({"PB6", "PB7"}),
                  "i2c scl=PB6 sda=PB7");
        comprueba(Decodificador::lee("uart PA9", d, &e) && d.rx == "PA9" && d.baudios == 115200 && d.bits == 8 &&
                      d.paridad == 'N', "uart PA9: 115200 8N1 por omision");
        QString e1, e2, e3, e4, e5, e6;
        comprueba(!Decodificador::lee("can rx=PA2", d, &e1) && e1.contains("uart, spi o i2c") &&
                      !Decodificador::lee("uart baud=9600", d, &e2) && e2.contains("rx=") &&
                      !Decodificador::lee("spi sclk=A modo=7 mosi=B", d, &e3) && e3.contains("modo") &&
                      !Decodificador::lee("i2c scl=A", d, &e4) && e4.contains("sda") &&
                      !Decodificador::lee("uart rx=A baud=rapido", d, &e5) && e5.contains("baudios") &&
                      !Decodificador::lee("uart rx=A ver=octal", d, &e6) && e6.contains("ver"),
                  "lo que no se entiende, con por que");
    }

    // -------------------------------------------------------------------------
    std::printf("D2 UART\n");
    {
        HistoriaOndas h;
        h.empieza(1, {"tx", "t7", "t2", "ti", "tm"});
        Linea tx{0}, t7{1}, t2{2}, ti{3}, tm{4};
        for (Linea* l : {&tx, &t7, &t2, &tm}) l->pon(0, 1);
        ti.pon(0, 0);
        uart(tx, 10 * US, 1e6, "Hola!", 8, 'N', 1, false, false, 3 * US);
        // «a» con su paridad par; «b», con la impar: leída como 7E1, mal
        uart(t7, 10 * US, 1e6, "a", 7, 'E');
        uart(t7, 20 * US, 1e6, "b", 7, 'O');
        uart(t2, 10 * US, 1e6, "Z", 8, 'N', 2);
        // El segundo bit de parada a 0: un error de trama
        t2.r.push_back(Cambio{10 * US + 10 * US, 2, CC_0, 0});
        t2.r.push_back(Cambio{10 * US + 11 * US, 2, CC_1, 1});
        uart(ti, 10 * US, 1e6, "Inv", 8, 'N', 1, true);
        uart(tm, 10 * US, 1e6, "M", 8, 'N', 1, false, true);
        // Un pico de 100 ns en tx antes de todo: no es un arranque
        tx.r.insert(tx.r.begin() + 1, Cambio{2 * US, 0, CC_0, 0});
        tx.r.insert(tx.r.begin() + 2, Cambio{2 * US + 100000, 0, CC_1, 1});
        h.anade(1, 0, 200 * US, 0, 0, junta({&tx, &t7, &t2, &ti, &tm}));
        const QVector<Trama> f = decodifica_todo(h, "uart rx=tx baud=1000000");
        comprueba(texto_de(f) == "Hola!" && f.size() == 5 && f[0].t0 == 10 * US && f[0].t1 == 20 * US &&
                      f[1].t0 == 23 * US && !f[0].error(),
                  "«Hola!» a 1 Mbaud 8N1: cinco tramas, la primera de 10 a 20 us y la segunda en 23 us; "
                  "el pico de 100 ns, nada");
        const QVector<Trama> f7 = decodifica_todo(h, "uart rx=t7 baud=1000000 7E1");
        comprueba(f7.size() == 2 && f7[0].valor == 'a' && !f7[0].error_paridad && f7[1].valor == 'b' &&
                      f7[1].error_paridad,
                  "7E1: «a» bien, y «b» con la paridad mal");
        const QVector<Trama> f2 = decodifica_todo(h, "uart rx=t2 baud=1000000 8N2");
        comprueba(f2.size() == 1 && f2[0].valor == 'Z' && f2[0].error_trama && !f2[0].error_paridad,
                  "8N2 con el segundo bit de parada a 0: error de trama");
        comprueba(texto_de(decodifica_todo(h, "uart rx=ti baud=1000000 inv")) == "Inv" &&
                      texto_de(decodifica_todo(h, "uart rx=ti baud=1000000")) != "Inv",
                  "la linea invertida, con inv; sin el, otra cosa");
        comprueba(texto_de(decodifica_todo(h, "uart rx=tm baud=1000000 msb")) == "M",
                  "MSB primero, con msb");
        Decodificador d;
        Decodificador::lee("uart rx=tx ver=ascii", d);
        Trama a;
        a.valor = 'A';
        Trama cr;
        cr.valor = '\r';
        Decodificador::lee("uart rx=tx", d);
        const QString hx = d.escribe(a);
        Decodificador::lee("uart rx=tx ver=bin", d);
        const QString bi = d.escribe(a);
        Decodificador::lee("uart rx=tx ver=dec", d);
        const QString de = d.escribe(a);
        Decodificador::lee("uart rx=tx ver=ascii", d);
        comprueba(hx == "0x41" && bi == "01000001" && de == "65" && d.escribe(a) == "'A'" && d.escribe(cr) == "\\r",
                  "como se ve: 0x41, 01000001, 65, 'A' y \\r");
        comprueba(sugiere_baudios(h, 0, 5 * US, 200 * US) == 1000000,
                  "los baudios que dicen sus pulsos (sin el pico): 1 000 000");
        const QVector<Trama> mal = decodifica_todo(h, "uart rx=tx baud=2400000");
        int errores = 0;
        for (const Trama& t : mal) errores += t.error();
        comprueba(texto_de(mal) != "Hola!" && errores > 0, "con los baudios mal, basura y errores");
    }

    // -------------------------------------------------------------------------
    std::printf("D3 UART a trozos\n");
    {
        Linea tx{0};
        const QByteArray msg = "En trozos que cortan los bytes por la mitad, nada se pierde ni se repite.";
        uart(tx, 5 * US, 1e6, msg, 8, 'N', 1, false, false, 1.5 * US);
        HistoriaOndas h;
        h.empieza(2, {"tx"});
        Decodificador d;
        Decodificador::lee("uart rx=tx baud=1000000", d);
        Decodificacion dc(d);
        const quint64 fin = tx.r.back().t_ps + 20 * US;
        // Trozos de 7,3 us: cortan casi todos los bytes
        const quint64 paso = 7300000;
        int trozos = 0;
        for (quint64 a = 0; a < fin; a += paso, ++trozos) {
            std::vector<Cambio> r;
            for (const Cambio& c : tx.r)
                if ((c.t_ps > a || (a == 0 && c.t_ps == 0)) && c.t_ps <= a + paso) r.push_back(c);
            h.anade(2, a, a + paso, 0, 0, r);
            dc.actualiza(h);
        }
        QString s = texto_de(dc.filas().value(0));
        comprueba(s == QString::fromLatin1(msg) && trozos > 100,
                  "en " + std::to_string(trozos) + " trozos: «" + s.left(30).toStdString() + "…», igual que de una vez");
        dc.olvida();
        h.empieza(3, {"tx"});
        dc.actualiza(h);
        comprueba(dc.n_tramas() == 0, "una captura nueva, sin tramas");
    }

    // -------------------------------------------------------------------------
    std::printf("D4 SPI\n");
    {
        // Un maestro que manda 0xA5, 0x3C y recibe 0x5A, 0xC3, en un modo
        auto genera = [](int modo, bool con_cs, int bits, bool lsb, quint32 m1, quint32 m2, quint32 s1, quint32 s2) {
            Linea ck{0}, mo{1}, mi{2}, cs{3};
            const int cpol = modo >> 1, cpha = modo & 1;
            const double T = 1 * US;   // 1 MHz
            double t = 2 * US;
            ck.pon(0, cpol);
            mo.pon(0, 0);
            mi.pon(0, 0);
            cs.pon(0, 1);
            if (con_cs) cs.pon(t - T, 0);
            for (auto par : {std::pair<quint32, quint32>{m1, s1}, {m2, s2}}) {
                for (int i = 0; i < bits; ++i) {
                    const int bm = lsb ? (par.first >> i) & 1 : (par.first >> (bits - 1 - i)) & 1;
                    const int bs = lsb ? (par.second >> i) & 1 : (par.second >> (bits - 1 - i)) & 1;
                    // CPHA 0: el dato antes del primer flanco, se lee en él;
                    // CPHA 1: el dato en el primer flanco, se lee en el segundo
                    if (cpha == 0) {
                        mo.pon(t, bm);
                        mi.pon(t, bs);
                        ck.pon(t + T / 2, 1 - cpol);
                        ck.pon(t + T, cpol);
                    } else {
                        ck.pon(t, 1 - cpol);
                        mo.pon(t + 1, bm);
                        mi.pon(t + 1, bs);
                        ck.pon(t + T / 2, cpol);
                    }
                    t += T;
                }
                t += 2 * T;
            }
            if (con_cs) cs.pon(t, 1);
            return junta({&ck, &mo, &mi, &cs});
        };
        bool todos = true;
        std::string que;
        for (int modo = 0; modo < 4; ++modo) {
            HistoriaOndas h;
            h.empieza(4, {"sck", "mosi", "miso", "cs"});
            h.anade(4, 0, 100 * US, 0, 0, genera(modo, false, 8, false, 0xA5, 0x3C, 0x5A, 0xC3));
            const QString d = QStringLiteral("spi sclk=sck mosi=mosi miso=miso modo=%1").arg(modo);
            const QVector<Trama> fm = decodifica_todo(h, d, nullptr, 0), fi = decodifica_todo(h, d, nullptr, 1);
            const bool ok = fm.size() == 2 && fm[0].valor == 0xA5 && fm[1].valor == 0x3C && fi.size() == 2 &&
                            fi[0].valor == 0x5A && fi[1].valor == 0xC3;
            todos = todos && ok;
            que += " " + std::to_string(modo) + (ok ? ":bien" : ":MAL");
        }
        comprueba(todos, "los cuatro modos: MOSI 0xA5 0x3C, MISO 0x5A 0xC3 -" + que);
        HistoriaOndas h;
        h.empieza(5, {"sck", "mosi", "miso", "cs"});
        h.anade(5, 0, 100 * US, 0, 0, genera(0, true, 12, true, 0xABC, 0x123, 0x456, 0x789));
        const QVector<Trama> f = decodifica_todo(h, "spi sclk=sck mosi=mosi miso=miso cs=cs bits=12 lsb");
        comprueba(f.size() == 2 && f[0].valor == 0xABC && f[1].valor == 0x123,
                  "12 bits LSB primero, con CS: 0xABC y 0x123");
        Decodificador dx;
        Decodificador::lee("spi sclk=sck mosi=mosi bits=12", dx);
        comprueba(dx.escribe(f[0]) == "0xABC", "y se escriben con sus tres cifras: 0xABC");
        // CS se suelta a mitad de la segunda palabra: se tira
        HistoriaOndas h2;
        h2.empieza(6, {"sck", "mosi", "miso", "cs"});
        std::vector<Cambio> r = genera(0, true, 8, false, 0xA5, 0x3C, 0x5A, 0xC3);
        std::vector<Cambio> r2;
        for (const Cambio& c : r)
            if (!(c.sonda == 3 && c.t_ps > 0)) r2.push_back(c);
        r2.push_back(Cambio{1 * US, 3, CC_0, 0});      // CS baja
        r2.push_back(Cambio{15 * US, 3, CC_1, 1});     // y sube a mitad de la segunda
        r2.push_back(Cambio{16 * US, 3, CC_0, 0});     // vuelve a bajar
        std::stable_sort(r2.begin(), r2.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
        h2.anade(6, 0, 100 * US, 0, 0, r2);
        const QVector<Trama> g = decodifica_todo(h2, "spi sclk=sck mosi=mosi cs=cs");
        comprueba(g.size() == 1 && g[0].valor == 0xA5,
                  "con CS que se suelta a medias: la primera, 0xA5, y la segunda se tira (lo que queda no "
                  "llega a 8 bits)");
        // A trozos
        Decodificador ds;
        Decodificador::lee("spi sclk=sck mosi=mosi miso=miso modo=1", ds);
        Decodificacion dc(ds);
        HistoriaOndas h3;
        h3.empieza(7, {"sck", "mosi", "miso", "cs"});
        const std::vector<Cambio> rr = genera(1, false, 8, false, 0xA5, 0x3C, 0x5A, 0xC3);
        for (quint64 a = 0; a < 40 * US; a += 1700000) {
            std::vector<Cambio> x;
            for (const Cambio& c : rr)
                if ((c.t_ps > a || (a == 0 && c.t_ps == 0)) && c.t_ps <= a + 1700000) x.push_back(c);
            h3.anade(7, a, a + 1700000, 0, 0, x);
            dc.actualiza(h3);
        }
        comprueba(dc.filas().value(0).size() == 2 && dc.filas()[0][0].valor == 0xA5 && dc.filas()[0][1].valor == 0x3C &&
                      dc.filas()[1][1].valor == 0xC3,
                  "en modo 1 y a trozos de 1,7 us, las mismas dos palabras");
    }

    // -------------------------------------------------------------------------
    std::printf("D5 I2C\n");
    {
        Linea scl{0}, sda{1};
        const double T = 10 * US;   // 100 kHz
        double t = 5 * US;
        scl.pon(0, 1);
        sda.pon(0, 1);
        auto start = [&] {
            // SDA arriba con SCL bajo; SCL sube; SDA baja con SCL alto: START
            sda.pon(t, 1);
            scl.pon(t + T / 4, 1);
            sda.pon(t + T / 2, 0);
            scl.pon(t + 3 * T / 4, 0);
            t += T;
        };
        auto byte = [&](int v, int ack) {
            for (int i = 0; i < 9; ++i) {
                const int b = i < 8 ? (v >> (7 - i)) & 1 : ack;
                sda.pon(t, b);
                scl.pon(t + T / 4, 1);
                scl.pon(t + 3 * T / 4, 0);
                t += T;
            }
        };
        auto stop = [&] {
            sda.pon(t, 0);
            scl.pon(t + T / 4, 1);
            sda.pon(t + T / 2, 1);
            t += T;
        };
        start();
        byte(0xA0, 0);           // 0x50 W, ACK
        byte(0x28, 0);
        byte('I', 0);
        start();                 // START repetido
        byte(0xA1, 0);           // 0x50 R
        byte('2', 1);            // NACK: el último
        stop();
        const quint64 fin = quint64(t) + 10 * US;
        HistoriaOndas h;
        h.empieza(8, {"scl", "sda"});
        h.anade(8, 0, fin, 0, 0, junta({&scl, &sda}));
        const QVector<Trama> f = decodifica_todo(h, "i2c scl=scl sda=sda");
        Decodificador d;
        Decodificador::lee("i2c scl=scl sda=sda", d);
        QStringList l;
        for (const Trama& x : f) l << d.escribe(x);
        const QString s = l.join(" ");
        comprueba(s == "S 0x50 W A 0x28 A 0x49 A Sr 0x50 R A 0x32 N P",
                  "START, 0x50 W, el puntero, un dato, START repetido, 0x50 R, un byte con NACK y STOP: " +
                      s.toStdString());
        comprueba(f.size() == 8 && f[1].tipo == Trama::DIRECCION && !f[1].leer && f[5].leer && f[6].error() &&
                      !f[2].error(),
                  "la direccion con su R/W; el NACK, marcado");
        // A trozos
        Decodificacion dc(d);
        HistoriaOndas h2;
        h2.empieza(9, {"scl", "sda"});
        const std::vector<Cambio> rr = junta({&scl, &sda});
        int n = 0;
        for (quint64 a = 0; a < fin; a += 13 * US, ++n) {
            std::vector<Cambio> x;
            for (const Cambio& c : rr)
                if ((c.t_ps > a || (a == 0 && c.t_ps == 0)) && c.t_ps <= a + 13 * US) x.push_back(c);
            h2.anade(9, a, a + 13 * US, 0, 0, x);
            dc.actualiza(h2);
        }
        QStringList l2;
        for (const Trama& x : dc.filas().value(0)) l2 << d.escribe(x);
        comprueba(l2.join(" ") == s, "a trozos de 13 us (" + std::to_string(n) + "), lo mismo");
        const QString csv = dc.csv();
        comprueba(csv.startsWith("fila;t0_ps;t1_ps;tipo;valor;texto;error\n") &&
                      csv.contains(";direccion;80;0x50 W A;0\n") && csv.contains(";dato;50;0x32 N;1\n") &&
                      csv.count('\n') == 9,
                  "en CSV: la cabecera y una linea por trama, con su error");
    }

    // -------------------------------------------------------------------------
    std::printf("D6 Sin las sondas\n");
    {
        HistoriaOndas h;
        h.empieza(10, {"tx", "v:analogica"});
        h.anade(10, 0, 10 * US, 0, 0, {Cambio{0, 0, CC_1, 1}, Cambio{0, 1, CC_ANALOGICA, 1.f}});
        QString e1, e2;
        decodifica_todo(h, "uart rx=nada", &e1);
        decodifica_todo(h, "uart rx=v", &e2);
        Decodificador d;
        Decodificador::lee("i2c scl=tx sda=nada", d);
        Decodificacion dc(d);
        comprueba(e1.contains("«nada» no se captura") && e2.contains("analogica") && !dc.actualiza(h) &&
                      dc.error().contains("nada"),
                  "una sonda que no se captura, o analogica: el error dice cual");
    }

    // -------------------------------------------------------------------------
    std::printf("D7 El visor\n");
    {
        HistoriaOndas h;
        h.empieza(11, {"tx", "rx"});
        Linea tx{0}, rx{1};
        uart(tx, 10 * US, 1e6, "AB", 8, 'N', 1, false, false, 5 * US);
        uart(rx, 10 * US, 1e6, QByteArray(400, 'x'));   // 400 bytes seguidos: 4 ms
        // El segundo byte de tx con un error de trama: su bit de parada a 0
        const quint64 tp = 10 * US + 15 * US + 9 * US;
        tx.r.push_back(Cambio{tp, 0, CC_0, 0});
        tx.r.push_back(Cambio{tp + 800000, 0, CC_1, 1});
        h.anade(11, 0, 5000 * US, 0, 0, junta({&tx, &rx}));
        QVector<Decodificacion> dec;
        for (const char* t : {"uart rx=tx baud=1000000", "uart rx=rx baud=1000000 ver=ascii"}) {
            Decodificador d;
            Decodificador::lee(t, d);
            dec.append(Decodificacion(d));
            dec.last().actualiza(h);
        }
        VisorOndas v;
        v.resize(VisorOndas::ANCHO_NOMBRES + 600, 260);
        v.pon_historia(&h);
        v.pon_decodificaciones(&dec);
        v.pon_seguir(false);
        v.pon_vista(5 * US, 45 * US);
        const QRect f2 = v.fila(2), f3 = v.fila(3);
        int i, f;
        comprueba(v.n_filas() == 4 && f2.height() == VisorOndas::ALTO_DECODIFICADA && f2.top() == v.fila(1).bottom() + 1 &&
                      v.fila_decodificada(3, i, f) && i == 1 && f == 0 && !v.fila_decodificada(1, i, f) &&
                      v.tramas(2) && v.tramas(2)->size() == 2,
                  "dos sondas y, debajo, una fila por decodificador");
        const QImage im = v.grab().toImage();
        // El color de cada caja, junto a su punta izquierda: el texto va
        // centrado y solo se escribe si cabe entre las dos puntas, asi que ahi
        // no llega nunca, sea cual sea la fuente. (En el centro de la caja si
        // llegaba: con la plataforma offscreen de Windows, sin fuentes, el
        // texto sale mas ancho y tapaba el punto que se miraba.)
        const QColor caja = pixel(im, v.x_de(10 * US) + 3, f2.center().y());
        const QColor roja = pixel(im, v.x_de(25 * US) + 3, f2.center().y());
        const QColor fondo = pixel(im, v.x_de(22 * US), f2.center().y());
        comprueba(caja.blue() > 230 && caja.red() > 180 && caja.red() < 215 && roja.red() > 230 && roja.green() < 200 &&
                      fondo == v.palette().color(QPalette::Base),
                  "una caja azul clara por byte, roja la del error, y entre medias nada: " +
                      caja.name().toStdString() + " " + roja.name().toStdString() + " " +
                      fondo.name().toStdString());
        v.pon_vista(0, 4200 * US);
        const QImage im2 = v.grab().toImage();
        int llenos = 0;
        for (int x = int(v.x_de(100 * US)); x < int(v.x_de(3900 * US)); x += 7)
            if (pixel(im2, x, f3.center().y()) != v.palette().color(QPalette::Base)) ++llenos;
        comprueba(llenos > 70, "400 bytes en 4 ms, en 600 pixeles: una barra seguida");
        v.pon_vista(5 * US, 45 * US);
        // Un clic cerca del final de la primera trama: el cursor se pega a él
        const QPoint pt(int(v.x_de(20 * US + 300000)), f2.center().y());
        QMouseEvent pr(QEvent::MouseButtonPress, QPointF(pt), QPointF(v.mapToGlobal(pt)), Qt::LeftButton, Qt::LeftButton,
                       Qt::NoModifier);
        QMouseEvent su(QEvent::MouseButtonRelease, QPointF(pt), QPointF(v.mapToGlobal(pt)), Qt::LeftButton,
                       Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&v, &pr);
        QCoreApplication::sendEvent(&v, &su);
        comprueba(v.cursor_a() == 20 * US && v.elegida() == 2,
                  "un clic al lado del final de la primera trama: el cursor A, pegado a su borde (20 us)");
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS"))
            v.grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/visor_decodificado.png");
    }

    // -------------------------------------------------------------------------
    std::printf("D8 La pestana\n");
    {
        Analizador an;
        an.resize(1000, 500);
        an.pon_sondas({"tx"});
        an.empieza(12);
        QStringList guardadas, sondas;
        QObject::connect(&an, &Analizador::cambian_decodificadores, [&](const QStringList& l) { guardadas = l; });
        QObject::connect(&an, &Analizador::cambian_sondas, [&](const QStringList& l, bool) { sondas = l; });
        auto* linea = an.findChild<QLineEdit*>("decodificador");
        auto* boton = an.findChild<QPushButton*>("decodificar");
        if (linea) linea->setText("i2c scl=PB6 sda=PB7");
        if (boton) boton->click();
        comprueba(linea && linea->text().isEmpty() && an.decodificadores() == QStringList{"i2c id=i2c1 scl=PB6 sda=PB7"} &&
                      guardadas == an.decodificadores() && sondas == QStringList({"tx", "PB6", "PB7"}),
                  "«Decodificar»: el i2c, con su id, i2c1, y sus dos sondas añadidas a la lista");
        QString e;
        comprueba(!an.anade_decodificador("i2c scl=PB6 sda=PB7", &e) && e.contains("ya esta") &&
                      !an.anade_decodificador("uart", &e),
                  "el mismo dos veces, o uno que no se entiende, no");
        an.pon_sondas({"tx"});
        an.pon_decodificadores({"uart rx=tx baud=1000000 ver=ascii"});
        an.empieza(13);
        Linea tx{0};
        uart(tx, 10 * US, 1e6, "Hola", 8, 'N', 1, false, false, 1 * US);
        an.llegan(13, 0, 30 * US, 0, 0, junta({&tx}));
        an.llegan(13, 30 * US, 100 * US, 0, 0, {});
        an.visor()->pon_seguir(false);
        an.visor()->pon_vista(0, 100 * US);
        an.visor()->elige(1);
        comprueba(an.medidas().contains("uart tx, en lo que se ve: 4 tramas: 'H' 'o' 'l' 'a'"),
                  "la fila del uart elegida: sus tramas en lo que se ve: " + an.medidas().toStdString());
        QTemporaryDir dir;
        const QString ruta = dir.filePath("tramas.csv");
        QFile fcsv(ruta);
        comprueba(an.exporta_tramas(ruta) && fcsv.open(QIODevice::ReadOnly) &&
                      QString::fromUtf8(fcsv.readAll()).count('\n') == 5,
                  "exportar las tramas: la cabecera y cuatro lineas");
        auto* quitar = [&]() -> QPushButton* {
            for (QPushButton* b : an.findChildren<QPushButton*>())
                if (b->text() == "Quitar") return b;
            return nullptr;
        }();
        if (quitar) quitar->click();
        comprueba(an.decodificadores().isEmpty() && an.sondas() == QStringList{"tx"},
                  "«Quitar» con su fila elegida: el decodificador, no la sonda");
        // En la ventana, por placa: los vuelve a poner con la misma placa
        Configuracion c;
        c.puerto = 0;
        c.decodificadores.insert("placa x", QJsonArray::fromStringList({"uart rx=PA2 baud=9600"}));
        comprueba(c.decodificadores.value("placa x").toArray().size() == 1, "y la configuracion los guarda por placa");
    }

    // -------------------------------------------------------------------------
    std::printf("D9 Contra mcu-sim, con placas/protocolos_f407.xml\n");
    const QString sim = qEnvironmentVariable("MCU_SIM"), src = qEnvironmentVariable("MCU_SIM_SRC");
    if (sim.isEmpty() || src.isEmpty()) {
        std::printf("  (sin MCU_SIM y MCU_SIM_SRC: se salta)\n");
        return resultado();
    }
    struct Caso {
        const char* fw;
        QStringList sondas, decs;
        const char* ms;
    };
    auto corre = [&](const Caso& caso, Analizador*& an, QByteArray* serie) {
        Configuracion c;
        c.puerto = 0;
        c.ritmo = QStringLiteral("libre");
        c.sondas.insert("placa protocolos-f407", QJsonArray::fromStringList(caso.sondas));
        c.decodificadores.insert("placa protocolos-f407", QJsonArray::fromStringList(caso.decs));
        auto* v = new VentanaPrincipal(c);
        v->resize(1200, 900);
        v->show();
        QProcess p;
        p.setWorkingDirectory(src);
        p.start(sim, {"placas/protocolos_f407.xml", QStringLiteral("verif/fw/%1/%1.bin").arg(caso.fw),
                      QStringLiteral("--ms=%1").arg(caso.ms), "--gui", v->destino_gui()});
        if (serie)
            QObject::connect(&v->sesion(), &Sesion::serie, [serie](quint16, quint64, const QByteArray& b) { *serie += b; });
        auto* arr = v->findChild<QPushButton*>("arrancar");
        espera([&] { return arr && arr->isEnabled(); }, 20000);
        an = v->analizador();
        if (arr) arr->click();
        espera([&] { return p.state() == QProcess::NotRunning; }, 60000);
        espera([] { return false; }, 200);
        return v;
    };
    {
        Analizador* an = nullptr;
        QByteArray serie;
        VentanaPrincipal* v = corre({"vcp_demo", {"PA2"}, {"uart rx=PA2 baud=115200 8N1 ver=ascii"}, "3"}, an, &serie);
        const QVector<Trama> f = an->decodificaciones().value(0).filas().value(0);
        QByteArray dec;
        int errores = 0;
        for (const Trama& t : f) {
            dec += char(t.valor);
            errores += t.error();
        }
        comprueba(!serie.isEmpty() && dec == serie && errores == 0,
                  "vcp_demo: lo decodificado en PA2 es lo que el puente mando en T_SERIE: «" +
                      QString::fromLatin1(dec).trimmed().toStdString() + "» (" + std::to_string(f.size()) + " bytes)");
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS") && !f.isEmpty()) {
            an->visor()->pon_seguir(false);
            an->visor()->pon_vista(f[0].t0 - 20 * US, f[0].t0 + 700 * US);
            an->visor()->elige(1);
            an->resize(1100, 420);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_uart.png");
        }
        delete v;
    }
    {
        Analizador* an = nullptr;
        VentanaPrincipal* v = corre({"spi_demo", {"PA5", "PA7", "PA6"},
                                     {"spi sclk=PA5 mosi=PA7 miso=PA6 modo=0 ver=ascii"}, "5"}, an, nullptr);
        const auto& fil = an->decodificaciones().value(0).filas();
        QByteArray mo, mi;
        for (const Trama& t : fil.value(0)) mo += char(t.valor);
        for (const Trama& t : fil.value(1)) mi += char(t.valor ^ 0xFF);
        comprueba(mo == "SPI-CMSI" && mi == "SPI-CMSI",
                  "spi_demo: MOSI dice «" + mo.toStdString() + "» y MISO, cada byte negado (negado otra vez: «" +
                      mi.toStdString() + "»)");
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS") && !fil.value(0).isEmpty()) {
            an->visor()->pon_seguir(false);
            an->visor()->pon_vista(fil[0][0].t0 - 2 * US, fil[0][1].t1 + 2 * US);
            an->resize(1100, 420);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_spi.png");
        }
        delete v;
    }
    {
        Analizador* an = nullptr;
        VentanaPrincipal* v = corre({"i2c_demo", {"PB6", "PB7"}, {"i2c scl=PB6 sda=PB7"}, "5"}, an, nullptr);
        const Decodificacion& dc = an->decodificaciones().value(0);
        QStringList l;
        for (const Trama& t : dc.filas().value(0)) l << dc.decodificador().escribe(t);
        const QString s = l.join(" ");
        // La escritura: dirección, puntero y los cuatro bytes; la relectura:
        // dirección y puntero, START repetido, dirección en lectura y cuatro
        // bytes, el último con NACK
        const QString esperado = "S 0x50 W A 0x28 A 0x49 A 0x32 A 0x43 A 0x21 A P";
        const QString lectura = "S 0x50 W A 0x28 A Sr 0x50 R A 0x49 A 0x32 A 0x43 A 0x21 N P";
        comprueba(s.startsWith(esperado) && s.endsWith(lectura),
                  "i2c_demo: «I2C!» escrito en 0x28 de la EEPROM 0x50, y releido con START repetido: " + s.toStdString());
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS") && !dc.filas().value(0).isEmpty()) {
            const auto& f = dc.filas()[0];
            an->visor()->pon_seguir(false);
            an->visor()->pon_vista(f[0].t0 - 5 * US, f[0].t0 + 700 * US);
            an->resize(1100, 420);
            an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_i2c.png");
        }
        delete v;
    }
    return resultado();
}
