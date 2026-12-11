#include "historia_ondas.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>

namespace mcusim {

using namespace proto;

static bool es_analogica(quint8 c) { return c == CC_ANALOGICA || c == CC_RECTA || c == CC_EXPONENCIAL; }

void HistoriaOndas::empieza(quint32 id, const QStringList& sondas)
{
    id_ = id;
    sondas_.clear();
    huecos_.clear();
    hay_ = false;
    t_inicio_ = t_hasta_ = 0;
    olvidados_ = 0;
    for (const QString& s : sondas) {
        Sonda x;
        x.texto = s.trimmed();
        x.pedida_analogica = x.texto.section(QLatin1Char(':'), 1, 1).startsWith(QLatin1String("anal"));
        sondas_.push_back(x);
    }
}

void HistoriaOndas::olvida()
{
    for (Sonda& s : sondas_) { s.regs.clear(); s.vista_analogica = false; }
    huecos_.clear();
    hay_ = false;
    t_inicio_ = t_hasta_ = 0;
}

void HistoriaOndas::anade(quint32 captura, quint64 t_desde, quint64 t_hasta, quint64 hueco_desde,
                          quint64 hueco_hasta, const std::vector<Cambio>& registros)
{
    if (captura != id_) return;
    if (!hay_) { hay_ = true; t_inicio_ = t_desde; }
    if (hueco_hasta > hueco_desde) huecos_.push_back({hueco_desde, hueco_hasta});
    for (const Cambio& c : registros) {
        if (c.sonda >= sondas_.size()) continue;
        Sonda& s = sondas_[c.sonda];
        if (es_analogica(c.clase)) s.vista_analogica = true;
        // A igual instante, el último
        if (!s.regs.empty() && s.regs.back().t_ps == c.t_ps) s.regs.back() = c;
        else if (s.regs.empty() || s.regs.back().t_ps < c.t_ps) s.regs.push_back(c);
    }
    t_hasta_ = std::max(t_hasta_, t_hasta);
    recorta();
}

QString HistoriaOndas::nombre(int k) const
{
    return sondas_[size_t(k)].texto.section(QLatin1Char(':'), 0, 0);
}
QString HistoriaOndas::texto(int k) const { return sondas_[size_t(k)].texto; }
bool HistoriaOndas::analogica(int k) const
{
    const Sonda& s = sondas_[size_t(k)];
    return s.vista_analogica || s.pedida_analogica;
}
bool HistoriaOndas::vacia() const
{
    for (const Sonda& s : sondas_) if (!s.regs.empty()) return false;
    return true;
}

double HistoriaOndas::en_su_ley(const Cambio& c, double t_ps)
{
    if (c.clase == CC_EXPONENCIAL) {
        if (c.tau_s <= 0) return c.v_inf;
        return double(c.v_inf) + (double(c.valor) - double(c.v_inf)) *
                                     std::exp(-(t_ps - double(c.t_ps)) * 1e-12 / double(c.tau_s));
    }
    return c.valor;
}

int HistoriaOndas::indice(int k, double t_ps) const
{
    if (k < 0 || k >= n_sondas()) return -1;
    const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
    auto it = std::upper_bound(r.begin(), r.end(), t_ps,
                               [](double t, const Cambio& c) { return t < double(c.t_ps); });
    return int(it - r.begin()) - 1;
}

HistoriaOndas::Valor HistoriaOndas::valor(int k, double t_ps) const
{
    Valor v;
    const int i = indice(k, t_ps);
    if (i < 0) return v;
    const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
    const Cambio& c = r[size_t(i)];
    v.hay = true;
    v.clase = c.clase;
    if (size_t(i + 1) < r.size() && r[size_t(i + 1)].clase == CC_RECTA) {
        const Cambio& d = r[size_t(i + 1)];
        const double v0 = en_su_ley(c, double(c.t_ps));
        const double f = (t_ps - double(c.t_ps)) / (double(d.t_ps) - double(c.t_ps));
        v.v = v0 + (double(d.valor) - v0) * f;
        v.clase = CC_RECTA;
        return v;
    }
    v.v = en_su_ley(c, t_ps);
    return v;
}

double HistoriaOndas::flanco(int k, double t_ps, bool atras) const
{
    if (k < 0 || k >= n_sondas()) return -1;
    const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
    int i = indice(k, t_ps);
    if (!atras) {
        for (size_t j = size_t(std::max(i + 1, 1)); j < r.size(); ++j)
            if (r[j].clase != r[j - 1].clase && double(r[j].t_ps) > t_ps) return double(r[j].t_ps);
        return -1;
    }
    for (int j = i; j >= 1; --j)
        if (r[size_t(j)].clase != r[size_t(j - 1)].clase && double(r[size_t(j)].t_ps) < t_ps)
            return double(r[size_t(j)].t_ps);
    return -1;
}

bool HistoriaOndas::extremos(int k, double t0, double t1, double& mn, double& mx) const
{
    bool hay = false;
    auto mira = [&](double t) {
        const Valor v = valor(k, t);
        if (!v.hay || v.z()) return;
        if (!hay) { mn = mx = v.v; hay = true; }
        else { mn = std::min(mn, v.v); mx = std::max(mx, v.v); }
    };
    mira(t0);
    mira(t1);
    const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
    for (int j = std::max(indice(k, t0), 0); j < int(r.size()) && double(r[size_t(j)].t_ps) <= t1; ++j) {
        const double t = double(r[size_t(j)].t_ps);
        if (t >= t0) { mira(t); if (t > t0) mira(t - 0.5); }
    }
    return hay;
}

HistoriaOndas::Medidas HistoriaOndas::mide(int k, double t0, double t1) const
{
    Medidas m;
    if (k < 0 || k >= n_sondas() || t1 <= t0) return m;
    const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
    std::vector<double> sube, baja;
    for (int j = std::max(indice(k, t0), 0) + 1; j < int(r.size()); ++j) {
        const Cambio& c = r[size_t(j)];
        if (double(c.t_ps) > t1) break;
        if (double(c.t_ps) <= t0) continue;
        const quint8 a = r[size_t(j - 1)].clase;
        if (a == CC_0 && c.clase == CC_1) sube.push_back(double(c.t_ps));
        else if (a == CC_1 && c.clase == CC_0) baja.push_back(double(c.t_ps));
    }
    m.subidas = int(sube.size());
    m.bajadas = int(baja.size());
    if (sube.size() >= 2) {
        m.periodo_ps = (sube.back() - sube.front()) / double(sube.size() - 1);
        m.frecuencia_hz = 1e12 / m.periodo_ps;
        // A 1 en los periodos enteros: de la primera subida a la última
        double alto = 0;
        bool hay_pulso = false;
        for (double s : sube) {
            auto it = std::upper_bound(baja.begin(), baja.end(), s);
            if (it == baja.end()) break;
            const double w = *it - s;
            if (*it <= sube.back()) alto += w;
            if (!hay_pulso) { m.pulso_min_ps = m.pulso_max_ps = w; hay_pulso = true; }
            else { m.pulso_min_ps = std::min(m.pulso_min_ps, w); m.pulso_max_ps = std::max(m.pulso_max_ps, w); }
        }
        m.ciclo = alto / (sube.back() - sube.front());
    }
    return m;
}

bool HistoriaOndas::en_hueco(double t0, double t1) const
{
    for (const Hueco& h : huecos_)
        if (double(h.desde) < t1 && double(h.hasta) > t0) return true;
    return false;
}

std::size_t HistoriaOndas::bytes() const
{
    std::size_t n = 0;
    for (const Sonda& s : sondas_) n += s.regs.capacity() * sizeof(Cambio);
    return n;
}

void HistoriaOndas::recorta()
{
    std::size_t usado = 0;
    for (const Sonda& s : sondas_) usado += s.regs.size() * sizeof(Cambio);
    while (usado > presupuesto_ && t_hasta_ > t_inicio_ + 4) {
        const quint64 corte = t_inicio_ + (t_hasta_ - t_inicio_) / 4;
        usado = 0;
        for (int k = 0; k < n_sondas(); ++k) {
            std::vector<Cambio>& r = sondas_[size_t(k)].regs;
            const int i = indice(k, double(corte));
            if (i > 0 || (i == 0 && r[0].t_ps < corte)) {
                // El que está en vigor en el corte, movido al corte con su
                // valor allí: lo de después sigue igual (una recta sale de él)
                const Valor v = valor(k, double(corte));
                Cambio c = r[size_t(i)];
                if (c.clase == CC_EXPONENCIAL) c.valor = float(en_su_ley(c, double(corte)));
                else if (es_analogica(c.clase)) { c.clase = CC_ANALOGICA; c.valor = float(v.v); }
                c.t_ps = corte;
                r[size_t(i)] = c;
                r.erase(r.begin(), r.begin() + i);
                olvidados_ += quint64(i);
                r.shrink_to_fit();
            }
            usado += r.size() * sizeof(Cambio);
        }
        QVector<Hueco> h;
        for (const Hueco& x : huecos_)
            if (x.hasta > corte) h.push_back({std::max(x.desde, corte), x.hasta});
        huecos_ = h;
        t_inicio_ = corte;
    }
}

// --- El VCD ----------------------------------------------------------------
bool HistoriaOndas::exporta_vcd(const QString& ruta, QString* error, double paso_ps) const
{
    QSaveFile f(ruta);
    // Sin QIODevice::Text: con LF también en Windows, como el --vcd de mcu-sim
    // (el mismo fichero en todas partes, y comparable byte a byte)
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QTextStream o(&f);
    o << "$version mcu-sim-gui, analizador logico $end\n$timescale 1ps $end\n";
    // Los identificadores, como los de mcu-sim: base 94 desde '!'
    auto ident = [](int i) {
        QString s;
        do { s += QChar(char(33 + i % 94)); i /= 94; } while (i > 0);
        return s;
    };
    // Los ámbitos: «N/u0.PA5» va en N > u0, como PA5
    struct Var { QStringList ambito; QString nombre, id; bool real; };
    QVector<Var> vars;
    QHash<QString, int> vistos;
    for (int k = 0; k < n_sondas(); ++k) {
        QStringList partes = nombre(k).split(QRegularExpression(QStringLiteral("[/.]")),
                                             Qt::SkipEmptyParts);
        if (partes.isEmpty()) partes << QStringLiteral("sonda%1").arg(k);
        Var v;
        v.nombre = partes.takeLast();
        v.ambito = partes;
        v.real = analogica(k);
        const QString clave = v.ambito.join(QLatin1Char('.')) + QLatin1Char('.') + v.nombre;
        if (vistos.contains(clave)) v.nombre += v.real ? QStringLiteral("_v") : QStringLiteral("_d");
        vistos.insert(clave, k);
        v.id = ident(k);
        vars.push_back(v);
    }
    // En orden de ámbito, abriendo y cerrando
    QVector<int> orden(vars.size());
    for (int i = 0; i < orden.size(); ++i) orden[i] = i;
    std::stable_sort(orden.begin(), orden.end(), [&](int a, int b) {
        return vars[a].ambito.join(QLatin1Char('.')) < vars[b].ambito.join(QLatin1Char('.'));
    });
    o << "$scope module captura $end\n";
    QStringList abierto;
    for (int i : orden) {
        const QStringList& a = vars[i].ambito;
        int comun = 0;
        while (comun < abierto.size() && comun < a.size() && abierto[comun] == a[comun]) ++comun;
        for (int j = abierto.size(); j > comun; --j) o << "$upscope $end\n";
        for (int j = comun; j < a.size(); ++j) o << "$scope module " << a[j] << " $end\n";
        abierto = a;
        o << "$var " << (vars[i].real ? "real 64 " : "wire 1 ") << vars[i].id << ' ' << vars[i].nombre
          << " $end\n";
    }
    for (int j = 0; j < abierto.size(); ++j) o << "$upscope $end\n";
    o << "$upscope $end\n$enddefinitions $end\n";

    // Los cambios, de todas, en orden de tiempo
    struct Ev { quint64 t; int k; QString v; };
    std::vector<Ev> ev;
    auto texto_de = [&](int k, double v, quint8 clase) {
        if (vars[k].real) {
            if (clase == CC_Z) return QStringLiteral("r0 ");   // un real no tiene z
            return QStringLiteral("r%1 ").arg(v, 0, 'g', 9);
        }
        return clase == CC_Z ? QStringLiteral("z") : clase == CC_1 ? QStringLiteral("1") : QStringLiteral("0");
    };
    for (int k = 0; k < n_sondas(); ++k) {
        const std::vector<Cambio>& r = sondas_[size_t(k)].regs;
        for (size_t j = 0; j < r.size(); ++j) {
            const Cambio& c = r[j];
            const quint64 fin = j + 1 < r.size() ? r[j + 1].t_ps : t_hasta_;
            if (vars[k].real && (c.clase == CC_EXPONENCIAL ||
                                 (j + 1 < r.size() && r[j + 1].clase == CC_RECTA))) {
                // Una ley o una recta: muestreada, como mucho 100 000 puntos
                const double paso = std::max(paso_ps, double(fin - c.t_ps) / 100000.0);
                for (double t = double(c.t_ps); t < double(fin); t += paso)
                    ev.push_back({quint64(t), k, texto_de(k, valor(k, t).v, c.clase)});
            } else {
                ev.push_back({c.t_ps, k, texto_de(k, valor(k, double(c.t_ps)).v, c.clase)});
            }
        }
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    QVector<QString> ultimo(n_sondas());
    bool primero = true;
    quint64 t_escrito = 0;
    for (const Ev& e : ev) {
        if (ultimo[e.k] == e.v) continue;
        ultimo[e.k] = e.v;
        if (primero || e.t != t_escrito) {
            o << '#' << e.t << '\n';
            t_escrito = e.t;
            primero = false;
        }
        o << e.v << vars[e.k].id << '\n';
    }
    if (!primero && t_hasta_ > t_escrito) o << '#' << t_hasta_ << '\n';
    o.flush();
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

} // namespace mcusim
