// =============================================================================
// prueba_superiores.cpp — El segundo nivel: Modbus, registros y ST7735S
//
// doc/analisis_analizador_logico.md de mcu-sim, §19: los decodificadores que
// leen otro decodificador (`decodificadores_superiores.cpp`) sobre registros
// hechos a mano, su fila en el visor, la pestaña y, con MCU_SIM y
// MCU_SIM_SRC, contra el mcu-sim de verdad con placas/nucleo_f446re_tft.xml.
//
//   S1  lo que se escribe: id=, de=, las opciones de cada uno, lo que no se
//       entiende y texto() que lee lee();
//   S2  Modbus RTU a 19200 baudios: una petición 03, su respuesta, una
//       escritura 06, una excepción y un CRC mal; el CRC-16 de la norma;
//   S3  Modbus a trozos: los mismos mensajes, y el último abierto hasta que
//       llega su silencio;
//   S4  registros sobre SPI con D/C: cada orden con sus datos;
//   S5  registros sobre SPI sin D/C, con CS y el bit 7 para leer: una
//       escritura y una lectura -el valor, por MISO-, y valores de 16 bits;
//   S6  registros sobre I²C: una escritura y una lectura con START repetido;
//   S7  ST7735S sobre registros sobre SPI: SWRESET, SLPOUT, COLMOD, MADCTL,
//       CASET, RASET, RAMWR y DISPON, con lo que dibuja; y a trozos, igual;
//   S8  el visor y la pestaña: la fila de cada uno, sus cajas, las medidas;
//       el de abajo, obligatorio; al quitarlo se van los de encima;
//   S9  con MCU_SIM: tft_demo en la Nucleo-F446RE con la TFT, con los tres
//       decodificadores del <analizador> del sistema.
// =============================================================================
#include <QApplication>
#include <QImage>
#include <QJsonArray>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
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

std::vector<Cambio> junta(std::initializer_list<const Linea*> ls)
{
    std::vector<Cambio> r;
    for (const Linea* l : ls) r.insert(r.end(), l->r.begin(), l->r.end());
    std::stable_sort(r.begin(), r.end(), [](const Cambio& a, const Cambio& b) { return a.t_ps < b.t_ps; });
    return r;
}

// Bytes por UART 8N1 desde t; devuelve el final
double uart(Linea& l, double t, double baud, const QByteArray& b)
{
    const double T = 1e12 / baud;
    l.pon(t - T, 1);
    for (char c : b) {
        l.pon(t, 0);
        t += T;
        for (int i = 0; i < 8; ++i) {
            l.pon(t, (quint8(c) >> i) & 1);
            t += T;
        }
        l.pon(t, 1);
        t += T;
    }
    return t;
}

QByteArray con_crc(QByteArray b)
{
    const quint16 c = crc_modbus(reinterpret_cast<const quint8*>(b.constData()), b.size());
    b += char(c & 0xFF);
    b += char(c >> 8);
    return b;
}

// Una pila de decodificadores: el primero sobre las sondas, los demás encima
struct Pila {
    QVector<Decodificacion> d;
    explicit Pila(const QStringList& l)
    {
        for (const QString& t : l) {
            Decodificador x;
            QString e;
            if (!Decodificador::lee(t, x, &e)) std::printf("  (no se entiende «%s»: %s)\n", qPrintable(t), qPrintable(e));
            d << Decodificacion(x);
        }
    }
    void actualiza(const HistoriaOndas& h)
    {
        for (Decodificacion& x : d) x.actualiza(h, &d);
    }
    QStringList titulos(int i) const
    {
        QStringList l;
        for (const Paquete& m : d[i].mensajes()) l << m.titulo;
        return l;
    }
};

