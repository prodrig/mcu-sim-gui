#include "disparo.h"

#include <QRegularExpression>
#include <QStringList>
#include <cmath>
#include <limits>

namespace mcusim {

using namespace proto;

bool Disparo::lee_patron(const QString& texto, QVector<QPair<QString, int>>& p, QString* error,
                         double* retardo)
{
    p.clear();
    const QStringList partes =
        texto.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    for (int j = 0; j < partes.size(); ++j) {
        const QString& s = partes[j];
        const int i = s.lastIndexOf(QLatin1Char('='));
        const QString n = s.left(i).trimmed(), v = s.mid(i + 1).trimmed().toUpper();
        if (i > 0 && n.compare(QLatin1String("dly"), Qt::CaseInsensitive) == 0) {
            // «dly=1ms», o «dly=1 ms» con la unidad aparte
            QString t = s.mid(i + 1);
            double ps = 0;
            if (!lee_tiempo(t, ps) && j + 1 < partes.size() && lee_tiempo(t + partes[j + 1], ps)) ++j;
            else if (!lee_tiempo(t, ps)) {
                if (error) *error = QStringLiteral("«%1»: dly es un tiempo, como dly=1ms o dly=250us").arg(s);
                p.clear();
                return false;
            }
            if (retardo) *retardo = ps;
            continue;
        }
        if (i <= 0 || (v != QLatin1String("0") && v != QLatin1String("1") && v != QLatin1String("X"))) {
            if (error) *error = QStringLiteral("«%1»: se espera NOMBRE=0, NOMBRE=1 o NOMBRE=X").arg(s);
            p.clear();
            return false;
        }
        if (v != QLatin1String("X")) p.append({n, v.toInt()});
    }
    if (p.isEmpty()) {
        if (error) *error = QStringLiteral("el patron no dice ninguna sonda a 0 o a 1");
        return false;
    }
    return true;
}

bool Disparo::lee_tiempo(const QString& texto, double& ps)
{
    static const QRegularExpression re(
        QStringLiteral("^\\s*([0-9]*[.,]?[0-9]+(?:[eE][-+]?[0-9]+)?)\\s*(ps|ns|us|µs|ms|s)?\\s*$"));
    const QRegularExpressionMatch m = re.match(texto);
    if (!m.hasMatch()) return false;
    bool ok = false;
    const double x = QString(m.captured(1)).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
    if (!ok || x < 0) return false;
    const QString u = m.captured(2);
    if (u.isEmpty() && x != 0) return false;
    const double f = u == QLatin1String("ps") ? 1 : u == QLatin1String("ns") ? 1e3
                   : (u == QLatin1String("us") || u == QStringLiteral("µs")) ? 1e6
                   : u == QLatin1String("ms") ? 1e9 : 1e12;
    ps = std::round(x * f);
    return true;
}

QString Disparo::texto_tiempo(double ps)
{
    if (ps <= 0) return QStringLiteral("0");
    const struct { double f; const char* u; } us[] = {
        {1e12, "s"}, {1e9, "ms"}, {1e6, "us"}, {1e3, "ns"}, {1, "ps"}};
    for (const auto& x : us)
        if (ps >= x.f) return QString::number(ps / x.f, 'g', 12) + QLatin1String(x.u);
    return QString::number(ps, 'g', 12) + QLatin1String("ps");
}

QString Disparo::texto_patron() const
{
    QStringList l;
    for (const auto& x : patron) l << x.first + QLatin1Char('=') + QString::number(x.second);
    return l.join(QLatin1Char(' '));
}

int sonda_de(const HistoriaOndas& h, const QString& nombre)
{
    const QString n = nombre.trimmed();
    if (n.isEmpty()) return -1;
    for (int k = 0; k < h.n_sondas(); ++k)
        if (h.texto(k) == n) return k;
    for (int k = 0; k < h.n_sondas(); ++k)
        if (h.nombre(k) == n.section(QLatin1Char(':'), 0, 0)) return k;
    return -1;
}

namespace {

constexpr double NADA = std::numeric_limits<double>::quiet_NaN();

// El valor como número: una digital, 0 o 1; una analógica, el suyo; la Z o
// antes de nada, NaN
double num(const HistoriaOndas& h, int k, double t)
{
    const HistoriaOndas::Valor v = h.valor(k, t);
    if (!v.hay || v.z()) return NADA;
    if (h.analogica(k)) return v.v;
    return v.clase == CC_1 ? 1.0 : 0.0;
}

// Si de `a` a `b` se cruza el nivel en ese sentido
bool cruza(double a, double b, double nivel, Disparo::Sentido s)
{
    if (std::isnan(a) || std::isnan(b)) return false;
    const bool sube = a < nivel && b >= nivel, baja = a > nivel && b <= nivel;
    return s == Disparo::SUBE ? sube : s == Disparo::BAJA ? baja : (sube || baja);
}

// El primer cruce en (desde, hasta]. Entre dos registros, el valor es
// monótono -un escalón quieto, una exponencial o una recta-: si cruza, se
// busca el instante partiendo el tramo en dos, hasta el picosegundo
double primer_cruce(const HistoriaOndas& h, int k, double nivel, Disparo::Sentido s, double desde,
                    double hasta)
{
    const std::vector<Cambio>& r = h.registros(k);
    const int n = int(r.size());
    int j = h.indice(k, desde) + 1;
    double ta = desde, prev = num(h, k, desde);
    while (ta < hasta) {
        const bool hay_reg = j < n && double(r[size_t(j)].t_ps) <= hasta;
        const double tb = hay_reg ? double(r[size_t(j)].t_ps) : hasta;
        // Lo continuo, de ta a tb (sin el escalón de tb)
        const double tf = hay_reg ? tb - 0.5 : tb;
        if (tf > ta) {
            const double vb = num(h, k, tf);
            if (cruza(prev, vb, nivel, s)) {
                double lo = ta, hi = tf;
                while (hi - lo > 1.0) {
                    const double m = 0.5 * (lo + hi);
                    if (cruza(prev, num(h, k, m), nivel, s)) hi = m;
                    else lo = m;
                }
                return std::ceil(hi);
            }
            if (!std::isnan(vb)) prev = vb;
        }
        if (!hay_reg) break;
        // El escalón en tb
        const double vs = num(h, k, tb);
        if (cruza(prev, vs, nivel, s)) return tb;
        prev = vs;
        ta = tb;
        ++j;
    }
    return -1;
}

double busca_patron(const HistoriaOndas& h, const Disparo& d, double desde, double hasta)
{
    QVector<int> ks;
    QVector<int> quiere;
    for (const auto& x : d.patron) {
        const int k = sonda_de(h, x.first);
        if (k < 0) return -1;
        ks << k;
        quiere << x.second;
    }
    if (ks.isEmpty()) return -1;
    auto cumple = [&](double t) {
        for (int i = 0; i < ks.size(); ++i) {
            const double v = num(h, ks[i], t);
            if (std::isnan(v) || (v >= 0.5 ? 1 : 0) != quiere[i]) return false;
        }
        return true;
    };
    // Los registros de todas, en orden: en cada instante, si empieza a cumplirse
    QVector<int> j(ks.size());
    for (int i = 0; i < ks.size(); ++i) j[i] = h.indice(ks[i], desde) + 1;
    bool antes = cumple(desde);
    for (;;) {
        double t = std::numeric_limits<double>::infinity();
        for (int i = 0; i < ks.size(); ++i) {
            const std::vector<Cambio>& r = h.registros(ks[i]);
            if (j[i] < int(r.size())) t = std::min(t, double(r[size_t(j[i])].t_ps));
        }
        if (!(t <= hasta)) return -1;
        for (int i = 0; i < ks.size(); ++i) {
            const std::vector<Cambio>& r = h.registros(ks[i]);
            while (j[i] < int(r.size()) && double(r[size_t(j[i])].t_ps) <= t) ++j[i];
        }
        const bool ahora = cumple(t);
        if (ahora && !antes) return t;
        antes = ahora;
    }
}

} // namespace

bool para_si_de(const HistoriaOndas& h, const Disparo& d, quint32 id, proto::CabParaSi& c,
                QVector<proto::PatronParaSi>& patron, QString* error)
{
    c = proto::CabParaSi{id, proto::PS_NADA, proto::PS_SUBE, 0u, 0.f, 0u,
                         quint64(std::max(d.retardo_ps, 0.0))};
    patron.clear();
    if (d.tipo == Disparo::LIBRE) return true;
    if (d.tipo == Disparo::PATRON) {
        if (d.patron.isEmpty()) {
            if (error) *error = QStringLiteral("el patron no dice ninguna sonda a 0 o a 1");
            return false;
        }
        for (const auto& x : d.patron) {
            const int k = sonda_de(h, x.first);
            if (k < 0) {
                if (error) *error = QStringLiteral("«%1» no se captura").arg(x.first);
                return false;
            }
            if (h.analogica(k)) {
                if (error) *error = QStringLiteral("«%1» es analogica: el patron es de digitales").arg(x.first);
                return false;
            }
            patron.append(proto::PatronParaSi{quint32(k), quint32(x.second)});
        }
        c.tipo = proto::PS_PATRON;
        c.n = quint32(patron.size());
        return true;
    }
    const int k = sonda_de(h, d.sonda);
    if (k < 0) {
        if (error) *error = QStringLiteral("«%1» no se captura").arg(d.sonda);
        return false;
    }
    c.tipo = d.tipo == Disparo::FLANCO ? proto::PS_FLANCO : proto::PS_NIVEL;
    c.sentido = d.sentido == Disparo::BAJA ? proto::PS_BAJA
              : d.sentido == Disparo::AMBOS && d.tipo == Disparo::FLANCO ? proto::PS_AMBOS : proto::PS_SUBE;
    c.sonda = quint32(k);
    c.nivel = float(d.nivel);
    return true;
}

double busca_disparo(const HistoriaOndas& h, const Disparo& d, double desde, double hasta)
{
    if (hasta < desde) return -1;
    if (d.tipo == Disparo::PATRON) return busca_patron(h, d, desde, hasta);
    if (d.tipo != Disparo::FLANCO && d.tipo != Disparo::NIVEL) return -1;
    const int k = sonda_de(h, d.sonda);
    if (k < 0) return -1;
    const double nivel = h.analogica(k) ? d.nivel : 0.5;
    if (d.tipo == Disparo::FLANCO) return primer_cruce(h, k, nivel, d.sentido, desde, hasta);
    // Un nivel: si ya se cumple, ahora; si no, cuando se cruza hacia él
    const Disparo::Sentido s = d.sentido == Disparo::BAJA ? Disparo::BAJA : Disparo::SUBE;
    const double v = num(h, k, desde);
    if (!std::isnan(v) && (s == Disparo::SUBE ? v >= nivel : v <= nivel)) return desde;
    return primer_cruce(h, k, nivel, s, desde, hasta);
}

// --- El disparador -----------------------------------------------------------
void Disparador::arma(double desde)
{
    estado_ = ESPERA;
    desde_ = desde;
    referencia_ = desde;
    pendiente_ = -1;
    t_ = tc_ = -1;
    disparos_ = 0;
}

bool Disparador::mira(const HistoriaOndas& h, double ancho, double& t0)
{
    if (estado_ == PARADO || d_.tipo == Disparo::LIBRE) return false;
    const double hasta = double(h.t_hasta());
    const double antes = ancho * antes_, despues = ancho - antes;
    const double dly = std::max(d_.retardo_ps, 0.0);
    // La condición siguiente: la que espera, o una nueva desde `desde_`
    auto condicion = [&]() -> double {
        if (pendiente_ >= 0) return pendiente_;
        const double t = busca_disparo(h, d_, desde_, hasta);
        if (t < 0) {
            if (hasta > desde_) desde_ = hasta;
            return -1;
        }
        ++disparos_;
        pendiente_ = t;
        return t;
    };
    if (modo_ == UNICO) {
        const double c = condicion();
        if (c < 0 || c + dly > hasta) return false;   // sin condición, o falta su retardo
        pendiente_ = -1;
        tc_ = c;
        t_ = c + dly;
        estado_ = PARADO;
        t0 = t_ - antes;
        return true;
    }
    // Normal y automático: la última adquisición completa
    double ultimo = -1, ultimo_c = -1;
    for (;;) {
        const double c = condicion();
        if (c < 0) break;
        const double t = c + dly;
        if (t + despues > hasta) break;    // falta el retardo o lo de después: en la siguiente
        pendiente_ = -1;
        ultimo = t;
        ultimo_c = c;
        // La siguiente, cuando acaba esta -un flanco justo en su borde,
        // dentro-; y como poco una centésima de vista después, para que un
        // nivel que se sigue cumpliendo no dispare en cada picosegundo
        desde_ = t + std::max(despues, ancho / 100) - 0.5;
    }
    if (ultimo >= 0) {
        t_ = ultimo;
        tc_ = ultimo_c;
        referencia_ = ultimo + despues;
        estado_ = DISPARADO;
        t0 = ultimo - antes;
        return true;
    }
    if (modo_ == AUTOMATICO && pendiente_ < 0 && hasta - referencia_ > ancho) {
        // Una vista entera sin disparo: lo último, como sin disparo
        estado_ = SIN_DISPARO;
        t_ = tc_ = -1;
        t0 = hasta - ancho;
        return true;
    }
    return false;
}

// --- Fase G: la fila del disparo, como atributos --------------------------------
bool ConfigDisparo::operator==(const ConfigDisparo& o) const
{
    return atributos_disparo(*this) == atributos_disparo(o);
}

bool lee_config_disparo(const QMap<QString, QString>& at, ConfigDisparo& c, QString* error)
{
    auto mal = [&](const QString& e) {
        if (error) *error = e;
        return false;
    };
    ConfigDisparo n;
    if (at.isEmpty()) {
        c = n;
        return true;
    }
    const QString tipo = at.value(QStringLiteral("tipo"));
    if (tipo == QLatin1String("flanco")) n.d.tipo = Disparo::FLANCO;
    else if (tipo == QLatin1String("nivel")) n.d.tipo = Disparo::NIVEL;
    else if (tipo == QLatin1String("patron")) n.d.tipo = Disparo::PATRON;
    else if (tipo.isEmpty() || tipo == QLatin1String("libre")) n.d.tipo = Disparo::LIBRE;
    else return mal(QStringLiteral("tipo=\"%1\": es flanco, nivel o patron").arg(tipo));
    n.d.sonda = at.value(QStringLiteral("sonda"));
    const QString s = at.value(QStringLiteral("sentido"), QStringLiteral("sube"));
    if (s == QLatin1String("sube") || s == QLatin1String("encima")) n.d.sentido = Disparo::SUBE;
    else if (s == QLatin1String("baja") || s == QLatin1String("debajo")) n.d.sentido = Disparo::BAJA;
    else if (s == QLatin1String("ambos")) n.d.sentido = Disparo::AMBOS;
    else return mal(QStringLiteral("sentido=\"%1\": es sube, baja, ambos, encima o debajo").arg(s));
    bool ok = true;
    if (at.contains(QStringLiteral("nivel"))) {
        n.d.nivel = at.value(QStringLiteral("nivel")).toDouble(&ok);
        if (!ok) return mal(QStringLiteral("nivel=\"%1\": es un numero").arg(at.value(QStringLiteral("nivel"))));
    }
    if (at.contains(QStringLiteral("dly")) && !Disparo::lee_tiempo(at.value(QStringLiteral("dly")), n.d.retardo_ps))
        return mal(QStringLiteral("dly=\"%1\": es un tiempo, como 1ms").arg(at.value(QStringLiteral("dly"))));
    if (n.d.tipo == Disparo::PATRON) {
        QString e;
        if (!Disparo::lee_patron(at.value(QStringLiteral("patron")), n.d.patron, &e, &n.d.retardo_ps))
            return mal(QStringLiteral("patron=: %1").arg(e));
    }
    const QString m = at.value(QStringLiteral("modo"), QStringLiteral("normal"));
    if (m == QLatin1String("unico")) n.modo = Disparador::UNICO;
    else if (m == QLatin1String("normal")) n.modo = Disparador::NORMAL;
    else if (m == QLatin1String("automatico")) n.modo = Disparador::AUTOMATICO;
    else return mal(QStringLiteral("modo=\"%1\": es unico, normal o automatico").arg(m));
    if (at.contains(QStringLiteral("antes"))) {
        n.antes = at.value(QStringLiteral("antes")).toInt(&ok);
        if (!ok || n.antes < 0 || n.antes > 100) return mal(QStringLiteral("antes= es de 0 a 100"));
    }
    n.para = at.value(QStringLiteral("para")) == QLatin1String("si");
    c = n;
    return true;
}

QMap<QString, QString> atributos_disparo(const ConfigDisparo& c)
{
    QMap<QString, QString> at;
    if (c.d.tipo == Disparo::LIBRE) return at;
    static const char* tipos[] = {"libre", "flanco", "nivel", "patron"};
    at.insert(QStringLiteral("tipo"), QLatin1String(tipos[c.d.tipo]));
    if (c.d.tipo == Disparo::PATRON) at.insert(QStringLiteral("patron"), c.d.texto_patron());
    else {
        at.insert(QStringLiteral("sonda"), c.d.sonda);
        const bool nivel = c.d.tipo == Disparo::NIVEL;
        at.insert(QStringLiteral("sentido"),
                  c.d.sentido == Disparo::BAJA ? QLatin1String(nivel ? "debajo" : "baja")
                  : c.d.sentido == Disparo::AMBOS && !nivel ? QLatin1String("ambos")
                                                            : QLatin1String(nivel ? "encima" : "sube"));
        at.insert(QStringLiteral("nivel"), QString::number(c.d.nivel, 'g', 10));
    }
    if (c.d.retardo_ps > 0) at.insert(QStringLiteral("dly"), Disparo::texto_tiempo(c.d.retardo_ps));
    static const char* modos[] = {"unico", "normal", "automatico"};
    at.insert(QStringLiteral("modo"), QLatin1String(modos[c.modo]));
    at.insert(QStringLiteral("antes"), QString::number(c.antes));
    if (c.para) at.insert(QStringLiteral("para"), QStringLiteral("si"));
    return at;
}

} // namespace mcusim
