#include "decodificadores.h"

#include "disparo.h"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>

namespace mcusim {

using namespace proto;

// --- Leer y escribir uno -------------------------------------------------------
bool Decodificador::lee(const QString& texto, Decodificador& d, QString* error)
{
    auto mal = [&](const QString& e) {
        if (error) *error = e;
        return false;
    };
    const QStringList t = texto.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (t.isEmpty()) return mal(QStringLiteral("vacio: uart, spi o i2c, y sus sondas"));
    Decodificador n;
    const QString tipo = t[0].toLower();
    if (tipo == QLatin1String("uart")) n.tipo = UART;
    else if (tipo == QLatin1String("spi")) { n.tipo = SPI; n.msb = true; }
    else if (tipo == QLatin1String("i2c") || tipo == QStringLiteral("i²c")) n.tipo = I2C;
    else if (tipo == QLatin1String("modbus")) n.tipo = MODBUS;
    else if (tipo == QLatin1String("registros")) n.tipo = REGISTROS;
    else if (tipo == QLatin1String("st7735") || tipo == QLatin1String("st7735s")) n.tipo = ST7735;
    else return mal(QStringLiteral("«%1»: el tipo es uart, spi o i2c; o, encima de otro, modbus, "
                                   "registros o st7735").arg(t[0]));
    static const QRegularExpression formato(QStringLiteral("^([5-9])([NEOneo])([12])$"));
    for (int i = 1; i < t.size(); ++i) {
        const QString& x = t[i];
        const int eq = x.indexOf(QLatin1Char('='));
        const QString c = (eq < 0 ? x : x.left(eq)).toLower(), v = eq < 0 ? QString() : x.mid(eq + 1);
        bool ok = true;
        if (eq < 0) {
            const QRegularExpressionMatch m = formato.match(x);
            if (n.tipo == UART && m.hasMatch()) {
                n.bits = m.captured(1).toInt();
                n.paridad = m.captured(2).toUpper().at(0).toLatin1();
                n.parada = m.captured(3).toInt();
            } else if (c == QLatin1String("le") && n.tipo == REGISTROS) n.le = true;
            else if (c == QLatin1String("inv") && n.tipo == UART) n.invertida = true;
            else if (c == QLatin1String("msb")) n.msb = true;
            else if (c == QLatin1String("lsb")) n.msb = false;
            else if (c == QLatin1String("csalto") && n.tipo == SPI) n.cs_alto = true;
            else if (n.tipo == UART && n.rx.isEmpty()) n.rx = x;   // «uart PA2»
            else return mal(QStringLiteral("«%1» no se entiende en un %2").arg(x, tipo));
            continue;
        }
        if (v.isEmpty()) return mal(QStringLiteral("«%1»: falta el valor").arg(x));
        // Los de cualquiera: su id, y el de abajo
        if (c == QLatin1String("id")) {
            static const QRegularExpression ident(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
            if (!ident.match(v).hasMatch())
                return mal(QStringLiteral("«%1»: un id es una palabra (letras, cifras y _)").arg(x));
            n.id = v;
            continue;
        }
        if (n.superior()) {
            if (c == QLatin1String("de")) n.de = v;
            else if (n.tipo == MODBUS && c == QLatin1String("gap")) {
                n.gap = v.toDouble(&ok);
                if (!ok || n.gap <= 0) return mal(QStringLiteral("«%1»: el silencio, en caracteres (2.5)").arg(x));
            } else if (n.tipo == REGISTROS && c == QLatin1String("dc")) n.dc = v;
            else if (n.tipo == REGISTROS && c == QLatin1String("rw")) {
                if (v != QLatin1String("bit7") && v != QLatin1String("no"))
                    return mal(QStringLiteral("«%1»: rw es bit7 o no").arg(x));
                n.rw = v;
            } else if (n.tipo == REGISTROS && c == QLatin1String("inc")) {
                if (v != QLatin1String("bit6")) return mal(QStringLiteral("«%1»: inc es bit6").arg(x));
                n.inc_bit6 = true;
            } else if (n.tipo == REGISTROS && c == QLatin1String("valor")) {
                n.valor = v.toInt(&ok);
                if (!ok || (n.valor != 8 && n.valor != 16))
                    return mal(QStringLiteral("«%1»: los valores, de 8 o de 16 bits").arg(x));
            } else if (c == QLatin1String("ver")) {
                // como en los de abajo
                const QString w = v.toLower();
                n.ver = w == QLatin1String("dec") ? DEC : w == QLatin1String("bin") ? BIN
                      : w == QLatin1String("ascii") ? ASCII : HEX;
            } else return mal(QStringLiteral("«%1» no se entiende en un %2").arg(x, tipo));
            continue;
        }
        if (c == QLatin1String("ver")) {
            const QString w = v.toLower();
            if (w == QLatin1String("hex")) n.ver = HEX;
            else if (w == QLatin1String("ascii")) n.ver = ASCII;
            else if (w == QLatin1String("dec")) n.ver = DEC;
            else if (w == QLatin1String("bin")) n.ver = BIN;
            else return mal(QStringLiteral("«%1»: ver es hex, ascii, dec o bin").arg(x));
        } else if (n.tipo == UART && (c == QLatin1String("rx") || c == QLatin1String("tx") ||
                                      c == QLatin1String("linea")))
            n.rx = v;
        else if (n.tipo == UART && (c == QLatin1String("baud") || c == QLatin1String("baudios"))) {
            n.baudios = v.toDouble(&ok);
            if (!ok || n.baudios <= 0) return mal(QStringLiteral("«%1»: los baudios, un numero").arg(x));
        } else if (c == QLatin1String("bits")) {
            n.bits = v.toInt(&ok);
            const int mx = n.tipo == SPI ? 32 : 9, mn = n.tipo == SPI ? 1 : 5;
            if (!ok || n.bits < mn || n.bits > mx)
                return mal(QStringLiteral("«%1»: de %2 a %3 bits").arg(x).arg(mn).arg(mx));
        } else if (n.tipo == SPI && (c == QLatin1String("sclk") || c == QLatin1String("sck") ||
                                     c == QLatin1String("clk")))
            n.sclk = v;
        else if (n.tipo == SPI && c == QLatin1String("mosi")) n.mosi = v;
        else if (n.tipo == SPI && c == QLatin1String("miso")) n.miso = v;
        else if (n.tipo == SPI && (c == QLatin1String("cs") || c == QLatin1String("nss"))) n.cs = v;
        else if (n.tipo == SPI && c == QLatin1String("modo")) {
            n.modo = v.toInt(&ok);
            if (!ok || n.modo < 0 || n.modo > 3) return mal(QStringLiteral("«%1»: el modo, de 0 a 3").arg(x));
        } else if (n.tipo == I2C && c == QLatin1String("scl")) n.scl = v;
        else if (n.tipo == I2C && c == QLatin1String("sda")) n.sda = v;
        else return mal(QStringLiteral("«%1» no se entiende en un %2").arg(x, tipo));
    }
    if (n.superior() && n.de.isEmpty())
        return mal(QStringLiteral("%1: falta de=ID, el decodificador de abajo (como de=uart1)").arg(tipo));
    if (n.superior() && n.de == n.id) return mal(QStringLiteral("%1: no puede leerse a si mismo").arg(tipo));
    if (n.tipo == UART && n.rx.isEmpty()) return mal(QStringLiteral("uart: falta la linea, rx=SONDA"));
    if (n.tipo == SPI && n.sclk.isEmpty()) return mal(QStringLiteral("spi: falta el reloj, sclk=SONDA"));
    if (n.tipo == SPI && n.mosi.isEmpty() && n.miso.isEmpty())
        return mal(QStringLiteral("spi: falta mosi=SONDA o miso=SONDA"));
    if (n.tipo == I2C && (n.scl.isEmpty() || n.sda.isEmpty()))
        return mal(QStringLiteral("i2c: faltan scl=SONDA y sda=SONDA"));
    d = n;
    return true;
}

QString Decodificador::texto() const
{
    static const char* vers[] = {"hex", "ascii", "dec", "bin"};
    QStringList l;
    switch (tipo) {
    case MODBUS:
    case REGISTROS:
    case ST7735:
        l << nombre_tipo();
        if (!id.isEmpty()) l << QStringLiteral("id=") + id;
        l << QStringLiteral("de=") + de;
        if (tipo == MODBUS && gap != 2.5) l << QStringLiteral("gap=") + QString::number(gap, 'g', 6);
        if (tipo == REGISTROS) {
            if (!dc.isEmpty()) l << QStringLiteral("dc=") + dc;
            if (rw != QLatin1String("bit7")) l << QStringLiteral("rw=") + rw;
            if (inc_bit6) l << QStringLiteral("inc=bit6");
            if (valor != 8) l << QStringLiteral("valor=") + QString::number(valor);
            if (le) l << QStringLiteral("le");
        }
        if (ver != HEX) l << QStringLiteral("ver=") + QLatin1String(vers[ver]);
        return l.join(QLatin1Char(' '));
    case UART:
        l << QStringLiteral("uart") << QStringLiteral("rx=") + rx
          << QStringLiteral("baud=") + QString::number(baudios, 'g', 12)
          << QString::number(bits) + QLatin1Char(paridad) + QString::number(parada);
        if (invertida) l << QStringLiteral("inv");
        if (msb) l << QStringLiteral("msb");
        break;
    case SPI:
        l << QStringLiteral("spi") << QStringLiteral("sclk=") + sclk;
        if (!mosi.isEmpty()) l << QStringLiteral("mosi=") + mosi;
        if (!miso.isEmpty()) l << QStringLiteral("miso=") + miso;
        if (!cs.isEmpty()) l << QStringLiteral("cs=") + cs;
        if (modo) l << QStringLiteral("modo=") + QString::number(modo);
        if (bits != 8) l << QStringLiteral("bits=") + QString::number(bits);
        if (!msb) l << QStringLiteral("lsb");
        if (cs_alto) l << QStringLiteral("csalto");
        break;
    case I2C:
        l << QStringLiteral("i2c") << QStringLiteral("scl=") + scl << QStringLiteral("sda=") + sda;
        break;
    }
    if (ver != HEX) l << QStringLiteral("ver=") + QLatin1String(vers[ver]);
    if (!id.isEmpty()) l.insert(1, QStringLiteral("id=") + id);
    return l.join(QLatin1Char(' '));
}

QString Decodificador::nombre_tipo() const
{
    static const char* n[] = {"uart", "spi", "i2c", "modbus", "registros", "st7735"};
    return QLatin1String(n[tipo]);
}

QStringList Decodificador::filas() const
{
    // Con su id, si lo tiene: es con lo que otro lo nombra
    const QString q = id.isEmpty() ? nombre_tipo() : id;
    switch (tipo) {
    case UART: return {q + QLatin1Char(' ') + rx};
    case SPI: {
        QStringList l;
        if (!mosi.isEmpty()) l << q + QStringLiteral(" MOSI ") + mosi;
        if (!miso.isEmpty()) l << q + QStringLiteral(" MISO ") + miso;
        return l;
    }
    case I2C: return {q + QLatin1Char(' ') + scl + QLatin1Char('/') + sda};
    case MODBUS:
    case REGISTROS:
    case ST7735: return {q + QStringLiteral(" \u2190 ") + de};
    }
    return {};
}

QStringList Decodificador::sondas() const
{
    QStringList l;
    switch (tipo) {
    case UART: l << rx; break;
    case SPI: l << sclk << mosi << miso << cs; break;
    case I2C: l << scl << sda; break;
    case REGISTROS: l << dc; break;
    default: break;
    }
    l.removeAll(QString());
    return l;
}

QString Decodificador::escribe(const Trama& t, bool corto) const
{
    switch (t.tipo) {
    case Trama::INICIO: return QStringLiteral("S");
    case Trama::INICIO_REP: return QStringLiteral("Sr");
    case Trama::PARADA: return QStringLiteral("P");
    default: break;
    }
    const int nb = tipo == I2C ? (t.tipo == Trama::DIRECCION ? 7 : 8) : bits;
    const int digitos = (nb + 3) / 4;
    QString v;
    switch (ver) {
    case HEX:
        v = (corto ? QString() : QStringLiteral("0x")) +
            QString::number(t.valor, 16).toUpper().rightJustified(digitos, QLatin1Char('0'));
        break;
    case DEC: v = QString::number(t.valor); break;
    case BIN: v = QString::number(t.valor, 2).rightJustified(nb, QLatin1Char('0')); break;
    case ASCII: {
        const quint16 c = t.valor;
        if (c >= 32 && c < 127) v = QLatin1Char('\'') + QChar(c) + QLatin1Char('\'');
        else if (c == '\r') v = QStringLiteral("\\r");
        else if (c == '\n') v = QStringLiteral("\\n");
        else if (c == '\t') v = QStringLiteral("\\t");
        else v = QStringLiteral("\\x") + QString::number(c, 16).toUpper().rightJustified(2, QLatin1Char('0'));
        break;
    }
    }
    if (t.tipo == Trama::DIRECCION) v += t.leer ? QStringLiteral(" R") : QStringLiteral(" W");
    if (t.hay_ack) v += t.ack ? QStringLiteral(" A") : QStringLiteral(" N");
    if (!corto) {
        if (t.error_paridad) v += QStringLiteral(" (paridad)");
        if (t.error_trama) v += QStringLiteral(" (trama)");
    }
    return v;
}

// --- Decodificar -----------------------------------------------------------------
namespace {

// El nivel lógico de una digital: 1, 0, o -1 (Z, o nada todavía)
int nivel(const HistoriaOndas& h, int k, double t)
{
    const HistoriaOndas::Valor v = h.valor(k, t);
    if (!v.hay || v.z()) return -1;
    return v.clase == CC_1 ? 1 : 0;
}

bool resuelve(const HistoriaOndas& h, const QString& nombre, int& k, QString* error)
{
    k = -1;
    if (nombre.isEmpty()) return true;
    k = sonda_de(h, nombre);
    if (k < 0) {
        if (error) *error = QStringLiteral("«%1» no se captura").arg(nombre);
        return false;
    }
    if (h.analogica(k)) {
        if (error) *error = QStringLiteral("«%1» es analogica: hace falta una digital").arg(nombre);
        return false;
    }
    return true;
}

void uart(const HistoriaOndas& h, const Decodificador& d, int k, double desde, double hasta,
          QVector<Trama>& out, double& reanuda)
{
    const double T = 1e12 / d.baudios;
    const int np = d.paridad == 'N' ? 0 : 1;
    const int total = 1 + d.bits + np + d.parada;
    auto bit = [&](double t) {
        const int b = nivel(h, k, t);
        return b < 0 ? -1 : (d.invertida ? 1 - b : b);
    };
    double t = desde;
    reanuda = hasta;
    for (;;) {
        const double ts = h.flanco(k, t, false);
        if (ts < 0 || ts > hasta) break;
        // Un arranque: la línea pasa a 0 lógico
        if (bit(ts) != 0 || bit(ts - 0.5) != 1) {
            t = ts;
            continue;
        }
        if (ts + total * T > hasta) {   // aún no ha llegado entera
            reanuda = ts - 1;
            return;
        }
        if (bit(ts + 0.5 * T) != 0) {   // un pico, no un arranque
            t = ts;
            continue;
        }
        Trama tr;
        tr.t0 = ts;
        tr.t1 = ts + total * T;
        int unos = 0;
        quint16 v = 0;
        for (int i = 0; i < d.bits; ++i) {
            const int b = bit(ts + (1.5 + i) * T) == 1 ? 1 : 0;
            unos += b;
            if (d.msb) v = quint16((v << 1) | b);
            else v = quint16(v | (b << i));
        }
        tr.valor = v;
        if (np) {
            const int p = bit(ts + (1.5 + d.bits) * T) == 1 ? 1 : 0;
            // Par: el total de unos, con el de paridad, es par
            tr.error_paridad = d.paridad == 'E' ? ((unos + p) % 2 != 0) : ((unos + p) % 2 != 1);
        }
        for (int j = 0; j < d.parada; ++j)
            if (bit(ts + (1.5 + d.bits + np + j) * T) != 1) tr.error_trama = true;
        out.append(tr);
        // El siguiente arranque, desde la lectura del último bit de parada: si
        // estaba a 0 (error de trama), lo que baja ahí no es otro arranque
        t = ts + (0.5 + d.bits + np + d.parada) * T;
        reanuda = t;
    }
    // Sin nada a medias: lo que queda hasta `hasta` ya está mirado
    reanuda = hasta;
}

void spi(const HistoriaOndas& h, const Decodificador& d, int kc, int km, int ki, int ks, double desde,
         double hasta, QVector<Trama>& fm, QVector<Trama>& fi, double& reanuda)
{
    const int cpol = d.modo >> 1, cpha = d.modo & 1;
    const bool lee_subida = cpol == cpha;
    const std::vector<Cambio>& r = h.registros(kc);
    int n = 0;
    quint32 vm = 0, vi = 0;
    double t0 = 0, tult = 0, inicio = -1;
    auto activo = [&](double t) {
        if (ks < 0) return true;
        const int c = nivel(h, ks, t);
        return c >= 0 && (d.cs_alto ? c == 1 : c == 0);
    };
    reanuda = hasta;
    int prev = nivel(h, kc, desde);
    for (int j = std::max(h.indice(kc, desde) + 1, 0); j < int(r.size()); ++j) {
        const double t = double(r[size_t(j)].t_ps);
        if (t <= desde) continue;
        if (t > hasta) break;
        const int c = r[size_t(j)].clase == CC_1 ? 1 : r[size_t(j)].clase == CC_0 ? 0 : -1;
        const bool subida = prev == 0 && c == 1, bajada = prev == 1 && c == 0;
        prev = c;
        if (!(lee_subida ? subida : bajada)) continue;
        if (!activo(t)) {
            n = 0;
            continue;
        }
        // Con CS, una palabra que se soltó a medias no sigue
        if (n > 0 && ks >= 0 && h.flanco(ks, tult, false) >= 0 && h.flanco(ks, tult, false) < t) n = 0;
        if (n == 0) {
            t0 = t;
            inicio = t;
            vm = vi = 0;
        }
        const int bm = km >= 0 ? (nivel(h, km, t) == 1) : 0, bi = ki >= 0 ? (nivel(h, ki, t) == 1) : 0;
        if (d.msb) {
            vm = (vm << 1) | quint32(bm);
            vi = (vi << 1) | quint32(bi);
        } else {
            vm |= quint32(bm) << n;
            vi |= quint32(bi) << n;
        }
        tult = t;
        if (++n == d.bits) {
            // La caja, media lectura antes y después
            const double medio = d.bits > 1 ? 0.5 * (t - t0) / (d.bits - 1) : 0;
            Trama a;
            a.t0 = t0 - medio;
            a.t1 = t + medio;
            a.valor = quint16(vm);
            if (km >= 0) fm.append(a);
            a.valor = quint16(vi);
            if (ki >= 0) fi.append(a);
            n = 0;
            inicio = -1;
        }
    }
    if (n > 0 && inicio >= 0) reanuda = inicio - 1;   // la palabra a medias, otra vez
}

void i2c(const HistoriaOndas& h, int kc, int kd, double desde, double hasta, QVector<Trama>& out,
         double& reanuda)
{
    const std::vector<Cambio>& rc = h.registros(kc);
    const std::vector<Cambio>& rd = h.registros(kd);
    int jc = std::max(h.indice(kc, desde) + 1, 0), jd = std::max(h.indice(kd, desde) + 1, 0);
    int s = nivel(h, kc, desde), dd = nivel(h, kd, desde);
    bool dentro = false, primero = false;
    int nb = 0;
    quint16 byte = 0;
    double tb = 0, inicio = -1;
    reanuda = hasta;
    for (;;) {
        double t = std::numeric_limits<double>::infinity();
        while (jc < int(rc.size()) && double(rc[size_t(jc)].t_ps) <= desde) ++jc;
        while (jd < int(rd.size()) && double(rd[size_t(jd)].t_ps) <= desde) ++jd;
        if (jc < int(rc.size())) t = std::min(t, double(rc[size_t(jc)].t_ps));
        if (jd < int(rd.size())) t = std::min(t, double(rd[size_t(jd)].t_ps));
        if (!(t <= hasta)) break;
        while (jc < int(rc.size()) && double(rc[size_t(jc)].t_ps) <= t) ++jc;
        while (jd < int(rd.size()) && double(rd[size_t(jd)].t_ps) <= t) ++jd;
        const int s2 = nivel(h, kc, t), d2 = nivel(h, kd, t);
        if (s == 1 && s2 == 1 && dd == 1 && d2 == 0) {
            // START, o START repetido
            Trama tr;
            tr.t0 = tr.t1 = t;
            tr.tipo = dentro ? Trama::INICIO_REP : Trama::INICIO;
            out.append(tr);
            if (!dentro) inicio = t;
            dentro = primero = true;
            nb = 0;
        } else if (s == 1 && s2 == 1 && dd == 0 && d2 == 1 && dentro) {
            Trama tr;
            tr.t0 = tr.t1 = t;
            tr.tipo = Trama::PARADA;
            out.append(tr);
            dentro = false;
            inicio = -1;
        } else if (dentro && s == 0 && s2 == 1) {
            // Una subida de SCL: un bit
            if (nb == 0) {
                tb = t;
                byte = 0;
            }
            if (nb < 8) {
                byte = quint16((byte << 1) | (d2 == 1 ? 1 : 0));
                ++nb;
            } else {
                Trama tr;
                tr.t0 = tb;
                tr.t1 = t;
                tr.hay_ack = true;
                tr.ack = d2 == 0;
                if (primero) {
                    tr.tipo = Trama::DIRECCION;
                    tr.valor = quint16(byte >> 1);
                    tr.leer = byte & 1;
                } else tr.valor = byte;
                out.append(tr);
                primero = false;
                nb = 0;
            }
        }
        s = s2;
        dd = d2;
    }
    // Una transacción abierta se vuelve a leer entera, desde su START
    if (dentro && inicio >= 0) reanuda = inicio - 1;
}

} // namespace

bool decodifica(const HistoriaOndas& h, const Decodificador& d, double desde, double hasta,
                QVector<QVector<Trama>>& filas, double& reanuda, QString* error)
{
    filas.clear();
    filas.resize(d.filas().size());
    reanuda = desde;
    switch (d.tipo) {
    case Decodificador::UART: {
        int k;
        if (!resuelve(h, d.rx, k, error)) return false;
        if (d.baudios <= 0) return false;
        uart(h, d, k, desde, hasta, filas[0], reanuda);
        return true;
    }
    case Decodificador::SPI: {
        int kc, km, ki, ks;
        if (!resuelve(h, d.sclk, kc, error) || !resuelve(h, d.mosi, km, error) ||
            !resuelve(h, d.miso, ki, error) || !resuelve(h, d.cs, ks, error))
            return false;
        QVector<Trama> fm, fi;
        spi(h, d, kc, km, ki, ks, desde, hasta, fm, fi, reanuda);
        int f = 0;
        if (km >= 0) filas[f++] = fm;
        if (ki >= 0) filas[f++] = fi;
        return true;
    }
    case Decodificador::MODBUS:
    case Decodificador::REGISTROS:
    case Decodificador::ST7735:
        if (error) *error = QStringLiteral("es de segundo nivel: lee otro decodificador");
        return false;
    case Decodificador::I2C: {
        int kc, kd;
        if (!resuelve(h, d.scl, kc, error) || !resuelve(h, d.sda, kd, error)) return false;
        i2c(h, kc, kd, desde, hasta, filas[0], reanuda);
        return true;
    }
    }
    return false;
}

// --- Incremental ------------------------------------------------------------------
void Decodificacion::olvida()
{
    filas_.clear();
    mensajes_.clear();
    reanuda_ = -1;
    error_.clear();
}

bool Decodificacion::actualiza(const HistoriaOndas& h, const QVector<Decodificacion>* todas)
{
    if (h.captura() != captura_) {
        olvida();
        captura_ = h.captura();
    }
    if (h.vacia()) return true;
    if (d_.superior()) {
        // Segundo nivel: el de abajo, por su id
        const Decodificacion* f = nullptr;
        for (int i = 0; todas && i < todas->size(); ++i)
            if (&(*todas)[i] != this && (*todas)[i].decodificador().id == d_.de) f = &(*todas)[i];
        error_.clear();
        if (!f) {
            error_ = QStringLiteral("no hay ningun decodificador con id=%1").arg(d_.de);
            mensajes_.clear();
            reanuda_ = -1;
            return false;
        }
        if (!f->error().isEmpty()) {
            error_ = QStringLiteral("%1: %2").arg(d_.de, f->error());
            return false;
        }
        const double inicio = double(h.t_inicio());
        const double desde = reanuda_ < 0 ? inicio : std::max(reanuda_, inicio);
        mensajes_.erase(std::remove_if(mensajes_.begin(), mensajes_.end(),
                                       [&](const Paquete& m) { return m.t0 >= desde || m.t1 < inicio; }),
                        mensajes_.end());
        QVector<Paquete> nuevos;
        double reanuda = desde;
        if (!decodifica_superior(h, d_, f->decodificador(), f->filas(), f->mensajes(),
                                 mensajes_.isEmpty() ? nullptr : &mensajes_.last(), desde, nuevos, reanuda,
                                 &error_))
            return false;
        mensajes_ += nuevos;
        reanuda_ = std::max(reanuda, desde);
        filas_.clear();
        return true;
    }
    const double inicio = double(h.t_inicio()), fin = double(h.t_hasta());
    double desde = reanuda_ < 0 ? inicio : std::max(reanuda_, inicio);
    // Lo olvidado por el presupuesto, fuera; y lo que empieza desde `desde`,
    // otra vez
    for (QVector<Trama>& f : filas_) {
        f.erase(std::remove_if(f.begin(), f.end(),
                               [&](const Trama& t) { return t.t0 > desde || t.t1 < inicio; }),
                f.end());
    }
    QVector<QVector<Trama>> nuevas;
    double reanuda = desde;
    error_.clear();
    if (!decodifica(h, d_, desde, fin, nuevas, reanuda, &error_)) return false;
    if (filas_.size() != nuevas.size()) filas_.resize(nuevas.size());
    for (int i = 0; i < nuevas.size(); ++i) filas_[i] += nuevas[i];
    reanuda_ = std::max(reanuda, desde);
    return true;
}

int Decodificacion::n_tramas() const
{
    int n = mensajes_.size();
    for (const auto& f : filas_) n += f.size();
    return n;
}

QString Decodificacion::csv() const
{
    static const char* tipos[] = {"dato", "direccion", "inicio", "inicio_rep", "parada"};
    QString s = QStringLiteral("fila;t0_ps;t1_ps;tipo;valor;texto;error\n");
    const QStringList nombres = d_.filas();
    // Los de segundo nivel: cada mensaje, con su título y su detalle
    for (const Paquete& m : mensajes_) {
        QString det = m.detalle;
        det.replace(QLatin1Char(';'), QLatin1Char(','));
        s += QStringLiteral("%1;%2;%3;mensaje;%4;%5;%6\n")
                 .arg(nombres.value(0))
                 .arg(qint64(std::llround(m.t0)))
                 .arg(qint64(std::llround(m.t1)))
                 .arg(m.reg >= 0 ? QString::number(m.reg) : QString())
                 .arg(det)
                 .arg(m.error ? 1 : 0);
    }
    for (int i = 0; i < filas_.size(); ++i)
        for (const Trama& t : filas_[i])
            s += QStringLiteral("%1;%2;%3;%4;%5;%6;%7\n")
                     .arg(nombres.value(i))
                     .arg(qint64(std::llround(t.t0)))
                     .arg(qint64(std::llround(t.t1)))
                     .arg(QLatin1String(tipos[t.tipo]))
                     .arg(t.valor)
                     .arg(d_.escribe(t))
                     .arg(t.error() ? 1 : 0);
    return s;
}

double sugiere_baudios(const HistoriaOndas& h, int k, double t0, double t1)
{
    if (k < 0 || k >= h.n_sondas()) return 0;
    const std::vector<Cambio>& r = h.registros(k);
    double mn = std::numeric_limits<double>::infinity();
    for (int j = std::max(h.indice(k, t0), 0) + 1; j < int(r.size()) && double(r[size_t(j)].t_ps) <= t1; ++j)
        if (r[size_t(j)].clase != r[size_t(j - 1)].clase)
            mn = std::min(mn, double(r[size_t(j)].t_ps - r[size_t(j - 1)].t_ps));
    if (!std::isfinite(mn) || mn <= 0) return 0;
    static const double estandar[] = {300, 600, 1200, 2400, 4800, 9600, 14400, 19200, 28800, 31250,
                                      38400, 57600, 76800, 115200, 230400, 250000, 460800, 500000,
                                      921600, 1000000, 1500000, 2000000, 3000000, 4000000};
    const double b = 1e12 / mn;
    double mejor = estandar[0];
    for (double e : estandar)
        if (std::fabs(std::log(e / b)) < std::fabs(std::log(mejor / b))) mejor = e;
    return mejor;
}

} // namespace mcusim