// SPI modo 0, MSB primero, 1 MHz; con D/C (-1, sin) por byte y CS por grupo
struct Spi {
    Linea ck{0}, mo{1}, mi{2}, cs{3}, dc{4};
    double t = 2 * US;
    const double T = 1 * US;
    Spi()
    {
        ck.pon(0, 0);
        mo.pon(0, 0);
        mi.pon(0, 0);
        cs.pon(0, 1);
        dc.pon(0, 1);
    }
    void byte(int m, int s = 0, int d = -1)
    {
        if (d >= 0) dc.pon(t - T / 4, d);
        for (int i = 0; i < 8; ++i) {
            mo.pon(t, (m >> (7 - i)) & 1);
            mi.pon(t, (s >> (7 - i)) & 1);
            ck.pon(t + T / 2, 1);
            ck.pon(t + T, 0);
            t += T;
        }
        t += T / 2;
    }
    // Un bit suelto, como el ciclo vacío de una lectura
    void bit(int b)
    {
        mo.pon(t, b);
        ck.pon(t + T / 2, 1);
        ck.pon(t + T, 0);
        t += T;
    }
    void baja() { cs.pon(t, 0); t += T; }
    void sube() { cs.pon(t, 1); t += 2 * T; }
    std::vector<Cambio> cambios() const { return junta({&ck, &mo, &mi, &cs, &dc}); }
};

// Una orden del ST7735S con sus parámetros, por SPI con D/C, con su CS
void orden(Spi& s, int c, const QVector<int>& p)
{
    s.baja();
    s.byte(c, 0, 0);
    for (int x : p) s.byte(x, 0, 1);
    s.sube();
}

