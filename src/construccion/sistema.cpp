#include "sistema.h"

#include "carpetas_busqueda.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>

#include "ficha.h"
#include "importa.h"

namespace mcusim::build {

namespace {

// --- Números y atributos ------------------------------------------------------

QString n(double v)
{
    QString s = QString::number(std::round(v * 100) / 100, 'f', 2);
    while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.'))))
        s.chop(1);
    return s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

QString des(QString v)
{
    v.replace(QLatin1String("&quot;"), QLatin1String("\""));
    v.replace(QLatin1String("&apos;"), QLatin1String("'"));
    v.replace(QLatin1String("&lt;"), QLatin1String("<"));
    v.replace(QLatin1String("&gt;"), QLatin1String(">"));
    v.replace(QLatin1String("&amp;"), QLatin1String("&"));
    return v;
}

QString leer(const QString& ruta)
{
    QFile f(ruta);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// --- El escáner: los hijos de la raíz, con dónde está cada uno ----------------

struct Elem {
    QString tag;
    int ini = 0, fin = 0;        // el elemento entero
    int fin_tag = 0;             // tras el '>' de su etiqueta de apertura
    int linea_ini = 0, linea_fin = 0;   // la línea entera, si va solo en ella
    QVector<QPair<QString, QString>> atrs;
    QString interior;            // lo de dentro, si no es <x/>
    QString atr(const QString& n) const
    {
        for (const auto& a : atrs)
            if (a.first == n) return a.second;
        return {};
    }
    bool tiene(const QString& n) const
    {
        for (const auto& a : atrs)
            if (a.first == n) return true;
        return false;
    }
};

struct Escaneo {
    Elem raiz;
    int cierre = -1;             // dónde empieza </raiz>
    QVector<Elem> hijos;
    QString error;
};

QVector<QPair<QString, QString>> atributos_de(const QString& etiqueta)
{
    static const QRegularExpression re(QStringLiteral("([A-Za-z_][\\w.-]*)\\s*=\\s*\"([^\"]*)\""));
    QVector<QPair<QString, QString>> out;
    auto it = re.globalMatch(etiqueta);
    while (it.hasNext()) {
        const auto m = it.next();
        out.push_back({m.captured(1), des(m.captured(2))});
    }
    return out;
}

Escaneo escanea(const QString& t)
{
    Escaneo e;
    auto blancos = [&](int p) {
        while (p < t.size() && t[p].isSpace()) ++p;
        return p;
    };
    // La raíz: tras la declaración y los comentarios
    int p = 0;
    for (;;) {
        p = blancos(p);
        if (t.mid(p, 5) == QLatin1String("<?xml")) {
            const int f = int(t.indexOf(QLatin1String("?>"), p));
            if (f < 0) break;
            p = f + 2;
        } else if (t.mid(p, 4) == QLatin1String("<!--")) {
            const int f = int(t.indexOf(QLatin1String("-->"), p));
            if (f < 0) break;
            p = f + 3;
        } else {
            break;
        }
    }
    if (p >= t.size() || t[p] != QLatin1Char('<')) {
        e.error = QStringLiteral("no hay elemento raíz");
        return e;
    }
    auto nombre_en = [&](int q) {
        int k = q + 1;
        while (k < t.size() && (t[k].isLetterOrNumber() || t[k] == QLatin1Char('_'))) ++k;
        return t.mid(q + 1, k - q - 1);
    };
    e.raiz.tag = nombre_en(p);
    e.raiz.ini = p;
    const int ft = int(t.indexOf(QLatin1Char('>'), p));
    if (ft < 0) {
        e.error = QStringLiteral("la raíz no se cierra");
        return e;
    }
    e.raiz.fin_tag = ft + 1;
    e.raiz.atrs = atributos_de(t.mid(p, ft + 1 - p));
    e.cierre = int(t.lastIndexOf(QStringLiteral("</%1>").arg(e.raiz.tag)));
    if (e.cierre < 0) {
        e.error = QStringLiteral("falta </%1>").arg(e.raiz.tag);
        return e;
    }
    // Los hijos
    for (p = e.raiz.fin_tag; (p = blancos(p)) < e.cierre;) {
        if (t.mid(p, 4) == QLatin1String("<!--")) {
            const int f = int(t.indexOf(QLatin1String("-->"), p));
            if (f < 0) break;
            p = f + 3;
            continue;
        }
        if (t[p] != QLatin1Char('<')) {
            ++p;
            continue;
        }
        Elem h;
        h.tag = nombre_en(p);
        h.ini = p;
        const int f = int(t.indexOf(QLatin1Char('>'), p));
        if (f < 0) break;
        h.fin_tag = f + 1;
        const QString apertura = t.mid(p, f + 1 - p);
        h.atrs = atributos_de(apertura);
        if (apertura.endsWith(QLatin1String("/>"))) {
            h.fin = f + 1;
        } else {
            const int c = int(t.indexOf(QStringLiteral("</%1>").arg(h.tag), f));
            if (c < 0) {
                e.error = QStringLiteral("<%1> sin cerrar").arg(h.tag);
                return e;
            }
            h.interior = t.mid(f + 1, c - f - 1);
            h.fin = c + h.tag.size() + 3;
        }
        // ¿Va solo en su línea (con, como mucho, un comentario detrás)?
        int li = h.ini;
        while (li > 0 && (t[li - 1] == QLatin1Char(' ') || t[li - 1] == QLatin1Char('\t'))) --li;
        const bool empieza = li == 0 || t[li - 1] == QLatin1Char('\n');
        int lf = h.fin;
        for (;;) {
            while (lf < t.size() && (t[lf] == QLatin1Char(' ') || t[lf] == QLatin1Char('\t'))) ++lf;
            if (t.mid(lf, 4) == QLatin1String("<!--")) {
                const int c = int(t.indexOf(QLatin1String("-->"), lf));
                if (c < 0 || t.mid(lf, c - lf).contains(QLatin1Char('\n'))) break;
                lf = c + 3;
                continue;
            }
            break;
        }
        const bool acaba = lf >= t.size() || t[lf] == QLatin1Char('\n');
        if (empieza && acaba) {
            h.linea_ini = li;
            h.linea_fin = lf < t.size() ? lf + 1 : lf;
        } else {
            h.linea_ini = h.ini;
            h.linea_fin = h.fin;
        }
        e.hijos.push_back(h);
        p = h.fin;
    }
    return e;
}

// Pone (o quita, con nullopt) un atributo en el texto de una etiqueta
QString pon_atributo(QString etiqueta, const QString& nombre, const std::optional<QString>& v)
{
    const QRegularExpression re(QStringLiteral("(\\s+)%1\\s*=\\s*\"[^\"]*\"").arg(QRegularExpression::escape(nombre)));
    const auto m = re.match(etiqueta);
    if (m.hasMatch()) {
        if (v) etiqueta.replace(m.capturedStart(), m.capturedLength(),
                                m.captured(1) + nombre + QStringLiteral("=\"") + v->toHtmlEscaped() + QLatin1Char('"'));
        else etiqueta.remove(m.capturedStart(), m.capturedLength());
        return etiqueta;
    }
    if (!v) return etiqueta;
    int k = int(etiqueta.size()) - 1;                  // antes de '>' o de '/>'
    if (etiqueta.endsWith(QLatin1String("/>"))) --k;
    while (k > 0 && etiqueta[k - 1].isSpace()) --k;
    etiqueta.insert(k, QLatin1Char(' ') + nombre + QStringLiteral("=\"") + v->toHtmlEscaped() + QLatin1Char('"'));
    return etiqueta;
}

QString codos_txt(const QVector<double>& cs)
{
    QStringList l;
    for (double v : cs) l << n(v);
    return l.join(QLatin1Char(' '));
}

QVector<double> codos_de(const QString& s)
{
    QVector<double> out;
    for (const QString& v : s.split(QLatin1Char(' '), Qt::SkipEmptyParts)) out << v.toDouble();
    return out;
}

} // namespace

// --- El modelo ----------------------------------------------------------------

bool PlacaSis::operator==(const PlacaSis& o) const
{
    return id == o.id && fichero == o.fichero && ruta == o.ruta && ilustracion == o.ilustracion &&
           dentro == o.dentro && texto_dentro == o.texto_dentro && con_sitio == o.con_sitio && pos == o.pos &&
           giro == o.giro && escala == o.escala;
}

QString McuSis::atributo(const QString& nm) const
{
    for (const auto& a : atributos)
        if (a.first == nm) return a.second;
    return {};
}

void McuSis::pon(const QString& nm, const QString& v)
{
    for (int k = 0; k < atributos.size(); ++k)
        if (atributos[k].first == nm) {
            if (v.isEmpty()) atributos.removeAt(k);
            else atributos[k].second = v;
            return;
        }
    if (!v.isEmpty()) atributos.push_back({nm, v});
}

int Sistema::indice(const QString& id) const
{
    for (int i = 0; i < placas.size(); ++i)
        if (placas[i].id == id) return i;
    return -1;
}
PlacaSis* Sistema::placa(const QString& id)
{
    const int i = indice(id);
    return i < 0 ? nullptr : &placas[i];
}
const PlacaSis* Sistema::placa(const QString& id) const
{
    const int i = indice(id);
    return i < 0 ? nullptr : &placas[i];
}
const RutaSis* Sistema::ruta(const QString& l) const
{
    for (const RutaSis& r : rutas)
        if (r.linea == l) return &r;
    return nullptr;
}
McuSis* Sistema::mcu(const QString& ref)
{
    for (McuSis& m : mcus)
        if (m.ref == ref) return &m;
    return nullptr;
}
const McuSis* Sistema::mcu(const QString& ref) const
{
    for (const McuSis& m : mcus)
        if (m.ref == ref) return &m;
    return nullptr;
}

static QString placa_de(const QString& ref) { return ref.section(QLatin1Char('/'), 0, 0); }

void Sistema::quita_linea(const QString& l)
{
    for (int k = int(rutas.size()) - 1; k >= 0; --k)
        if (rutas[k].linea == l) rutas.removeAt(k);
    ocultas.remove(l);
}

void Sistema::quita_placa(const QString& id)
{
    const int i = indice(id);
    if (i < 0) return;
    placas.removeAt(i);
    for (int k = int(hilos.size()) - 1; k >= 0; --k)
        if (placa_de(hilos[k].a) == id || placa_de(hilos[k].b) == id) {
            quita_linea(hilos[k].linea());
            hilos.removeAt(k);
        }
    for (int k = int(acoples.size()) - 1; k >= 0; --k) {
        bool suyo = false;
        for (const QString& c : acoples[k].conectores) suyo = suyo || placa_de(c) == id;
        if (suyo) {
            quita_linea(acoples[k].linea());
            acoples.removeAt(k);
        }
    }
    for (int k = int(mcus.size()) - 1; k >= 0; --k)
        if (placa_de(mcus[k].ref) == id) mcus.removeAt(k);
}

void Sistema::renombra(const QString& viejo, const QString& nuevo)
{
    PlacaSis* p = placa(viejo);
    if (!p) return;
    p->id = nuevo;
    auto cambia = [&](QString& r) {
        if (placa_de(r) == viejo) r = nuevo + r.mid(viejo.size());
    };
    QMap<QString, QString> lineas_nuevas;
    for (HiloSis& h : hilos) {
        const QString antes = h.linea();
        cambia(h.a);
        cambia(h.b);
        lineas_nuevas.insert(antes, h.linea());
    }
    for (AcopleSis& a : acoples) {
        const QString antes = a.linea();
        for (QString& c : a.conectores) cambia(c);
        lineas_nuevas.insert(antes, a.linea());
    }
    for (McuSis& m : mcus) cambia(m.ref);
    for (RutaSis& r : rutas) r.linea = lineas_nuevas.value(r.linea, r.linea);
    QSet<QString> o;
    for (const QString& l : std::as_const(ocultas)) o.insert(lineas_nuevas.value(l, l));
    ocultas = o;
}

QStringList Sistema::lineas() const
{
    QStringList l;
    for (const AcopleSis& a : acoples) l << a.linea();
    for (const HiloSis& h : hilos) l << h.linea();
    return l;
}

bool Sistema::operator==(const Sistema& o) const
{
    return nombre == o.nombre && lienzo == o.lienzo && placas == o.placas && acoples == o.acoples &&
           hilos == o.hilos && mcus == o.mcus && rutas == o.rutas && ocultas == o.ocultas &&
           texto == o.texto && carpeta == o.carpeta;
}

QString motivo_id_placa(const Sistema& s, const QString& id)
{
    if (id.isEmpty()) return QStringLiteral("el id está vacío");
    static const QRegularExpression forma(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (!forma.match(id).hasMatch())
        return QStringLiteral("«%1»: empieza por letra o _ y sigue con letras, cifras o _ (sin «/» ni «.»)").arg(id);
    if (s.indice(id) >= 0) return QStringLiteral("ya hay una placa «%1»").arg(id);
    return {};
}

QString id_placa_libre(const Sistema& s, const QString& nombre)
{
    // La inicial del nombre, en mayúscula; si está, la siguiente letra libre
    const QChar c = nombre.isEmpty() ? QLatin1Char('A') : nombre.front().toUpper();
    if (c.isLetter() && motivo_id_placa(s, QString(c)).isEmpty()) return QString(c);
    for (char l = 'A'; l <= 'Z'; ++l)
        if (motivo_id_placa(s, QString(QLatin1Char(l))).isEmpty()) return QString(QLatin1Char(l));
    for (int k = 1;; ++k)
        if (motivo_id_placa(s, QStringLiteral("P%1").arg(k)).isEmpty()) return QStringLiteral("P%1").arg(k);
}

bool es_sistema(const QString& texto)
{
    const Escaneo e = escanea(texto);
    return e.error.isEmpty() && e.raiz.tag == QLatin1String("sistema");
}

// --- Leer ---------------------------------------------------------------------

Sistema lee_sistema(const QString& texto, const QString& carpeta, QString* error)
{
    Sistema s;
    const Escaneo e = escanea(texto);
    auto falla = [&](const QString& m) {
        if (error) *error = m;
        return Sistema();
    };
    if (!e.error.isEmpty()) return falla(e.error);
    if (e.raiz.tag != QLatin1String("sistema")) return falla(QStringLiteral("la raíz no es <sistema>"));
    s.texto = texto;
    s.carpeta = carpeta;
    s.nombre = e.raiz.atr(QStringLiteral("nombre"));
    if (e.raiz.tiene(QStringLiteral("lienzo"))) {
        const QStringList v = e.raiz.atr(QStringLiteral("lienzo")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (v.size() == 4) s.lienzo = QRectF(v[0].toDouble(), v[1].toDouble(), v[2].toDouble(), v[3].toDouble());
    }
    for (const Elem& h : e.hijos) {
        if (h.tag == QLatin1String("placa")) {
            PlacaSis p;
            p.id = h.atr(QStringLiteral("id"));
            p.fichero = h.atr(QStringLiteral("fichero"));
            p.dentro = !h.tiene(QStringLiteral("fichero"));
            if (p.dentro) p.texto_dentro = texto.mid(h.ini, h.fin - h.ini);
            else {
                // Junto al sistema y, si no, en las carpetas de búsqueda, en su
                // orden (carpetas_busqueda.h): puede ir solo el nombre
                p.ruta = busca_placa(p.fichero, carpeta, carpetas_globales());
                if (p.ruta.isEmpty()) p.ruta = QDir::cleanPath(QDir(carpeta).absoluteFilePath(p.fichero));
            }
            p.ilustracion = h.atr(QStringLiteral("ilustracion"));
            if (h.tiene(QStringLiteral("x")) && h.tiene(QStringLiteral("y"))) {
                p.con_sitio = true;
                p.pos = QPointF(h.atr(QStringLiteral("x")).toDouble(), h.atr(QStringLiteral("y")).toDouble());
            }
            if (h.tiene(QStringLiteral("giro"))) p.giro = h.atr(QStringLiteral("giro")).toInt();
            if (h.tiene(QStringLiteral("escala"))) p.escala = h.atr(QStringLiteral("escala")).toDouble();
            s.placas.push_back(p);
        } else if (h.tag == QLatin1String("acopla")) {
            AcopleSis a;
            if (h.tiene(QStringLiteral("conectores"))) {
                a.pila = true;
                a.conectores = h.atr(QStringLiteral("conectores")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            } else {
                a.conectores << h.atr(QStringLiteral("a")) << h.atr(QStringLiteral("b"));
            }
            a.espejo = h.atr(QStringLiteral("espejo")) == QLatin1String("si");
            a.primer_pin = h.atr(QStringLiteral("primer_pin"));
            a.giro = h.atr(QStringLiteral("giro")) == QLatin1String("180");
            s.acoples.push_back(a);
        } else if (h.tag == QLatin1String("hilo")) {
            s.hilos.push_back({h.atr(QStringLiteral("a")), h.atr(QStringLiteral("b"))});
        } else if (h.tag == QLatin1String("mcu")) {
            McuSis m;
            m.ref = h.atr(QStringLiteral("ref"));
            for (const auto& a : h.atrs)
                if (a.first != QLatin1String("ref")) m.atributos.push_back(a);
            s.mcus.push_back(m);
        } else if (h.tag == QLatin1String("ruta")) {
            RutaSis r;
            r.linea = h.atr(QStringLiteral("linea"));
            r.horizontal = h.atr(QStringLiteral("eje")) != QLatin1String("v");
            r.codos = codos_de(h.atr(QStringLiteral("codos")));
            s.rutas.push_back(r);
        } else if (h.tag == QLatin1String("build")) {
            static const QRegularExpression re(QStringLiteral("<linea\\b[^>]*>"));
            auto it = re.globalMatch(h.interior);
            while (it.hasNext()) {
                const auto at = atributos_de(it.next().captured(0));
                QString l, v;
                for (const auto& a : at) {
                    if (a.first == QLatin1String("linea")) l = a.second;
                    if (a.first == QLatin1String("visible")) v = a.second;
                }
                if (v == QLatin1String("no")) s.ocultas.insert(l);
            }
        }
        // <memoria>, <jumper> y lo demás: se quedan en el texto, sin tocar
    }
    return s;
}

// --- Escribir -----------------------------------------------------------------

QString texto_sistema(const Sistema& s, const QString& carpeta_destino, bool absolutas)
{
    const QString carpeta = carpeta_destino.isEmpty() ? s.carpeta : carpeta_destino;
    const QString base = !s.texto.isEmpty()
        ? s.texto
        : QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                         "<!-- %1: sistema hecho con mcu-sim-build (doc/analisis_build.md de mcu-sim).\n"
                         "     Las placas, sus acoples y sus hilos; x, y, giro y escala de cada\n"
                         "     <placa id> y las <ruta> son la disposicion de mcu-sim-gui. -->\n"
                         "<sistema nombre=\"%1\">\n</sistema>\n").arg(s.nombre.toHtmlEscaped());
    const Escaneo e = escanea(base);
    if (!e.error.isEmpty()) return base;
    const Sistema antes = lee_sistema(base, s.carpeta);
    struct Edicion {
        int ini, fin;
        QString texto;
    };
    QVector<Edicion> eds;

    // El fichero de una placa, como se escribe aquí
    auto fichero_de = [&](const PlacaSis& p) -> QString {
        if (absolutas) return p.ruta;
        const PlacaSis* a = antes.placa(p.id);
        if (a && !a->dentro && a->ruta == p.ruta && QDir::cleanPath(carpeta) == QDir::cleanPath(s.carpeta) &&
            !p.fichero.isEmpty())
            return p.fichero;
        // Una placa nueva, o el sistema en otra carpeta: SOLO SU NOMBRE si así
        // se encuentra -junto al sistema o en las carpetas de búsqueda, sin
        // otra del mismo nombre antes-; si no, la ruta relativa de siempre
        const QString n = nombre_si_se_encuentra(p.ruta, carpeta, carpetas_globales());
        if (!n.isEmpty()) return n;
        // Con las carpetas como están en el disco, como las resuelve mcu-sim
        return ruta_relativa(carpeta, p.ruta);
    };
    auto ilustracion_de = [&](const PlacaSis& p) -> QString {
        if (p.ilustracion.isEmpty() || !absolutas) return p.ilustracion;
        return QDir::cleanPath(QDir(s.carpeta).absoluteFilePath(p.ilustracion));
    };
    auto opt = [](bool si, const QString& v) { return si ? std::optional<QString>(v) : std::nullopt; };
    // Los atributos de una <placa id> sobre su etiqueta
    auto etiqueta_placa = [&](QString et, const PlacaSis& p) {
        if (!p.dentro) et = pon_atributo(et, QStringLiteral("fichero"), fichero_de(p));
        const QString il = ilustracion_de(p);
        et = pon_atributo(et, QStringLiteral("ilustracion"), opt(!il.isEmpty(), il));
        et = pon_atributo(et, QStringLiteral("x"), opt(p.con_sitio, n(p.pos.x())));
        et = pon_atributo(et, QStringLiteral("y"), opt(p.con_sitio, n(p.pos.y())));
        et = pon_atributo(et, QStringLiteral("giro"), opt(p.giro.has_value(), QString::number(p.giro.value_or(0))));
        et = pon_atributo(et, QStringLiteral("escala"), opt(p.escala.has_value(), n(p.escala.value_or(1))));
        return et;
    };
    auto etiqueta_acople = [&](const AcopleSis& a) {
        QString et = a.pila || a.conectores.size() > 2
            ? QStringLiteral("<acopla conectores=\"%1\"/>").arg(a.conectores.join(QLatin1Char(' ')).toHtmlEscaped())
            : QStringLiteral("<acopla a=\"%1\" b=\"%2\"/>").arg(a.conectores.value(0).toHtmlEscaped(),
                                                                a.conectores.value(1).toHtmlEscaped());
        et = pon_atributo(et, QStringLiteral("espejo"), opt(a.espejo, QStringLiteral("si")));
        et = pon_atributo(et, QStringLiteral("giro"), opt(a.giro, QStringLiteral("180")));
        return pon_atributo(et, QStringLiteral("primer_pin"), opt(!a.primer_pin.isEmpty(), a.primer_pin));
    };
    auto etiqueta_mcu = [&](QString et, const McuSis& m, const McuSis* viejo) {
        if (viejo)
            for (const auto& a : viejo->atributos)
                if (m.atributo(a.first).isEmpty()) et = pon_atributo(et, a.first, std::nullopt);
        for (const auto& a : m.atributos) et = pon_atributo(et, a.first, a.second);
        return et;
    };
    auto etiqueta_ruta = [&](QString et, const RutaSis& r) {
        et = pon_atributo(et, QStringLiteral("linea"), r.linea);
        et = pon_atributo(et, QStringLiteral("eje"), r.horizontal ? QStringLiteral("h") : QStringLiteral("v"));
        return pon_atributo(et, QStringLiteral("codos"), opt(!r.codos.isEmpty(), codos_txt(r.codos)));
    };
    auto reemplaza_etiqueta = [&](const Elem& h, const QString& nueva) {
        const QString vieja = base.mid(h.ini, h.fin_tag - h.ini);
        if (nueva != vieja) eds.push_back({h.ini, h.fin_tag, nueva});
    };
    auto borra = [&](const Elem& h) { eds.push_back({h.linea_ini, h.linea_fin, QString()}); };

    // La raíz
    {
        QString et = base.mid(e.raiz.ini, e.raiz.fin_tag - e.raiz.ini);
        et = pon_atributo(et, QStringLiteral("nombre"), s.nombre);
        et = pon_atributo(et, QStringLiteral("lienzo"),
                          opt(s.lienzo.has_value(), s.lienzo ? QStringLiteral("%1 %2 %3 %4")
                                                                    .arg(n(s.lienzo->x()), n(s.lienzo->y()),
                                                                         n(s.lienzo->width()), n(s.lienzo->height()))
                                                              : QString()));
        if (et != base.mid(e.raiz.ini, e.raiz.fin_tag - e.raiz.ini)) eds.push_back({e.raiz.ini, e.raiz.fin_tag, et});
    }
    // Lo que estaba: se queda, se cambia o se quita
    auto hilo_esta = [&](const QString& a, const QString& b) {
        for (const HiloSis& h : s.hilos)
            if ((h.a == a && h.b == b) || (h.a == b && h.b == a)) return true;
        return false;
    };
    auto acople_de = [&](const QStringList& cs) -> const AcopleSis* {
        for (const AcopleSis& a : s.acoples)
            if (a.conectores == cs) return &a;
        return nullptr;
    };
    const bool build_cambia = s.ocultas != antes.ocultas;
    QVector<const Elem*> ultimo(6, nullptr);      // placa, acopla, hilo, mcu, ruta, build
    auto grupo = [](const QString& tag) {
        static const QStringList g = {QStringLiteral("placa"), QStringLiteral("acopla"), QStringLiteral("hilo"),
                                      QStringLiteral("mcu"), QStringLiteral("ruta"), QStringLiteral("build")};
        return int(g.indexOf(tag));
    };
    QString sangria = QStringLiteral("  ");
    bool sangria_vista = false;
    for (const Elem& h : e.hijos) {
        const int g = grupo(h.tag);
        if (g >= 0 && g < 5) ultimo[g] = &h;
        if (!sangria_vista && h.linea_ini < h.ini) {
            sangria = base.mid(h.linea_ini, h.ini - h.linea_ini);
            sangria_vista = true;
        }
        if (h.tag == QLatin1String("placa")) {
            const PlacaSis* p = s.placa(h.atr(QStringLiteral("id")));
            const PlacaSis* a = antes.placa(h.atr(QStringLiteral("id")));
            if (!p) borra(h);
            else if (!(a && *a == *p) || absolutas || QDir::cleanPath(carpeta) != QDir::cleanPath(s.carpeta))
                reemplaza_etiqueta(h, etiqueta_placa(base.mid(h.ini, h.fin_tag - h.ini), *p));
        } else if (h.tag == QLatin1String("hilo")) {
            if (!hilo_esta(h.atr(QStringLiteral("a")), h.atr(QStringLiteral("b")))) borra(h);
        } else if (h.tag == QLatin1String("acopla")) {
            QStringList cs = h.tiene(QStringLiteral("conectores"))
                ? h.atr(QStringLiteral("conectores")).split(QLatin1Char(' '), Qt::SkipEmptyParts)
                : QStringList{h.atr(QStringLiteral("a")), h.atr(QStringLiteral("b"))};
            const AcopleSis* a = acople_de(cs);
            if (!a) borra(h);
            else reemplaza_etiqueta(h, pon_atributo(pon_atributo(pon_atributo(base.mid(h.ini, h.fin_tag - h.ini),
                                                                              QStringLiteral("espejo"),
                                                                              opt(a->espejo, QStringLiteral("si"))),
                                                                 QStringLiteral("giro"),
                                                                 opt(a->giro, QStringLiteral("180"))),
                                                    QStringLiteral("primer_pin"),
                                                    opt(!a->primer_pin.isEmpty(), a->primer_pin)));
        } else if (h.tag == QLatin1String("mcu")) {
            const McuSis* m = s.mcu(h.atr(QStringLiteral("ref")));
            McuSis viejo;
            for (const auto& at : h.atrs)
                if (at.first != QLatin1String("ref")) viejo.atributos.push_back(at);
            if (!m) borra(h);
            else if (!(m->atributos == viejo.atributos))
                reemplaza_etiqueta(h, etiqueta_mcu(base.mid(h.ini, h.fin_tag - h.ini), *m, &viejo));
        } else if (h.tag == QLatin1String("ruta")) {
            const RutaSis* r = s.ruta(h.atr(QStringLiteral("linea")));
            const RutaSis* a = antes.ruta(h.atr(QStringLiteral("linea")));
            if (!r) borra(h);
            else if (!(a && *a == *r)) reemplaza_etiqueta(h, etiqueta_ruta(base.mid(h.ini, h.fin_tag - h.ini), *r));
        } else if (h.tag == QLatin1String("build")) {
            if (build_cambia) borra(h);
            else ultimo[5] = &h;
        }
    }
    // Lo nuevo, detrás del último de su grupo (o del grupo de antes)
    QMap<int, QString> nuevo;     // grupo -> líneas
    for (const PlacaSis& p : s.placas)
        if (!antes.placa(p.id)) {
            if (p.dentro) nuevo[0] += sangria + p.texto_dentro + QLatin1Char('\n');
            else nuevo[0] += sangria + etiqueta_placa(QStringLiteral("<placa id=\"%1\"/>").arg(p.id.toHtmlEscaped()), p) +
                             QLatin1Char('\n');
        }
    for (const AcopleSis& a : s.acoples) {
        bool estaba = false;
        for (const AcopleSis& b : antes.acoples) estaba = estaba || b.conectores == a.conectores;
        if (!estaba) nuevo[1] += sangria + etiqueta_acople(a) + QLatin1Char('\n');
    }
    for (const HiloSis& h : s.hilos) {
        bool estaba = false;
        for (const HiloSis& b : antes.hilos) estaba = estaba || (b.a == h.a && b.b == h.b) || (b.a == h.b && b.b == h.a);
        if (!estaba)
            nuevo[2] += sangria + QStringLiteral("<hilo a=\"%1\" b=\"%2\"/>\n").arg(h.a.toHtmlEscaped(), h.b.toHtmlEscaped());
    }
    for (const McuSis& m : s.mcus) {
        bool estaba = false;
        for (const McuSis& b : antes.mcus) estaba = estaba || b.ref == m.ref;
        if (!estaba)
            nuevo[3] += sangria + etiqueta_mcu(QStringLiteral("<mcu ref=\"%1\"/>").arg(m.ref.toHtmlEscaped()), m, nullptr) +
                        QLatin1Char('\n');
    }
    for (const RutaSis& r : s.rutas)
        if (!antes.ruta(r.linea))
            nuevo[4] += sangria + etiqueta_ruta(QStringLiteral("<ruta linea=\"\"/>"), r) + QLatin1Char('\n');
    if (build_cambia && !s.ocultas.isEmpty()) {
        QStringList ls(s.ocultas.cbegin(), s.ocultas.cend());
        std::sort(ls.begin(), ls.end());
        QString b = sangria + QStringLiteral("<build version=\"1\">\n");
        for (const QString& l : ls)
            b += sangria + sangria + QStringLiteral("<linea linea=\"%1\" visible=\"no\"/>\n").arg(l.toHtmlEscaped());
        b += sangria + QStringLiteral("</build>\n");
        nuevo[5] = b;
    }
    // Dónde: tras el último de su grupo; si no hay, tras el último de los de
    // antes, con una línea en blanco; si tampoco, tras la etiqueta de la raíz
    int tras_raiz = e.raiz.fin_tag;
    if (tras_raiz < base.size() && base[tras_raiz] == QLatin1Char('\n')) ++tras_raiz;
    const int cierre_linea = int(base.lastIndexOf(QLatin1Char('\n'), e.cierre - 1)) + 1;
    for (auto it = nuevo.cbegin(); it != nuevo.cend(); ++it) {
        const int g = it.key();
        int pos = -1;
        bool en_blanco = false;
        if (g == 5) {
            pos = cierre_linea;
        } else if (ultimo[g]) {
            pos = ultimo[g]->linea_fin;
        } else {
            for (int k = g - 1; k >= 0 && pos < 0; --k)
                if (ultimo[k]) pos = ultimo[k]->linea_fin;
            if (pos < 0) pos = tras_raiz;
            else en_blanco = true;
        }
        eds.push_back({pos, pos, (en_blanco ? QStringLiteral("\n") : QString()) + it.value()});
    }
    // Se aplican de atrás adelante (las inserciones en el mismo sitio, en orden)
    std::stable_sort(eds.begin(), eds.end(), [](const Edicion& a, const Edicion& b) { return a.ini > b.ini; });
    QString out = base;
    // Dos inserciones en el mismo punto: la de un grupo anterior va antes
    for (int k = 0; k < eds.size(); ++k) {
        int j = k;
        QString junto;
        while (j < eds.size() && eds[j].ini == eds[k].ini && eds[j].ini == eds[j].fin) ++j;
        if (j > k + 1) {
            for (int q = k; q < j; ++q) junto += eds[q].texto;
            out.replace(eds[k].ini, 0, junto);
            k = j - 1;
            continue;
        }
        out.replace(eds[k].ini, eds[k].fin - eds[k].ini, eds[k].texto);
    }
    return out;
}

// --- Las tarjetas -------------------------------------------------------------

const PinTarjeta* Tarjeta::pin(const QString& nm) const
{
    for (const PinTarjeta& p : pines)
        if (p.nombre == nm) return &p;
    return nullptr;
}

Tarjeta lee_tarjeta(const QString& ruta, const QString& texto_dentro, const QString& ilustracion,
                    const QString& carpeta)
{
    Tarjeta t;
    t.ruta = ruta;
    const QString texto = texto_dentro.isEmpty() ? leer(ruta) : texto_dentro;
    if (texto.isEmpty()) {
        t.error = QStringLiteral("no se puede leer %1").arg(ruta);
    }
    // La raíz: nombre, ilustracion y giro
    QString ilus;
    {
        const Escaneo e = escanea(texto);
        t.nombre = e.raiz.atr(QStringLiteral("nombre"));
        ilus = e.raiz.atr(QStringLiteral("ilustracion"));
        t.giro = e.raiz.atr(QStringLiteral("giro")).toInt();
    }
    // Los conectores y los MCU
    QString err;
    QString solo_placa = texto;
    if (!texto_dentro.isEmpty()) {
        // Una <placa id=...> de dentro: como si fuera suelta
        static const QRegularExpression re(QStringLiteral("^<placa\\b[^>]*>"));
        const auto m = re.match(solo_placa);
        if (m.hasMatch()) {
            QString et = m.captured(0);
            for (const char* a : {"id", "x", "y", "giro", "escala", "ilustracion", "revision"})
                et = pon_atributo(et, QLatin1String(a), std::nullopt);
            solo_placa.replace(0, m.capturedLength(), et);
        }
    }
    const PlacaLeida p = lee_placa(solo_placa, &err);
    if (t.nombre.isEmpty()) t.nombre = p.nombre;
    for (const PlacaLeida::Mcu& m : p.mcus) t.mcus << (m.id.isEmpty() ? QStringLiteral("u0") : m.id);
    for (const PlacaLeida::Componente& c : p.componentes)
        if (c.tipo == QLatin1String("Conector") || c.tipo == QLatin1String("Jumper")) {
            t.conectores.insert(c.id, pines_conector(c.atributos));
            t.formas.insert(c.id, geom_conector(c.atributos));
            if (c.atributos.contains(QStringLiteral("perfil")))
                t.perfiles.insert(c.id, c.atributos.value(QStringLiteral("perfil")));
        }
    // El dibujo
    QString ruta_svg;
    if (!ilustracion.isEmpty()) ruta_svg = QDir(carpeta).absoluteFilePath(ilustracion);
    else if (!ilus.isEmpty()) ruta_svg = QFileInfo(ruta).dir().absoluteFilePath(ilus);
    else if (texto_dentro.isEmpty()) ruta_svg = QFileInfo(ruta).path() + QLatin1Char('/') + QFileInfo(ruta).completeBaseName() + QStringLiteral(".svg");
    t.svg = ruta_svg.isEmpty() ? QString() : leer(ruta_svg);
    QSvgRenderer r;
    if (!t.svg.isEmpty() && r.load(t.svg.toUtf8())) {
        static const QRegularExpression w(QStringLiteral("<svg[^>]*\\swidth=\"([\\d.]+)mm\""));
        static const QRegularExpression h(QStringLiteral("<svg[^>]*\\sheight=\"([\\d.]+)mm\""));
        const QRectF vb = r.viewBoxF();
        const auto mw = w.match(t.svg), mh = h.match(t.svg);
        t.tam = mw.hasMatch() && mh.hasMatch() ? QSizeF(mw.captured(1).toDouble(), mh.captured(1).toDouble())
                                                : QSizeF(vb.width() / 10, vb.height() / 10);
        const double ex = vb.width() > 0 ? t.tam.width() / vb.width() : 0.1;
        const double ey = vb.height() > 0 ? t.tam.height() / vb.height() : 0.1;
        for (auto it = t.conectores.cbegin(); it != t.conectores.cend(); ++it)
            for (const QString& pn : it.value()) {
                const QString id = it.key() + QLatin1Char('.') + pn;
                if (!r.elementExists(id)) continue;
                const QRectF b = r.transformForElement(id).mapRect(r.boundsOnElement(id));
                t.pines.push_back({id, it.key(),
                                   QRectF((b.x() - vb.x()) * ex, (b.y() - vb.y()) * ey, b.width() * ex, b.height() * ey)});
            }
        return t;
    }
    // Sin dibujo: una caja con sus conectores, un pin cada 2,54 mm
    t.generica = true;
    const double paso = 2.54, ancho = 36;
    double y = 8;
    QString cuerpo;
    for (auto it = t.conectores.cbegin(); it != t.conectores.cend(); ++it) {
        cuerpo += QStringLiteral("  <text x=\"30\" y=\"%1\" font-size=\"22\" fill=\"#335\">%2</text>\n")
                      .arg(n(y * 10 + 18)).arg(it.key().toHtmlEscaped());
        y += 3.5;
        for (const QString& pn : it.value()) {
            const QString id = it.key() + QLatin1Char('.') + pn;
            cuerpo += QStringLiteral("  <rect id=\"%1\" x=\"40\" y=\"%2\" width=\"18\" height=\"18\" fill=\"#b8860b\"/>\n"
                                     "  <text x=\"70\" y=\"%3\" font-size=\"16\" fill=\"#333\">%4</text>\n")
                          .arg(id.toHtmlEscaped(), n(y * 10), n(y * 10 + 15), pn.toHtmlEscaped());
            t.pines.push_back({id, it.key(), QRectF(4, y, 1.8, 1.8)});
            y += paso;
        }
        y += 2;
    }
    const double alto = std::max(20.0, y + 4);
    t.tam = QSizeF(ancho, alto);
    t.svg = QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.2\" baseProfile=\"tiny\" "
                           "viewBox=\"0 0 %1 %2\" width=\"%3mm\" height=\"%4mm\">\n"
                           "  <rect x=\"5\" y=\"5\" width=\"%5\" height=\"%6\" rx=\"20\" fill=\"#1b5e3a\" stroke=\"#0d3320\" stroke-width=\"6\"/>\n"
                           "  <text x=\"%7\" y=\"60\" font-size=\"28\" text-anchor=\"middle\" fill=\"#fff\">%8</text>\n%9</svg>\n")
                .arg(n(ancho * 10), n(alto * 10), n(ancho), n(alto), n(ancho * 10 - 10), n(alto * 10 - 10),
                     n(ancho * 5), (t.nombre.isEmpty() ? QFileInfo(ruta).completeBaseName() : t.nombre).toHtmlEscaped(),
                     cuerpo.replace(QStringLiteral("fill=\"#335\""), QStringLiteral("fill=\"#fff\"")));
    return t;
}

QTransform transformacion_placa(const PlacaSis& p, const Tarjeta& t)
{
    const int g = ((p.giro.value_or(t.giro) % 360) + 360) % 360;
    const double e = p.escala.value_or(1.0);
    QTransform q;
    q.rotate(g);
    q.scale(e, e);
    const QRectF b = q.mapRect(QRectF(QPointF(0, 0), t.tam));
    QTransform tr;
    tr.translate(p.pos.x() - b.x(), p.pos.y() - b.y());
    return q * tr;
}

QRectF caja_placa(const PlacaSis& p, const Tarjeta& t)
{
    return transformacion_placa(p, t).mapRect(QRectF(QPointF(0, 0), t.tam));
}

} // namespace mcusim::build

// -----------------------------------------------------------------------------
// La forma de un conector y el acople de dos de distinto tamaño, como en
// mcu-sim (Netlist::coloca)
// -----------------------------------------------------------------------------
namespace mcusim::build {

void GeomCon::fila_col(int k, int& f, int& c) const
{
    if (numeracion == QLatin1String("dip") && filas == 2) {
        if (k <= columnas) { f = 1; c = k - 1; }
        else               { f = 0; c = 2 * columnas - k; }
    } else if (numeracion == QLatin1String("filas")) {
        f = (k - 1) / columnas; c = (k - 1) % columnas;
    } else {
        f = (k - 1) % filas; c = (k - 1) / filas;
    }
}

int GeomCon::pin(int f, int c) const
{
    if (numeracion == QLatin1String("dip") && filas == 2) return f == 1 ? c + 1 : 2 * columnas - c;
    if (numeracion == QLatin1String("filas")) return f * columnas + c + 1;
    return c * filas + f + 1;
}

int GeomCon::espejo(int k) const
{
    int f = 0, c = 0;
    fila_col(k, f, c);
    if (filas >= 2) f = filas - 1 - f;
    else            c = columnas - 1 - c;
    return pin(f, c);
}

int GeomCon::gira(int k) const
{
    int f = 0, c = 0;
    fila_col(k, f, c);
    return pin(filas - 1 - f, columnas - 1 - c);
}

int GeomCon::transforma(int k, bool esp, bool giro) const
{
    if (esp) k = espejo(k);
    return giro ? gira(k) : k;
}

int GeomCon::busca(const QString& s) const
{
    for (int k = 1; k <= n(); ++k)
        if (s == QString::number(k) || s == nombres.value(k - 1)) return k;
    return 0;
}

GeomCon geom_conector(const QMap<QString, QString>& at)
{
    GeomCon g;
    g.filas = std::max(1, at.value(QStringLiteral("filas"), QStringLiteral("1")).toInt());
    g.columnas = std::max(1, at.value(QStringLiteral("columnas"), QStringLiteral("1")).toInt());
    g.numeracion = at.value(QStringLiteral("numeracion"), QStringLiteral("zigzag"));
    g.nombres = pines_conector(at);
    return g;
}

namespace {
// Las dimensiones del pequeño tal cual, o traspuesto si es una tira que solo
// cabe de la otra manera; false si no cabe
bool traspone(const GeomCon& g, const GeomCon& p, bool& tr)
{
    tr = false;
    if (p.filas <= g.filas && p.columnas <= g.columnas) return true;
    if ((p.filas == 1 || p.columnas == 1) && p.columnas <= g.filas && p.filas <= g.columnas) {
        tr = true;
        return true;
    }
    return false;
}
void pos(const GeomCon& p, bool espejo, bool giro, bool tr, int k, int& f, int& c)
{
    p.fila_col(p.transforma(k, espejo, giro), f, c);
    if (tr) std::swap(f, c);
}
bool prueba(const GeomCon& g, const GeomCon& p, bool espejo, bool giro, bool tr, int q, QVector<int>& m)
{
    int f0, c0, f1, c1;
    g.fila_col(q, f0, c0);
    pos(p, espejo, giro, tr, 1, f1, c1);
    m.fill(0, p.n());
    for (int k = 1; k <= p.n(); ++k) {
        int f, c;
        pos(p, espejo, giro, tr, k, f, c);
        const int ff = f + f0 - f1, cc = c + c0 - c1;
        if (ff < 0 || cc < 0 || ff >= g.filas || cc >= g.columnas) return false;
        m[k - 1] = g.pin(ff, cc);
    }
    return true;
}
} // namespace

QString coloca_acople(const GeomCon& g, const GeomCon& p, bool espejo, const QString& primer, QVector<int>& m,
                      bool giro)
{
    bool tr = false;
    if (!traspone(g, p, tr))
        return QStringLiteral("el pequeño (%1x%2) no cabe en el grande (%3x%4)")
            .arg(p.filas).arg(p.columnas).arg(g.filas).arg(g.columnas);
    if (primer.isEmpty()) {
        QStringList caben;
        for (int q = 1; q <= g.n(); ++q)
            if (prueba(g, p, espejo, giro, tr, q, m)) caben << g.nombres.value(q - 1, QString::number(q));
        return caben.isEmpty() ? QStringLiteral("no cabe en ningún sitio")
                               : QStringLiteral("hace falta primer_pin: cabe con %1").arg(caben.join(QStringLiteral(", ")));
    }
    const int q = g.busca(primer);
    if (!q) return QStringLiteral("primer_pin=\"%1\": el grande no tiene ese pin").arg(primer);
    if (!prueba(g, p, espejo, giro, tr, q, m)) return QStringLiteral("con primer_pin=\"%1\" se sale").arg(primer);
    return QString();
}

int primer_pin_de(const GeomCon& g, const GeomCon& p, bool espejo, int kg, int kp, bool giro)
{
    bool tr = false;
    if (!traspone(g, p, tr) || kg < 1 || kg > g.n() || kp < 1 || kp > p.n()) return 0;
    // El que va sobre el kg: el 1 queda desplazado lo mismo que en el pequeño
    int fg, cg, fk, ck, f1, c1;
    g.fila_col(kg, fg, cg);
    pos(p, espejo, giro, tr, kp, fk, ck);
    pos(p, espejo, giro, tr, 1, f1, c1);
    const int ff = fg - fk + f1, cc = cg - ck + c1;
    if (ff < 0 || cc < 0 || ff >= g.filas || cc >= g.columnas) return 0;
    const int q = g.pin(ff, cc);
    QVector<int> m;
    return prueba(g, p, espejo, giro, tr, q, m) ? q : 0;
}

QPair<QString, QString> placas_del_acople(const AcopleSis& a)
{
    if (a.conectores.size() != 2) return {};
    QString p = a.conectores[0].section(QLatin1Char('/'), 0, 0), q = a.conectores[1].section(QLatin1Char('/'), 0, 0);
    if (p == q) return {};
    if (q < p) std::swap(p, q);
    return {p, q};
}

namespace {
// Los pares de placas de un acople: el suyo, o todos los de una pila
QVector<QPair<QString, QString>> pares_de(const AcopleSis& a)
{
    QVector<QPair<QString, QString>> r;
    for (int i = 0; i < a.conectores.size(); ++i)
        for (int j = i + 1; j < a.conectores.size(); ++j) {
            QString p = a.conectores[i].section(QLatin1Char('/'), 0, 0);
            QString q = a.conectores[j].section(QLatin1Char('/'), 0, 0);
            if (p == q) continue;
            if (q < p) std::swap(p, q);
            r.push_back({p, q});
        }
    return r;
}
} // namespace

int giro_entre(const Sistema& s, const QString& p0, const QString& q0, int salvo)
{
    QString p = p0, q = q0;
    if (q < p) std::swap(p, q);
    for (int k = 0; k < s.acoples.size(); ++k) {
        if (k == salvo) continue;
        if (pares_de(s.acoples[k]).contains(qMakePair(p, q))) return s.acoples[k].giro ? 180 : 0;
    }
    return -1;
}

QString giro_incoherente(const Sistema& s)
{
    QMap<QPair<QString, QString>, int> visto;   // par -> el acople que lo dijo
    for (int k = 0; k < s.acoples.size(); ++k)
        for (const auto& pq : pares_de(s.acoples[k])) {
            const auto it = visto.constFind(pq);
            if (it == visto.constEnd()) { visto.insert(pq, k); continue; }
            const AcopleSis& o = s.acoples[*it];
            if (o.giro != s.acoples[k].giro)
                return QStringLiteral("entre %1 y %2, %3 va %4 y %5 %6: todos los conectores entre dos placas, "
                                      "con el mismo giro")
                    .arg(pq.first, pq.second, s.acoples[k].conectores.join(QStringLiteral("-")),
                         s.acoples[k].giro ? QStringLiteral("girado 180°") : QStringLiteral("sin girar"),
                         o.conectores.join(QStringLiteral("-")),
                         o.giro ? QStringLiteral("girado 180°") : QStringLiteral("sin girar"));
        }
    return QString();
}

} // namespace mcusim::build
