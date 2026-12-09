// =============================================================================
// decodificadores_superiores.cpp — El segundo nivel: Modbus, registros, ST7735
//
// Lo que dice decodificadores.h: cada uno lee las tramas -o los mensajes- de
// otro decodificador y saca MENSAJES. Todos son incrementales como los de
// abajo: un mensaje que aún puede cambiar (el último Modbus sin su silencio,
// unos registros sin soltar CS ni orden nueva, una transacción I²C sin STOP)
// sale `abierto`, y la próxima vez se vuelve a leer desde su principio.
// =============================================================================
#include "decodificadores.h"

#include "disparo.h"

#include <QStringList>
#include <algorithm>
#include <cmath>

namespace mcusim {



quint16 crc_modbus(const quint8* b, int n)
{
    quint16 c = 0xFFFF;
    for (int i = 0; i < n; ++i) {
        c ^= b[i];
        for (int k = 0; k < 8; ++k) c = (c & 1) ? quint16((c >> 1) ^ 0xA001) : quint16(c >> 1);
    }
    return c;
}

namespace {

QString hx(quint32 v, int digitos = 2)
{
    return QStringLiteral("0x") + QString::number(v, 16).toUpper().rightJustified(digitos, QLatin1Char('0'));
}

QString hx_corto(quint32 v, int digitos = 2)
{
    return QString::number(v, 16).toUpper().rightJustified(digitos, QLatin1Char('0'));
}

// La primera trama (o mensaje) que empieza en `desde` o después
template <class T>
int primero_desde(const QVector<T>& v, double desde)
{
    return int(std::lower_bound(v.begin(), v.end(), desde, [](const T& a, double x) { return a.t0 < x; }) -
               v.begin());
}

int nivel_en(const HistoriaOndas& h, int k, double t)
{
    const HistoriaOndas::Valor v = h.valor(k, t);
    if (!v.hay || v.z()) return -1;
    return v.clase == proto::CC_1 ? 1 : 0;
}

// =============================================================================
// Modbus RTU
// =============================================================================
const char* funcion_modbus(int f)
{
    switch (f) {
    case 1: return "Leer bobinas";
    case 2: return "Leer entradas";
    case 3: return "Leer registros";
    case 4: return "Leer reg. de entrada";
    case 5: return "Escribir bobina";
    case 6: return "Escribir registro";
    case 7: return "Leer estado de excepcion";
    case 8: return "Diagnostico";
    case 15: return "Escribir bobinas";
    case 16: return "Escribir registros";
    case 17: return "Identificar esclavo";
    case 22: return "Enmascarar registro";
    case 23: return "Leer y escribir registros";
    default: return nullptr;
    }
}

const char* excepcion_modbus(int e)
{
    switch (e) {
    case 1: return "funcion ilegal";
    case 2: return "direccion ilegal";
    case 3: return "valor ilegal";
    case 4: return "fallo del esclavo";
    case 5: return "reconocido, en curso";
    case 6: return "esclavo ocupado";
    case 8: return "error de paridad de memoria";
    case 10: return "pasarela sin camino";
    case 11: return "el destino no contesta";
    default: return "excepcion desconocida";
    }
}

Paquete trama_modbus(const QVector<Trama>& t, int a, int b)
{
    Paquete m;
    m.t0 = t[a].t0;
    m.t1 = t[b - 1].t1;
    const int n = b - a;
    QVector<quint8> x(n);
    bool mal_byte = false;
    for (int i = 0; i < n; ++i) {
        x[i] = quint8(t[a + i].valor);
        mal_byte = mal_byte || t[a + i].error();
    }
    auto campo = [&](int i0, int i1, const QString& nombre, const QString& valor, bool error = false) {
        Campo c;
        c.t0 = t[a + i0].t0;
        c.t1 = t[a + i1 - 1].t1;
        c.nombre = nombre;
        c.valor = valor;
        c.error = error;
        m.campos << c;
    };
    auto be16 = [&](int i) { return quint32(x[i]) << 8 | x[i + 1]; };
    if (n < 4) {
        m.error = true;
        m.titulo = QStringLiteral("trama corta (%1 bytes)").arg(n);
        m.detalle = QStringLiteral("Modbus: una trama de %1 bytes; hacen falta al menos 4 (direccion, funcion "
                                   "y CRC)").arg(n);
        return m;
    }
    const quint16 crc = crc_modbus(x.constData(), n - 2), leido = quint16(x[n - 2] | (x[n - 1] << 8));
    const bool crc_ok = crc == leido;
    const int dir = x[0], f = x[1] & 0x7F;
    const bool excepcion = x[1] & 0x80;
    campo(0, 1, QStringLiteral("Esclavo"), QString::number(dir));
    const char* nf = funcion_modbus(f);
    campo(1, 2, QStringLiteral("Funcion"), QString::number(f) + (nf ? QStringLiteral(" ") + QLatin1String(nf) : QString()) +
                                               (excepcion ? QStringLiteral(" (excepcion)") : QString()));
    QString que;      // lo que dice, en corto
    bool entendida = true;
    const int datos = n - 4;   // entre la funcion y el CRC
    if (excepcion) {
        if (datos == 1) {
            campo(2, 3, QStringLiteral("Excepcion"), QStringLiteral("%1 %2").arg(x[2]).arg(QLatin1String(excepcion_modbus(x[2]))));
            que = QStringLiteral("excepcion %1: %2").arg(x[2]).arg(QLatin1String(excepcion_modbus(x[2])));
            m.clase = 2;
        } else entendida = false;
    } else if (f >= 1 && f <= 4) {
        if (datos == 4 && !(datos == 1 + x[2])) {
            // Peticion: el primero y cuantos
            campo(2, 4, QStringLiteral("Desde"), hx(be16(2), 4));
            campo(4, 6, QStringLiteral("Cantidad"), QString::number(be16(4)));
            que = QStringLiteral("%1 ×%2").arg(hx(be16(2), 4)).arg(be16(4));
            m.clase = 1;
        } else if (datos >= 1 && datos == 1 + x[2]) {
            // Respuesta: los bytes que siguen
            campo(2, 3, QStringLiteral("Bytes"), QString::number(x[2]));
            QStringList v;
            if (f == 3 || f == 4) {
                for (int i = 3; i + 1 < 3 + x[2]; i += 2) {
                    campo(i, i + 2, QStringLiteral("Registro"), hx(be16(i), 4));
                    v << hx_corto(be16(i), 4);
                    m.valores << be16(i);
                }
            } else {
                for (int i = 3; i < 3 + x[2]; ++i) {
                    campo(i, i + 1, QStringLiteral("Bits"), QString::number(x[i], 2).rightJustified(8, QLatin1Char('0')));
                    v << QString::number(x[i], 2).rightJustified(8, QLatin1Char('0'));
                    m.valores << x[i];
                }
            }
            que = QStringLiteral("→ ") + v.join(QLatin1Char(' '));
            m.clase = 2;
        } else entendida = false;
    } else if (f == 5 || f == 6) {
        if (datos == 4) {
            campo(2, 4, f == 5 ? QStringLiteral("Bobina") : QStringLiteral("Registro"), hx(be16(2), 4));
            const quint32 v = be16(4);
            const QString vt = f == 5 ? (v == 0xFF00 ? QStringLiteral("ON") : v == 0 ? QStringLiteral("OFF") : hx(v, 4))
                                      : hx(v, 4) + QStringLiteral(" (") + QString::number(v) + QLatin1Char(')');
            campo(4, 6, QStringLiteral("Valor"), vt, f == 5 && v != 0xFF00 && v != 0);
            que = QStringLiteral("%1 = %2").arg(hx(be16(2), 4), vt);
            m.reg = int(be16(2));
            m.valores << v;
        } else entendida = false;
    } else if (f == 15 || f == 16) {
        if (datos == 4) {
            // Respuesta: el primero y cuantos
            campo(2, 4, QStringLiteral("Desde"), hx(be16(2), 4));
            campo(4, 6, QStringLiteral("Cantidad"), QString::number(be16(4)));
            que = QStringLiteral("%1 ×%2 hecho").arg(hx(be16(2), 4)).arg(be16(4));
            m.clase = 2;
        } else if (datos >= 5 && datos == 5 + x[6]) {
            campo(2, 4, QStringLiteral("Desde"), hx(be16(2), 4));
            campo(4, 6, QStringLiteral("Cantidad"), QString::number(be16(4)));
            campo(6, 7, QStringLiteral("Bytes"), QString::number(x[6]));
            QStringList v;
            if (f == 16) {
                for (int i = 7; i + 1 < 7 + x[6]; i += 2) {
                    campo(i, i + 2, QStringLiteral("Valor"), hx(be16(i), 4));
                    v << hx_corto(be16(i), 4);
                    m.valores << be16(i);
                }
            } else {
                for (int i = 7; i < 7 + x[6]; ++i) {
                    campo(i, i + 1, QStringLiteral("Bits"), QString::number(x[i], 2).rightJustified(8, QLatin1Char('0')));
                    v << QString::number(x[i], 2).rightJustified(8, QLatin1Char('0'));
                }
            }
            m.reg = int(be16(2));
            que = QStringLiteral("%1 ×%2 = %3").arg(hx(be16(2), 4)).arg(be16(4)).arg(v.join(QLatin1Char(' ')));
            m.clase = 1;
        } else entendida = false;
    } else entendida = false;
    if (!entendida && n > 4) {
        QStringList v;
        for (int i = 2; i < n - 2; ++i) v << hx_corto(x[i]);
        campo(2, n - 2, QStringLiteral("Datos"), v.join(QLatin1Char(' ')));
        que = v.join(QLatin1Char(' '));
    }
    campo(n - 2, n, QStringLiteral("CRC"), hx(leido, 4) + (crc_ok ? QStringLiteral(" bien") : QStringLiteral(" mal: ") + hx(crc, 4)),
          !crc_ok);
    m.error = !crc_ok || mal_byte;
    m.titulo = QStringLiteral("@%1 %2 %3%4").arg(dir).arg(f, 2, 10, QLatin1Char('0'))
                   .arg(nf ? QLatin1String(nf) : QLatin1String("funcion"))
                   .arg(que.isEmpty() ? QString() : QStringLiteral(": ") + que);
    if (!crc_ok) m.titulo += QStringLiteral(" (CRC mal)");
    QStringList det;
    for (const Campo& c : m.campos) det << c.nombre + QStringLiteral(" ") + c.valor;
    m.detalle = QStringLiteral("Modbus RTU, %1 bytes: ").arg(n) + det.join(QStringLiteral(", "));
    return m;
}

bool modbus(const HistoriaOndas& h, const Decodificador& d, const Decodificador& df, const QVector<Trama>& t,
            double desde, QVector<Paquete>& out, double& reanuda, QString* error)
{
    if (df.tipo != Decodificador::UART) {
        if (error) *error = QStringLiteral("modbus va sobre un uart; %1 es un %2").arg(d.de, df.nombre_tipo());
        return false;
    }
    const int np = df.paridad == 'N' ? 0 : 1;
    const double Tc = (1 + df.bits + np + df.parada) * 1e12 / df.baudios;
    const double silencio = d.gap * Tc;
    const double fin = double(h.t_hasta());
    int i = primero_desde(t, desde);
    reanuda = i > 0 ? t[i - 1].t1 + 0.5 : desde;
    while (i < t.size()) {
        int j = i + 1;
        while (j < t.size() && t[j].t0 - t[j - 1].t1 <= silencio) ++j;
        const bool cerrada = j < t.size() || fin - t[j - 1].t1 > silencio;
        Paquete m = trama_modbus(t, i, j);
        if (!cerrada) {
            m.abierto = true;
            out << m;
            reanuda = t[i].t0;
            return true;
        }
        out << m;
        reanuda = t[j - 1].t1 + 0.5;
        i = j;
    }
    return true;
}

// =============================================================================
// Registros
// =============================================================================
// Los valores de 8 o de 16 bits, con sus campos
void pon_valores(Paquete& m, const Decodificador& d, const QVector<quint8>& b, const QVector<double>& t0,
                 const QVector<double>& t1, const QString& nombre)
{
    const int paso = d.valor == 16 ? 2 : 1;
    for (int i = 0; i + paso - 1 < b.size(); i += paso) {
        quint32 v = b[i];
        if (paso == 2) v = d.le ? quint32(b[i]) | quint32(b[i + 1]) << 8 : quint32(b[i]) << 8 | b[i + 1];
        m.valores << v;
        Campo c;
        c.t0 = t0[i];
        c.t1 = t1[i + paso - 1];
        c.nombre = nombre;
        c.valor = hx(v, paso * 2);
        m.campos << c;
    }
}

void titulo_registros(Paquete& m, const Decodificador& d)
{
    QStringList v;
    for (int i = 0; i < m.valores.size() && i < 8; ++i) v << hx_corto(m.valores[i], d.valor == 16 ? 4 : 2);
    if (m.valores.size() > 8) v << QStringLiteral("… (%1)").arg(m.valores.size());
    const QString disp = m.dispositivo >= 0 ? QStringLiteral("@") + hx(quint32(m.dispositivo)) + QLatin1Char(' ') : QString();
    if (m.reg < 0) {
        m.titulo = disp + (m.lee ? QStringLiteral("R ") : QStringLiteral("W ")) + v.join(QLatin1Char(' '));
        if (m.titulo.trimmed().isEmpty()) m.titulo = disp + QStringLiteral("sondeo");
    } else
        m.titulo = disp + (m.lee ? QStringLiteral("R ") : QStringLiteral("W ")) + hx(quint32(m.reg)) +
                   (v.isEmpty() ? QString() : (m.lee ? QStringLiteral(" → ") : QStringLiteral(" ← ")) + v.join(QLatin1Char(' ')));
    QStringList det;
    for (const Campo& c : m.campos) det << c.nombre + QStringLiteral(" ") + c.valor;
    m.detalle = QStringLiteral("%1 %2 valores: ").arg(m.lee ? QStringLiteral("Lectura,") : QStringLiteral("Escritura,"))
                    .arg(m.valores.size()) + det.join(QStringLiteral(", "));
}

bool registros_spi(const HistoriaOndas& h, const Decodificador& d, const Decodificador& df,
                   const QVector<QVector<Trama>>& filas, double desde, QVector<Paquete>& out, double& reanuda,
                   QString* error)
{
    const QVector<Trama> nada;
    const QVector<Trama>& fm = df.mosi.isEmpty() ? nada : filas.value(0);
    const QVector<Trama>& fi = df.miso.isEmpty() ? nada : filas.value(df.mosi.isEmpty() ? 0 : 1);
    const QVector<Trama>& reloj = fm.isEmpty() ? fi : fm;
    int kdc = -1, kcs = -1;
    if (!d.dc.isEmpty()) {
        kdc = sonda_de(h, d.dc);
        if (kdc < 0) {
            if (error) *error = QStringLiteral("«%1», la D/C, no se captura").arg(d.dc);
            return false;
        }
    }
    if (!df.cs.isEmpty()) kcs = sonda_de(h, df.cs);
    if (kdc < 0 && kcs < 0) {
        if (error) *error = QStringLiteral("sin dc= ni el cs del spi no se sabe donde empieza cada acceso");
        return false;
    }
    const double fin = double(h.t_hasta());
    // ¿Se soltó CS entre a y b?
    auto suelta = [&](double a, double b) {
        if (kcs < 0) return false;
        for (double t = h.flanco(kcs, a, false); t >= 0 && t <= b; t = h.flanco(kcs, t, false)) {
            const int c = nivel_en(h, kcs, t);
            if (df.cs_alto ? c == 0 : c == 1) return true;
        }
        return false;
    };
    int i = primero_desde(reloj, desde);
    reanuda = i > 0 ? reloj[i - 1].t1 + 0.5 : desde;
    Paquete m;
    bool hay = false;
    QVector<quint8> bm, bi;
    QVector<double> t0s, t1s;
    int ini = -1;
    auto cierra = [&](bool abierto) {
        if (!hay) return;
        if (kdc >= 0) {
            pon_valores(m, d, bm, t0s, t1s, QStringLiteral("Dato"));
        } else {
            // El primero, el registro; los demas, por MOSI al escribir o por MISO al leer
            m.lee = d.rw == QLatin1String("bit7") && !bm.isEmpty() && (bm[0] & 0x80);
            const QVector<quint8>& v = m.lee && !bi.isEmpty() ? bi : bm;
            pon_valores(m, d, v.mid(1), t0s.mid(1), t1s.mid(1), m.lee ? QStringLiteral("Leido") : QStringLiteral("Escrito"));
        }
        titulo_registros(m, d);
        m.abierto = abierto;
        out << m;
        hay = false;
    };
    for (; i < reloj.size(); ++i) {
        const Trama& t = reloj[i];
        const quint8 vm = fm.isEmpty() ? 0 : quint8(fm.value(i).valor), vi = fi.isEmpty() ? 0 : quint8(fi.value(i).valor);
        if (hay && suelta(m.t1, t.t0)) {
            cierra(false);
            reanuda = reloj[i - 1].t1 + 0.5;
        }
        const bool orden = kdc >= 0 ? nivel_en(h, kdc, 0.5 * (t.t0 + t.t1)) == 0 : !hay;
        if (orden) {
            if (hay) {
                cierra(false);
                reanuda = reloj[i - 1].t1 + 0.5;
            }
            m = Paquete();
            m.t0 = t.t0;
            hay = true;
            ini = i;
            bm.clear();
            bi.clear();
            t0s.clear();
            t1s.clear();
            if (kdc >= 0) {
                m.reg = vm;
                Campo c;
                c.t0 = t.t0;
                c.t1 = t.t1;
                c.nombre = QStringLiteral("Orden");
                c.valor = hx(vm);
                m.campos << c;
            } else {
                quint8 r = vm & (d.rw == QLatin1String("bit7") ? 0x7F : 0xFF);
                if (d.inc_bit6) r &= 0x3F;
                m.reg = r;
                bm << vm;
                bi << vi;
                t0s << t.t0;
                t1s << t.t1;
                Campo c;
                c.t0 = t.t0;
                c.t1 = t.t1;
                c.nombre = QStringLiteral("Registro");
                c.valor = hx(r) + (d.rw == QLatin1String("bit7") ? ((vm & 0x80) ? QStringLiteral(" R") : QStringLiteral(" W")) : QString());
                m.campos << c;
            }
        } else {
            if (!hay) {
                // Datos sin orden delante: un mensaje propio
                m = Paquete();
                m.t0 = t.t0;
                m.reg = -1;
                m.error = true;
                hay = true;
                ini = i;
                bm.clear();
                bi.clear();
                t0s.clear();
                t1s.clear();
            }
            bm << vm;
            bi << vi;
            t0s << t.t0;
            t1s << t.t1;
        }
        m.t1 = t.t1;
    }
    if (hay) {
        // Cerrado si se soltó CS después; si no, puede crecer
        const bool cerrado = kcs >= 0 && suelta(m.t1, fin);
        cierra(!cerrado);
        reanuda = cerrado ? m.t1 + 0.5 : reloj[ini].t0;
    }
    return true;
}

bool registros_i2c(const HistoriaOndas&, const Decodificador& d, const QVector<Trama>& t, double desde,
                   QVector<Paquete>& out, double& reanuda)
{
    int i = primero_desde(t, desde);
    reanuda = i > 0 ? t[i - 1].t1 + 0.5 : desde;
    // Desde un START: lo de antes sin START no se sabe leer
    while (i < t.size() && t[i].tipo != Trama::INICIO) ++i;
    while (i < t.size()) {
        int j = i + 1;
        while (j < t.size() && t[j].tipo != Trama::PARADA && t[j].tipo != Trama::INICIO) ++j;
        const bool cerrada = j < t.size() && t[j].tipo == Trama::PARADA;
        // De i (START) a j (STOP): las direcciones, el registro y los datos
        Paquete m;
        m.t0 = t[i].t0;
        m.t1 = cerrada ? t[j].t1 : t[j - 1].t1;
        int estado = 0;   // 0, la dirección; 1, el registro o datos al escribir; 2, datos al leer
        QVector<quint8> b;
        QVector<double> t0s, t1s;
        for (int k = i + 1; k < j; ++k) {
            const Trama& x = t[k];
            if (x.tipo == Trama::DIRECCION) {
                m.dispositivo = x.valor;
                Campo c;
                c.t0 = x.t0;
                c.t1 = x.t1;
                c.nombre = QStringLiteral("Dispositivo");
                c.valor = hx(x.valor) + (x.leer ? QStringLiteral(" R") : QStringLiteral(" W")) + (x.ack ? QString() : QStringLiteral(" NACK"));
                c.error = !x.ack;
                m.campos << c;
                if (!x.ack) m.error = true;
                if (x.leer) {
                    m.lee = true;
                    estado = 2;
                    b.clear();
                    t0s.clear();
                    t1s.clear();
                } else estado = 1;
            } else if (x.tipo == Trama::DATO) {
                if (estado == 1 && m.reg < 0) {
                    m.reg = x.valor;
                    Campo c;
                    c.t0 = x.t0;
                    c.t1 = x.t1;
                    c.nombre = QStringLiteral("Registro");
                    c.valor = hx(x.valor);
                    m.campos << c;
                } else {
                    b << quint8(x.valor);
                    t0s << x.t0;
                    t1s << x.t1;
                }
            }
        }
        pon_valores(m, d, b, t0s, t1s, m.lee ? QStringLiteral("Leido") : QStringLiteral("Escrito"));
        titulo_registros(m, d);
        // Un START repetido dentro: la transacción sigue (lectura tras escribir el registro)
        if (j < t.size() && t[j].tipo == Trama::INICIO) {
            // Un START sin STOP antes: se cierra aquí y se empieza otra
            out << m;
            reanuda = t[j].t0 - 0.5;
            i = j;
            continue;
        }
        if (!cerrada) {
            m.abierto = true;
            out << m;
            reanuda = t[i].t0;
            return true;
        }
        out << m;
        reanuda = t[j].t1 + 0.5;
        i = j + 1;
        while (i < t.size() && t[i].tipo != Trama::INICIO) ++i;
    }
    return true;
}

// =============================================================================
// ST7735S
// =============================================================================
// El estado del chip tras cada orden: lo que hace falta para leer un RAMWR
enum { E_COLMOD, E_X0, E_X1, E_Y0, E_Y1, E_MADCTL, E_DORMIDO, E_ENCENDIDO, E_N };

QVector<qint32> estado_inicial()
{
    QVector<qint32> e(E_N);
    e[E_COLMOD] = 6;    // 18 bits por píxel tras el reset
    e[E_X0] = 0;
    e[E_X1] = 127;
    e[E_Y0] = 0;
    e[E_Y1] = 159;
    e[E_MADCTL] = 0;
    e[E_DORMIDO] = 1;
    e[E_ENCENDIDO] = 0;
    return e;
}

struct OrdenSt {
    int         codigo;
    const char* nombre;
    const char* que;
    int         params;      // -1: los que sean
};

const OrdenSt* orden_st7735(int c)
{
    static const OrdenSt t[] = {
        {0x00, "NOP", "nada", 0},
        {0x01, "SWRESET", "reinicio por programa", 0},
        {0x04, "RDDID", "leer la identificacion", -1},
        {0x09, "RDDST", "leer el estado", -1},
        {0x0A, "RDDPM", "leer el modo de energia", -1},
        {0x0B, "RDDMADCTL", "leer MADCTL", -1},
        {0x0C, "RDDCOLMOD", "leer COLMOD", -1},
        {0x10, "SLPIN", "a dormir", 0},
        {0x11, "SLPOUT", "despierta", 0},
        {0x12, "PTLON", "modo parcial", 0},
        {0x13, "NORON", "modo normal", 0},
        {0x20, "INVOFF", "sin invertir", 0},
        {0x21, "INVON", "invierte los colores", 0},
        {0x26, "GAMSET", "curva gamma", 1},
        {0x28, "DISPOFF", "apaga la imagen", 0},
        {0x29, "DISPON", "enciende la imagen", 0},
        {0x2A, "CASET", "columnas", 4},
        {0x2B, "RASET", "filas", 4},
        {0x2C, "RAMWR", "escribe en la memoria", -1},
        {0x2E, "RAMRD", "lee la memoria", -1},
        {0x30, "PTLAR", "zona parcial", 4},
        {0x34, "TEOFF", "sin linea TE", 0},
        {0x35, "TEON", "con linea TE", 1},
        {0x36, "MADCTL", "orientacion y orden RGB", 1},
        {0x38, "IDMOFF", "todos los colores", 0},
        {0x39, "IDMON", "8 colores", 0},
        {0x3A, "COLMOD", "bits por pixel", 1},
        {0xB1, "FRMCTR1", "frecuencia, modo normal", 3},
        {0xB2, "FRMCTR2", "frecuencia, modo reposo", 3},
        {0xB3, "FRMCTR3", "frecuencia, modo parcial", 6},
        {0xB4, "INVCTR", "inversion de lineas", 1},
        {0xC0, "PWCTR1", "alimentacion 1", 3},
        {0xC1, "PWCTR2", "alimentacion 2", 1},
        {0xC2, "PWCTR3", "alimentacion 3", 2},
        {0xC3, "PWCTR4", "alimentacion 4", 2},
        {0xC4, "PWCTR5", "alimentacion 5", 2},
        {0xC5, "VMCTR1", "VCOM", 1},
        {0xC7, "VMOFCTR", "ajuste de VCOM", 1},
        {0xD1, "WRID2", "escribe el ID2", 1},
        {0xD2, "WRID3", "escribe el ID3", 1},
        {0xD9, "NVFCTR1", "memoria no volatil", 1},
        {0xDA, "RDID1", "leer ID1", -1},
        {0xDB, "RDID2", "leer ID2", -1},
        {0xDC, "RDID3", "leer ID3", -1},
        {0xE0, "GMCTRP1", "gamma positiva", 16},
        {0xE1, "GMCTRN1", "gamma negativa", 16},
        {0xFC, "PWCTR6", "alimentacion 6", 2},
    };
    for (const OrdenSt& o : t)
        if (o.codigo == c) return &o;
    return nullptr;
}

QString madctl_texto(int v)
{
    QStringList l;
    if (v & 0x80) l << QStringLiteral("MY");
    if (v & 0x40) l << QStringLiteral("MX");
    if (v & 0x20) l << QStringLiteral("MV");
    if (v & 0x10) l << QStringLiteral("ML");
    l << ((v & 0x08) ? QStringLiteral("BGR") : QStringLiteral("RGB"));
    if (v & 0x04) l << QStringLiteral("MH");
    return l.join(QLatin1Char(' '));
}

int bits_colmod(int c)
{
    switch (c & 7) {
    case 3: return 12;
    case 5: return 16;
    case 6: return 18;
    default: return 0;
    }
}

QString nombre_color(quint32 c565)
{
    switch (c565) {
    case 0x0000: return QStringLiteral(" negro");
    case 0xFFFF: return QStringLiteral(" blanco");
    case 0xF800: return QStringLiteral(" rojo");
    case 0x07E0: return QStringLiteral(" verde");
    case 0x001F: return QStringLiteral(" azul");
    case 0xFFE0: return QStringLiteral(" amarillo");
    case 0x07FF: return QStringLiteral(" cian");
    case 0xF81F: return QStringLiteral(" magenta");
    default: return QString();
    }
}

Paquete orden_st(const Paquete& r, QVector<qint32>& e)
{
    Paquete m;
    m.t0 = r.t0;
    m.t1 = r.t1;
    m.abierto = r.abierto;
    m.reg = r.reg;
    m.valores = r.valores;
    const QVector<quint32>& p = r.valores;
    const int n = p.size();
    if (r.reg < 0) {
        m.error = true;
        m.titulo = QStringLiteral("%1 datos sin orden").arg(n);
        m.detalle = QStringLiteral("ST7735S: %1 bytes de datos (D/C a 1) sin una orden delante").arg(n);
        m.campos = r.campos;
        m.estado = e;
        return m;
    }
    const OrdenSt* o = orden_st7735(r.reg);
    const QString nombre = o ? QLatin1String(o->nombre) : QStringLiteral("orden ") + hx(quint32(r.reg));
    QString que;
    auto be16 = [&](int i) { return int(p[i] << 8 | p[i + 1]); };
    auto campo = [&](int i0, int i1, const QString& nom, const QString& val, bool error = false) {
        // Los campos de los parámetros, con los instantes de sus bytes
        Campo c;
        const int base = 1;   // el campo 0 de los registros es la orden
        c.t0 = r.campos.value(base + i0).t0;
        c.t1 = r.campos.value(base + i1 - 1).t1;
        c.nombre = nom;
        c.valor = val;
        c.error = error;
        m.campos << c;
    };
    if (!r.campos.isEmpty()) {
        Campo c = r.campos[0];
        c.nombre = QStringLiteral("Orden");
        c.valor = hx(quint32(r.reg)) + QLatin1Char(' ') + nombre;
        m.campos << c;
    }
    bool mal_n = o && o->params >= 0 && n != o->params && !r.abierto;
    switch (r.reg) {
    case 0x01: e = estado_inicial(); que = QStringLiteral("reinicio: 18 bits por pixel, ventana entera"); break;
    case 0x10: e[E_DORMIDO] = 1; break;
    case 0x11: e[E_DORMIDO] = 0; break;
    case 0x28: e[E_ENCENDIDO] = 0; break;
    case 0x29: e[E_ENCENDIDO] = 1; break;
    case 0x2A:
    case 0x2B:
        if (n >= 4) {
            const int a = be16(0), b = be16(2);
            const bool x = r.reg == 0x2A;
            (x ? e[E_X0] : e[E_Y0]) = a;
            (x ? e[E_X1] : e[E_Y1]) = b;
            campo(0, 2, x ? QStringLiteral("XS") : QStringLiteral("YS"), QString::number(a));
            campo(2, 4, x ? QStringLiteral("XE") : QStringLiteral("YE"), QString::number(b), b < a);
            que = QStringLiteral("%1 %2–%3").arg(x ? QStringLiteral("x") : QStringLiteral("y")).arg(a).arg(b);
            if (b < a) m.error = true;
        }
        break;
    case 0x36:
        if (n >= 1) {
            e[E_MADCTL] = int(p[0]);
            que = hx(p[0]) + QStringLiteral(": ") + madctl_texto(int(p[0]));
            campo(0, 1, QStringLiteral("MADCTL"), que);
        }
        break;
    case 0x3A:
        if (n >= 1) {
            e[E_COLMOD] = int(p[0]);
            const int b = bits_colmod(int(p[0]));
            que = b ? QStringLiteral("%1 bits por pixel").arg(b) : QStringLiteral("%1: formato que no existe").arg(hx(p[0]));
            campo(0, 1, QStringLiteral("COLMOD"), que, b == 0);
            if (!b) m.error = true;
        }
        break;
    case 0x04: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
    case 0xDA: case 0xDB: case 0xDC:
        if (n >= 1) {
            // Tras el ciclo vacío: cada byte, un bit corrido; el último bit
            // no llega a ser un byte entero, no se ve
            quint64 v = 0;
            for (int i = 0; i < n; ++i) v = v << 8 | p[i];
            v <<= 1;
            const QString val = hx(quint32(v), 2 * n);
            que = QStringLiteral("\u2192 ") + val;
            if (r.reg == 0x04) que += QStringLiteral(" (fabricante %1, version %2, modulo %3)")
                                        .arg(hx(quint32(v >> 16) & 0xFF), hx(quint32(v >> 8) & 0xFF), hx(quint32(v) & 0xFE));
            if (r.reg == 0x0C) que += QStringLiteral(" (%1 bits por pixel)").arg(bits_colmod(int(v)));
            campo(0, n, QStringLiteral("Leido"), val + QStringLiteral(" (el bit 0, sin ver)"));
            mal_n = false;
        }
        break;
    case 0x26:
        if (n >= 1) que = QStringLiteral("curva %1").arg(p[0] == 1 ? 1 : p[0] == 2 ? 2 : p[0] == 4 ? 3 : p[0] == 8 ? 4 : 0);
        break;
    case 0x2C: {
        // Lo que se dibuja: cuántos píxeles, en qué ventana y de qué color
        const int bpp = bits_colmod(e[E_COLMOD]);
        const int ancho = e[E_X1] - e[E_X0] + 1, alto = e[E_Y1] - e[E_Y0] + 1;
        const qint64 area = qint64(std::max(ancho, 0)) * std::max(alto, 0);
        const qint64 px = bpp ? qint64(n) * 8 / bpp : 0;
        que = QStringLiteral("%1 px").arg(px);
        QString color;
        if (bpp == 16 && n >= 2) {
            const quint32 c0 = p[0] << 8 | p[1];
            bool iguales = true;
            for (int i = 2; i + 1 < n && iguales; i += 2) iguales = (p[i] << 8 | p[i + 1]) == c0;
            color = (iguales ? QStringLiteral("todos #") : QStringLiteral("el primero #")) + hx_corto(c0, 4) + nombre_color(c0);
        } else if (bpp == 18 && n >= 3) {
            color = QStringLiteral("el primero #") + hx_corto(p[0] >> 2, 2) + hx_corto(p[1] >> 2, 2) + hx_corto(p[2] >> 2, 2);
        }
        const QString ventana = QStringLiteral("x %1–%2, y %3–%4").arg(e[E_X0]).arg(e[E_X1]).arg(e[E_Y0]).arg(e[E_Y1]);
        if (px == area) que += QStringLiteral(", la ventana entera (%1×%2)").arg(ancho).arg(alto);
        else if (px > area && !r.abierto) {
            que += QStringLiteral(", mas que la ventana (%1×%2): da la vuelta").arg(ancho).arg(alto);
        }
        if (!color.isEmpty()) que += QStringLiteral(", ") + color;
        Campo c;
        c.t0 = r.campos.value(1).t0;
        c.t1 = r.campos.isEmpty() ? r.t1 : r.campos.last().t1;
        c.nombre = QStringLiteral("Pixeles");
        c.valor = QStringLiteral("%1 en %2, %3 bits").arg(px).arg(ventana).arg(bpp);
        if (n) m.campos << c;
        if (e[E_DORMIDO]) que += QStringLiteral(" (dormido: SLPOUT antes)");
        break;
    }
    default:
        break;
    }
    if (m.campos.size() <= 1 && n > 0 && r.reg != 0x2C) {
        QStringList v;
        for (int i = 0; i < n && i < 16; ++i) v << hx_corto(p[i]);
        campo(0, n, QStringLiteral("Parametros"), v.join(QLatin1Char(' ')));
        if (que.isEmpty()) que = v.join(QLatin1Char(' '));
    }
    if (mal_n) {
        m.error = true;
        que += QStringLiteral(" (%1 parametros; son %2)").arg(n).arg(o->params);
    }
    if (!o) m.error = true;
    m.titulo = nombre + (que.isEmpty() ? QString() : QStringLiteral(" ") + que);
    m.detalle = QStringLiteral("ST7735S %1 %2 (%3)").arg(hx(quint32(r.reg)), nombre,
                                                           o ? QLatin1String(o->que) : QLatin1String("orden desconocida")) +
                (que.isEmpty() ? QString() : QStringLiteral(": ") + que);
    m.estado = e;
    return m;
}

// Las lecturas: cuántos bytes devuelve cada una, tras el ciclo vacío; 0 si no lee
int bytes_lectura(int c)
{
    switch (c) {
    case 0x04: return 3;   // RDDID
    case 0x09: return 4;   // RDDST
    case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: return 1;
    case 0xDA: case 0xDB: case 0xDC: return 1;   // RDID1..3
    default: return 0;
    }
}

bool st7735(const Decodificador& d, const Decodificador& df, const QVector<Paquete>& r, const Paquete* previo,
            double desde, QVector<Paquete>& out, double& reanuda, QString* error)
{
    if (df.tipo != Decodificador::REGISTROS) {
        if (error) *error = QStringLiteral("st7735 va sobre unos registros; %1 es un %2").arg(d.de, df.nombre_tipo());
        return false;
    }
    QVector<qint32> e = previo && previo->estado.size() == E_N ? previo->estado : estado_inicial();
    int i = primero_desde(r, desde);
    reanuda = i > 0 ? r[i - 1].t1 + 0.5 : desde;
    for (; i < r.size(); ++i) {
        // Una lectura por la línea de datos con D/C a 0 (la SDA de 3 hilos):
        // lo que contesta el chip llega como «órdenes» seguidas; son sus bytes
        const int nl = r[i].reg >= 0 && r[i].valores.isEmpty() && !r[i].abierto ? bytes_lectura(r[i].reg) : 0;
        if (nl > 0) {
            Paquete x = r[i];
            const double byte = r[i].t1 - r[i].t0;
            int j = i + 1;
            while (j < r.size() && j - i <= nl && r[j].valores.isEmpty() && !r[j].abierto && r[j].reg >= 0 &&
                   r[j].t0 - x.t1 < 3 * byte) {
                x.valores << quint32(r[j].reg);
                x.campos << r[j].campos.value(0);
                x.t1 = r[j].t1;
                ++j;
            }
            if (j - i - 1 < nl && (j == r.size() || r[j].abierto)) {
                // Lo que falta puede llegar aún
                x.abierto = true;
                out << orden_st(x, e);
                reanuda = r[i].t0;
                return true;
            }
            out << orden_st(x, e);
            reanuda = x.t1 + 0.5;
            i = j - 1;
            continue;
        }
        Paquete m = orden_st(r[i], e);
        out << m;
        if (r[i].abierto) {
            reanuda = r[i].t0;
            return true;
        }
        reanuda = r[i].t1 + 0.5;
    }
    return true;
}

} // namespace

bool decodifica_superior(const HistoriaOndas& h, const Decodificador& d, const Decodificador& df,
                         const QVector<QVector<Trama>>& tramas, const QVector<Paquete>& mensajes,
                         const Paquete* previo, double desde, QVector<Paquete>& out, double& reanuda,
                         QString* error)
{
    out.clear();
    switch (d.tipo) {
    case Decodificador::MODBUS:
        return modbus(h, d, df, tramas.value(0), desde, out, reanuda, error);
    case Decodificador::REGISTROS:
        if (df.tipo == Decodificador::SPI) return registros_spi(h, d, df, tramas, desde, out, reanuda, error);
        if (df.tipo == Decodificador::I2C) return registros_i2c(h, d, tramas.value(0), desde, out, reanuda);
        if (error) *error = QStringLiteral("registros va sobre un spi o un i2c; %1 es un %2").arg(d.de, df.nombre_tipo());
        return false;
    case Decodificador::ST7735:
        return st7735(d, df, mensajes, previo, desde, out, reanuda, error);
    default:
        if (error) *error = QStringLiteral("no es de segundo nivel");
        return false;
    }
}

} // namespace mcusim