QColor pixel(const QImage& im, double x, double y) { return im.pixelColor(int(x), int(y)); }
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // -------------------------------------------------------------------------
    std::printf("S1 Lo que se escribe\n");
    {
        Decodificador d;
        QString e;
        comprueba(Decodificador::lee("modbus id=mb de=uart1 gap=3.5", d, &e) && d.tipo == Decodificador::MODBUS &&
                      d.id == "mb" && d.de == "uart1" && d.gap == 3.5 && d.superior(),
                  "modbus id=mb de=uart1 gap=3.5");
        Decodificador d2;
        comprueba(Decodificador::lee(d.texto(), d2) && d2.texto() == d.texto() && d.texto() == "modbus id=mb de=uart1 gap=3.5",
                  "texto() lo vuelve a escribir: " + d.texto().toStdString());
        comprueba(Decodificador::lee("registros de=spi1 rw=no inc=bit6 valor=16 le", d, &e) && d.rw == "no" &&
                      d.inc_bit6 && d.valor == 16 && d.le && d.dc.isEmpty(),
                  "registros de=spi1 rw=no inc=bit6 valor=16 le");
        comprueba(Decodificador::lee("st7735s de=reg1", d, &e) && d.tipo == Decodificador::ST7735 &&
                      d.texto() == "st7735 de=reg1" && d.filas() == QStringList{QStringLiteral("st7735 ← reg1")},
                  "st7735s, que se escribe st7735, y su fila: «st7735 ← reg1»");
        comprueba(Decodificador::lee("uart id=uart1 rx=PA2 baud=9600", d, &e) && d.texto() == "uart id=uart1 rx=PA2 baud=9600 8N1" &&
                      d.filas() == QStringList{"uart1 PA2"},
                  "un uart con su id: en el texto y en el nombre de su fila");
        comprueba(!Decodificador::lee("modbus", d, &e) && e.contains("de=") &&
                      !Decodificador::lee("modbus de=x gap=0", d, &e) && !Decodificador::lee("registros de=x rw=bit5", d, &e) &&
                      !Decodificador::lee("registros de=x valor=12", d, &e) && !Decodificador::lee("modbus de=x dc=PC7", d, &e) &&
                      !Decodificador::lee("uart id=1x rx=PA2", d, &e) && !Decodificador::lee("can de=x", d, &e) &&
                      !Decodificador::lee("modbus id=a de=a", d, &e),
                  "sin de=, gap=0, rw=bit5, valor=12, un dc en un modbus, un id que no es palabra, un tipo que no "
                  "hay o leerse a si mismo: no");
        Decodificacion sola(d);
        Decodificador::lee("modbus de=nadie", d);
        Decodificacion x(d);
        HistoriaOndas h;
        h.empieza(1, {"a"});
        h.anade(1, 0, 10 * US, 0, 0, {Cambio{0, 0, CC_0, 0}});
        QVector<Decodificacion> v{x};
        comprueba(!v[0].actualiza(h, &v) && v[0].error().contains("id=nadie"), "sin el de abajo: el error lo dice");
        const quint8 ej[] = {0x01, 0x03, 0x00, 0x6B, 0x00, 0x03};
        comprueba(crc_modbus(ej, 6) == 0x1774, "el CRC de 01 03 00 6B 00 03 es 0x1774 (va 74 17)");
    }

    // -------------------------------------------------------------------------
    std::printf("S2 Modbus RTU\n");
    const double BAUD = 19200;
    Linea rx{0};
    double t = 100 * US;
    const double hueco = 10 * 1e12 / BAUD * 5;   // 5 caracteres de silencio
    t = uart(rx, t, BAUD, con_crc(QByteArray::fromHex("0103006B0003"))) + hueco;          // petición
    t = uart(rx, t, BAUD, con_crc(QByteArray::fromHex("010306022B00000064"))) + hueco;    // respuesta
    t = uart(rx, t, BAUD, con_crc(QByteArray::fromHex("110600010003"))) + hueco;          // escribe
    t = uart(rx, t, BAUD, con_crc(QByteArray::fromHex("018302"))) + hueco;                // excepción
    QByteArray mal = con_crc(QByteArray::fromHex("0110000100020400 0A0102"));
    mal[mal.size() - 1] = char(mal[mal.size() - 1] ^ 0x55);
    t = uart(rx, t, BAUD, mal) + hueco;
    const quint64 fin_mb = quint64(t) + 100 * US;
    {
        HistoriaOndas h;
        h.empieza(2, {"rx"});
        h.anade(2, 0, fin_mb, 0, 0, rx.r);
        Pila p({"uart id=uart1 rx=rx baud=19200", "modbus de=uart1"});
        p.actualiza(h);
        const QStringList l = p.titulos(1);
        comprueba(p.d[0].filas().value(0).size() == 8 + 11 + 8 + 5 + 13 && l.size() == 5,
                  "45 bytes en cinco tramas, por los silencios: " + std::to_string(l.size()));
        const QVector<Paquete>& m = p.d[1].mensajes();
        comprueba(l.value(0) == QStringLiteral("@1 03 Leer registros: 0x006B ×3") && m.value(0).clase == 1 &&
                      !m.value(0).error && m.value(0).campos.size() == 5 && m[0].campos[4].valor == "0x1774 bien",
                  "la peticion: «" + l.value(0).toStdString() + "», con sus cinco campos y el CRC bien");
        comprueba(l.value(1) == QStringLiteral("@1 03 Leer registros: → 022B 0000 0064") && m.value(1).clase == 2 &&
                      m.value(1).valores == QVector<quint32>({0x022B, 0, 0x64}),
                  "la respuesta: «" + l.value(1).toStdString() + "», con sus tres valores");
        comprueba(l.value(2).startsWith("@17 06 Escribir registro: 0x0001 = 0x0003") && m.value(2).reg == 1,
                  "la escritura: «" + l.value(2).toStdString() + "»");
        comprueba(l.value(3) == "@1 03 Leer registros: excepcion 2: direccion ilegal" && m.value(3).clase == 2,
                  "la excepcion: «" + l.value(3).toStdString() + "»");
        comprueba(m.value(4).error && l.value(4).endsWith("(CRC mal)") && m[4].campos.last().error &&
                      l.value(4).contains(QStringLiteral("0x0001 ×2 = 000A 0102")),
                  "un 16 con el CRC mal: «" + l.value(4).toStdString() + "»");
        const Trama& b0 = p.d[0].filas()[0][0];
        comprueba(m[0].t0 == b0.t0 && m[0].campos[0].t1 == b0.t1 && m[0].t1 == p.d[0].filas()[0][7].t1,
                  "cada mensaje y cada campo, en el tiempo de sus bytes");
        // Un silencio de 2 caracteres parte las tramas con gap=1.5
        Pila q({"uart id=u rx=rx baud=19200", "modbus de=u gap=6"});
        q.actualiza(h);
        comprueba(q.d[1].mensajes().size() == 1 && q.d[1].mensajes()[0].error,
                  "con gap=6 (mas que los silencios) todo es una trama, y el CRC no cuadra");
        comprueba(p.d[1].csv().count('\n') == 6 && p.d[1].csv().contains(";mensaje;"),
                  "el CSV: una linea por mensaje");
    }

    // -------------------------------------------------------------------------
    std::printf("S3 Modbus a trozos\n");
    {
        HistoriaOndas h;
        h.empieza(3, {"rx"});
        Pila p({"uart id=uart1 rx=rx baud=19200", "modbus de=uart1"});
        bool abierto_visto = false;
        const quint64 paso = 700 * US;
        for (quint64 a = 0; a < fin_mb; a += paso) {
            std::vector<Cambio> x;
            for (const Cambio& c : rx.r)
                if ((c.t_ps > a || (a == 0 && c.t_ps == 0)) && c.t_ps <= a + paso) x.push_back(c);
            h.anade(3, a, std::min(a + paso, fin_mb), 0, 0, x);
            p.actualiza(h);
            const auto& m = p.d[1].mensajes();
            if (!m.isEmpty() && m.last().abierto) abierto_visto = true;
            for (int i = 0; i + 1 < m.size(); ++i)
                if (m[i].abierto) abierto_visto = false;   // solo el último puede estar abierto
        }
        Pila todo({"uart id=uart1 rx=rx baud=19200", "modbus de=uart1"});
        HistoriaOndas h2;
        h2.empieza(4, {"rx"});
        h2.anade(4, 0, fin_mb, 0, 0, rx.r);
        todo.actualiza(h2);
        comprueba(p.titulos(1) == todo.titulos(1) && abierto_visto && !p.d[1].mensajes().last().abierto,
                  "a trozos de 700 us, los mismos cinco; el ultimo, abierto mientras no llega su silencio");
    }

    // -------------------------------------------------------------------------
    std::printf("S4 Registros sobre SPI con D/C\n");
    {
        Spi s;
        orden(s, 0x2A, {0, 2, 0, 0x7F});
        orden(s, 0x29, {});
        s.baja();
        s.byte(0x2C, 0, 0);   // sin soltar CS entre la orden y la siguiente
        s.byte(0xF8, 0, 1);
        s.byte(0x00, 0, 1);
        s.byte(0x3A, 0, 0);
        s.byte(0x05, 0, 1);
        s.sube();
        HistoriaOndas h;
        h.empieza(5, {"sck", "mosi", "miso", "cs", "dc"});
        h.anade(5, 0, quint64(s.t) + 10 * US, 0, 0, s.cambios());
        Pila p({"spi id=spi1 sclk=sck mosi=mosi cs=cs", "registros id=reg1 de=spi1 dc=dc"});
        p.actualiza(h);
        const QStringList l = p.titulos(1);
        comprueba(l == QStringList({QStringLiteral("W 0x2A ← 00 02 00 7F"), "W 0x29",
                                    QStringLiteral("W 0x2C ← F8 00"), QStringLiteral("W 0x3A ← 05")}),
                  "cada orden con sus datos, con CS o con la orden siguiente: " + l.join(" | ").toStdString());
        const auto& m = p.d[1].mensajes();
        comprueba(m.size() == 4 && m[0].reg == 0x2A && m[0].valores == QVector<quint32>({0, 2, 0, 0x7F}) && !m[0].abierto &&
                      !m[3].abierto,
                  "el registro y los valores, para el de encima; todos cerrados");
        Pila q({"spi id=spi1 sclk=sck mosi=mosi cs=cs", "registros de=spi1 dc=dc valor=16"});
        q.actualiza(h);
        comprueba(q.titulos(1).value(0) == QStringLiteral("W 0x2A ← 0002 007F"), "con valor=16: «W 0x2A ← 0002 007F»");
    }

    // -------------------------------------------------------------------------
    std::printf("S5 Registros sobre SPI con CS y el bit 7\n");
    {
        Spi s;
        s.baja();
        s.byte(0x20);
        s.byte(0x47);
        s.sube();
        s.baja();
        s.byte(0x8F, 0x00);
        s.byte(0x00, 0x33);
        s.sube();
        s.baja();
        s.byte(0xA8, 0);   // lee desde 0x28, dos bytes
        s.byte(0, 0x34);
        s.byte(0, 0x12);
        s.sube();
        HistoriaOndas h;
        h.empieza(6, {"sck", "mosi", "miso", "cs", "dc"});
        h.anade(6, 0, quint64(s.t) + 10 * US, 0, 0, s.cambios());
        Pila p({"spi id=s sclk=sck mosi=mosi miso=miso cs=cs", "registros de=s"});
        p.actualiza(h);
        const QStringList l = p.titulos(1);
        comprueba(l.size() == 3 && l[0] == QStringLiteral("W 0x20 ← 47") && l[1] == QStringLiteral("R 0x0F → 33") &&
                      l[2] == QStringLiteral("R 0x28 → 34 12"),
                  "una escritura, y dos lecturas con lo que dice MISO: " + l.join(" | ").toStdString());
        Pila q({"spi id=s sclk=sck mosi=mosi miso=miso cs=cs", "registros de=s valor=16 le"});
        q.actualiza(h);
        comprueba(q.d[1].mensajes().value(2).valores == QVector<quint32>({0x1234}), "16 bits little-endian: 0x1234");
        Pila r({"spi id=s sclk=sck mosi=mosi miso=miso cs=cs", "registros de=s rw=no"});
        r.actualiza(h);
        comprueba(r.titulos(1).value(1) == QStringLiteral("W 0x8F ← 00"), "con rw=no, todo escritura: 0x8F");
        // Sin CS ni D/C: no se sabe
        Pila x({"spi id=s sclk=sck mosi=mosi", "registros de=s"});
        x.actualiza(h);
        comprueba(!x.d[1].error().isEmpty(), "sin cs en el spi ni dc=: el error");
    }

    // -------------------------------------------------------------------------
    std::printf("S6 Registros sobre I2C\n");
    {
        Linea scl{0}, sda{1};
        const double T = 10 * US;
        double t = 5 * US;
        scl.pon(0, 1);
        sda.pon(0, 1);
        auto start = [&] {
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
        byte(0x3C << 1, 0);
        byte(0x10, 0);
        byte(0x55, 0);
        byte(0x66, 0);
        stop();
        t += 3 * T;
        start();
        byte(0x3C << 1, 0);
        byte(0x75, 0);
        start();
        byte(0x3C << 1 | 1, 0);
        byte(0x9A, 1);
        stop();
        t += 3 * T;
        start();
        byte(0x51 << 1, 1);   // nadie contesta
        stop();
        HistoriaOndas h;
        h.empieza(7, {"scl", "sda"});
        h.anade(7, 0, quint64(t) + 10 * US, 0, 0, junta({&scl, &sda}));
        Pila p({"i2c id=bus scl=scl sda=sda", "registros de=bus"});
        p.actualiza(h);
        const QStringList l = p.titulos(1);
        comprueba(l.size() == 3 && l[0] == QStringLiteral("@0x3C W 0x10 ← 55 66") &&
                      l[1] == QStringLiteral("@0x3C R 0x75 → 9A") && p.d[1].mensajes()[2].error,
                  "@0x3C W 0x10 ← 55 66, la lectura de 0x75 con START repetido, y un NACK en rojo: " +
                      l.join(" | ").toStdString());
    }

    // -------------------------------------------------------------------------
    std::printf("S7 ST7735S\n");
    Spi tft;
    orden(tft, 0x01, {});
    orden(tft, 0x11, {});
    orden(tft, 0x3A, {0x05});
    orden(tft, 0x36, {0x60});
    orden(tft, 0x2A, {0, 0, 0, 9});
    orden(tft, 0x2B, {0, 0, 0, 1});
    {
        QVector<int> px;
        for (int i = 0; i < 20; ++i) px << 0xF8 << 0x00;
        orden(tft, 0x2C, px);
    }
    orden(tft, 0x29, {});
    orden(tft, 0x3A, {0x07});
    // RDDID por la SDA de 3 hilos, con D/C a 0: el ciclo vacío y 24 bits; el
    // SPI ve tres bytes corridos un bit, y el último bit se pierde con CS
    tft.baja();
    tft.byte(0x04, 0, 0);
    tft.bit(0);
    for (int i = 23; i >= 0; --i) tft.bit((0x7C89F0 >> i) & 1);
    tft.sube();
    const quint64 fin_tft = quint64(tft.t) + 10 * US;
    const QStringList pila_tft{"spi id=spi1 sclk=sck mosi=mosi cs=cs", "registros id=reg1 de=spi1 dc=dc",
                               "st7735 id=tft de=reg1"};
    QStringList titulos_tft;
    {
        HistoriaOndas h;
        h.empieza(8, {"sck", "mosi", "miso", "cs", "dc"});
        h.anade(8, 0, fin_tft, 0, 0, tft.cambios());
        Pila p(pila_tft);
        p.actualiza(h);
        titulos_tft = p.titulos(2);
        const QStringList& l = titulos_tft;
        comprueba(l.size() == 10 && l[0].startsWith("SWRESET") && l[1] == "SLPOUT" && l[2] == "COLMOD 16 bits por pixel" &&
                      l[3] == "MADCTL 0x60: MX MV RGB" && l[4] == QStringLiteral("CASET x 0–9") &&
                      l[5] == QStringLiteral("RASET y 0–1") && l[7] == "DISPON",
                  "las ordenes, con su nombre y lo que dicen: " + l.mid(0, 6).join(" | ").toStdString());
        comprueba(l.value(6) == QStringLiteral("RAMWR 20 px, la ventana entera (10×2), todos #F800 rojo"),
                  "y lo que se dibuja: «" + l.value(6).toStdString() + "»");
        const auto& m = p.d[2].mensajes();
        comprueba(m.value(8).error && l.value(8).contains("no existe"), "COLMOD 07: un formato que no existe, en rojo");
        comprueba(l.value(9) == QStringLiteral("RDDID \u2192 0x7C89F0 (fabricante 0x7C, version 0x89, modulo 0xF0)"),
                  "RDDID, con el ciclo vacio: «" + l.value(9).toStdString() + "»");
        comprueba(m.value(4).campos.size() == 3 && m[4].campos[1].nombre == "XS" && m[4].campos[2].valor == "9",
                  "los campos de CASET: la orden, XS y XE");
    }
    {
        // A trozos, el estado (COLMOD y la ventana) se sigue igual
        HistoriaOndas h;
        h.empieza(9, {"sck", "mosi", "miso", "cs", "dc"});
        Pila p(pila_tft);
        const std::vector<Cambio> rr = tft.cambios();
        const quint64 paso = 23 * US;
        for (quint64 a = 0; a < fin_tft; a += paso) {
            std::vector<Cambio> x;
            for (const Cambio& c : rr)
                if ((c.t_ps > a || (a == 0 && c.t_ps == 0)) && c.t_ps <= a + paso) x.push_back(c);
            h.anade(9, a, std::min(a + paso, fin_tft), 0, 0, x);
            p.actualiza(h);
        }
        comprueba(p.titulos(2) == titulos_tft, "a trozos de 23 us, lo mismo en los tres niveles");
    }

    // -------------------------------------------------------------------------
    std::printf("S8 El visor y la pestaña\n");
    {
        Analizador an;
        an.resize(1100, 600);
        an.show();
        an.pon_sondas({"sck", "mosi", "miso", "cs", "dc"});
        an.empieza(20);
        QString e;
        const bool sin_abajo = !an.anade_decodificador("st7735 de=reg1", &e) && e.contains("reg1");
        comprueba(sin_abajo, "el de encima sin el de abajo: no («" + e.toStdString() + "»)");
        comprueba(an.anade_decodificador("spi sclk=sck mosi=mosi cs=cs", &e) &&
                      an.anade_decodificador("registros de=spi1 dc=dc", &e) && an.anade_decodificador("st7735 de=registros1", &e),
                  "spi, con su id spi1; registros de=spi1, con el suyo registros1; y st7735 encima, st7735_1");
        comprueba(an.decodificadores() == QStringList({"spi id=spi1 sclk=sck mosi=mosi cs=cs",
                                                       "registros id=registros1 de=spi1 dc=dc",
                                                       "st7735 id=st7735_1 de=registros1"}),
                  "con sus id puestos: " + an.decodificadores().join(" | ").toStdString());
        an.llegan(20, 0, fin_tft, 0, 0, tft.cambios());
        app.processEvents();
        const auto& dec = an.decodificaciones();
        comprueba(dec.size() == 3 && dec[2].mensajes().size() == 10, "en la pestaña, los diez mensajes del st7735");
        VisorOndas* v = an.visor();
        v->pon_seguir(false);
        const Paquete& ramwr = dec[2].mensajes()[6];
        v->pon_vista(ramwr.t0 - 20 * US, ramwr.t1 + 20 * US);
        app.processEvents();
        const QRect r = v->fila(7);   // sck mosi miso cs dc, spi, registros, st7735
        const QImage im = v->grab().toImage();
        const QColor c = pixel(im, v->x_de(0.5 * (ramwr.t0 + ramwr.t1)), r.top() + 6);
        comprueba(v->n_filas() == 8 && v->paquetes(7) && !v->paquetes(6)->isEmpty() && !v->paquetes(5) &&
                      c.green() > c.red() && c.green() > 200,
                  "en el visor: una fila por nivel; la del st7735, cajas verdes");
        v->elige(7);
        comprueba(an.medidas().contains("st7735_1") && an.medidas().contains(" mensajes (1 con error)") &&
                      an.medidas().contains("RAMWR 20 px"),
                  "las medidas de la fila elegida: los titulos de lo que se ve, " + an.medidas().toStdString());
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS"))
            an.grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_st7735_sintetico.png");
        an.quita_decodificador(0);
        comprueba(an.decodificadores().isEmpty(), "al quitar el spi se van los dos de encima");
    }

    // -------------------------------------------------------------------------
    std::printf("S9 Contra mcu-sim, con placas/nucleo_f446re_tft.xml\n");
    const QString sim = qEnvironmentVariable("MCU_SIM"), src = qEnvironmentVariable("MCU_SIM_SRC");
    if (sim.isEmpty() || src.isEmpty()) {
        std::printf("  (sin MCU_SIM y MCU_SIM_SRC: se salta)\n");
        return resultado();
    }
    {
        Configuracion c;
        c.puerto = 0;
        c.ritmo = QStringLiteral("libre");
        auto* v = new VentanaPrincipal(c);
        v->resize(1200, 900);
        v->show();
        Analizador* an = v->analizador();
        QProcess p;
        p.setWorkingDirectory(src);
        p.start(sim, {"placas/nucleo_f446re_tft.xml", "--ms=400", "--gui", v->destino_gui()});
        auto* arr = v->findChild<QPushButton*>("arrancar");
        espera([&] { return arr && arr->isEnabled(); }, 20000);
        comprueba(an->decodificadores().size() == 3 && an->decodificadores().value(2) == "st7735 id=tft de=reg1",
                  "los tres decodificadores del <analizador> del sistema: " + an->decodificadores().join(" | ").toStdString());
        if (arr) arr->click();
        espera([&] { return p.state() == QProcess::NotRunning; }, 120000);
        espera([] { return false; }, 300);
        const auto& dec = an->decodificaciones();
        QStringList l;
        for (const Paquete& m : dec.value(2).mensajes()) l << m.titulo;
        auto hay = [&](const QString& s) {
            for (const QString& x : l)
                if (x.startsWith(s)) return true;
            return false;
        };
        comprueba(hay(QStringLiteral("RDDID \u2192 0x7C89F0")) && hay("SLPOUT") && hay("COLMOD 16 bits por pixel") && hay("MADCTL 0x60: MX MV") && hay("DISPON") &&
                      hay("CASET") && hay("RASET") && hay("RAMWR"),
                  "tft_demo: RDDID (7C89F0, lo que dice por el VCP), SLPOUT, COLMOD de 16 bits, MADCTL 0x60, DISPON, CASET, RASET y RAMWR (" +
                      std::to_string(l.size()) + " ordenes; las primeras: " + l.mid(0, 6).join(" | ").toStdString() + ")");
        int ramwr_ok = 0;
        for (const QString& x : l)
            if (x.startsWith("RAMWR") && x.contains("px")) ++ramwr_ok;
        comprueba(ramwr_ok > 0, "y lo que dibuja: " + [&] {
            for (const QString& x : l)
                if (x.startsWith("RAMWR")) return x.toStdString();
            return std::string("nada");
        }());
        if (qEnvironmentVariableIsSet("MCU_SIM_GUI_CAPTURAS") && !dec.value(2).mensajes().isEmpty()) {
            const auto& m = dec[2].mensajes();
            int i = 0;
            while (i < m.size() && !m[i].titulo.startsWith("COLMOD")) ++i;
            if (i < m.size()) {
                an->visor()->pon_seguir(false);
                an->visor()->pon_vista(m[i].t0 - 5 * US, m[i].t0 + 120 * US);
                an->visor()->elige(6);
                an->resize(1200, 460);
                an->grab().save(qEnvironmentVariable("MCU_SIM_GUI_CAPTURAS") + "/analizador_st7735.png");
            }
        }
        delete v;
    }
    return resultado();
}
