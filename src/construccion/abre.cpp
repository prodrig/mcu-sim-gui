#include "abre.h"

#include "carpetas_busqueda.h"

#include <QDir>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <cmath>
#include <functional>
#include <optional>

#include "biblioteca.h"
#include "catalogo.h"
#include "exporta_placa.h"
#include "ficha.h"
#include "importa.h"

namespace mcusim::build {

namespace {

QString sin_comentarios(QString t)
{
    t.remove(QRegularExpression(QStringLiteral("<!--.*?-->"),
                                QRegularExpression::DotMatchesEverythingOption));
    return t;
}
double num(const QXmlStreamAttributes& a, const char* n, double omision = 0)
{
    bool ok = false;
    const double v = a.value(QLatin1String(n)).toDouble(&ok);
    return ok ? v : omision;
}
bool parecidos(const QRectF& a, const QRectF& b)
{
    return std::abs(a.x() - b.x()) < 0.05 && std::abs(a.y() - b.y()) < 0.05 &&
           std::abs(a.width() - b.width()) < 0.05 && std::abs(a.height() - b.height()) < 0.05;
}
bool es_conector(const QString& tipo)
{
    return tipo == QLatin1String("Conector") || tipo == QLatin1String("Jumper");
}

// La línea (desde 1) de la posición `p`
int linea(const QString& t, int p) { return int(t.left(p).count(QLatin1Char('\n'))) + 1; }

QString resumen(const QString& t, int de, int a)
{
    QString s = t.mid(de + 4, a - de - 4).simplified();
    if (s.size() > 60) s = s.left(57) + QStringLiteral("...");
    return QStringLiteral("línea %1: %2").arg(linea(t, de)).arg(s);
}

} // namespace

bool tiene_build(const QString& texto)
{
    return sin_comentarios(texto).contains(QLatin1String("<build"));
}

// --- Los comentarios ---------------------------------------------------------

Comentarios comentarios_de(const QString& t)
{
    Comentarios r;
    int pos = 0;
    if (t.startsWith(QLatin1String("<?xml"))) {
        pos = int(t.indexOf(QLatin1String("?>")));
        pos = pos < 0 ? 0 : pos + 2;
        if (pos < t.size() && t[pos] == QLatin1Char('\n')) ++pos;
    }
    auto salta_blancos = [&](int p) {
        while (p < t.size() && t[p].isSpace()) ++p;
        return p;
    };
    auto inicio_de_linea = [&](int p) {
        const int q = int(t.lastIndexOf(QLatin1Char('\n'), p - 1));
        return q + 1;
    };
    // La cabecera: lo que haya antes de <placa
    int p = salta_blancos(pos);
    while (t.mid(p, 4) == QLatin1String("<!--")) {
        const int f = int(t.indexOf(QLatin1String("-->"), p));
        if (f < 0) return r;
        p = salta_blancos(f + 3);
    }
    if (t.mid(p, 6) != QLatin1String("<placa")) return r;
    r.cabecera = t.mid(pos, inicio_de_linea(p) - pos);
    // Tras la etiqueta de <placa ...>
    int q = int(t.indexOf(QLatin1Char('>'), p));
    if (q < 0) return r;
    pos = q + 1;
    if (pos < t.size() && t[pos] == QLatin1Char('\n')) ++pos;

    QVector<QPair<int, int>> pendientes;     // los comentarios desde el último elemento
    static const QRegularExpression re_id(QStringLiteral("\\bid=\"([^\"]*)\""));
    static const QRegularExpression re_com(QStringLiteral("<!--.*?-->"),
                                           QRegularExpression::DotMatchesEverythingOption);
    int seg = pos;
    for (p = salta_blancos(pos); p < t.size(); p = salta_blancos(p)) {
        if (t.mid(p, 4) == QLatin1String("<!--")) {
            const int f = int(t.indexOf(QLatin1String("-->"), p));
            if (f < 0) break;
            pendientes.push_back({p, f + 3});
            p = f + 3;
            continue;
        }
        if (t.mid(p, 8) == QLatin1String("</placa>")) break;
        if (t[p] != QLatin1Char('<')) {          // texto suelto: no es de una placa nuestra
            ++p;
            continue;
        }
        // Un elemento: su nombre, su id, dónde acaba
        int k = p + 1;
        while (k < t.size() && (t[k].isLetterOrNumber() || t[k] == QLatin1Char('_'))) ++k;
        const QString tag = t.mid(p + 1, k - p - 1);
        const int fin_tag = int(t.indexOf(QLatin1Char('>'), p));
        if (fin_tag < 0) break;
        const QString apertura = t.mid(p, fin_tag + 1 - p);
        int fin = fin_tag + 1;
        if (!apertura.endsWith(QLatin1String("/>"))) {
            const int c = int(t.indexOf(QStringLiteral("</%1>").arg(tag), fin_tag));
            if (c < 0) break;
            fin = c + tag.size() + 3;
            // Los comentarios de dentro se pierden, salvo en la <ilustracion>
            // y la <vista3d>, que se copian tal cual
            const bool tal_cual = tag == QLatin1String("ilustracion") || tag == QLatin1String("vista3d") ||
                                  tag == QLatin1String("analizador");
            auto it = re_com.globalMatch(tal_cual ? QString() : t.mid(fin_tag + 1, c - fin_tag - 1));
            while (it.hasNext()) {
                const auto m = it.next();
                const int de = fin_tag + 1 + int(m.capturedStart());
                r.perdidos << resumen(t, de, de + int(m.capturedLength()) - 3);
            }
        }
        // ¿Es de los que se conservan, y está el comentario justo encima?
        QString clave;
        if (tag == QLatin1String("build")) {
            clave = QStringLiteral("build");
        } else if (tag == QLatin1String("ilustracion") || tag == QLatin1String("vista3d") ||
                   tag == QLatin1String("analizador")) {
            clave = tag;
        } else if (tag == QLatin1String("mcu") || tag == QLatin1String("nodo") || tag == QLatin1String("componente") ||
                   tag == QLatin1String("transmision")) {
            const auto m = re_id.match(apertura);
            if (m.hasMatch()) clave = tag + QLatin1Char(':') + m.captured(1);
        }
        const int il = inicio_de_linea(p);
        bool encima = !pendientes.isEmpty() && il >= seg &&
                      t.mid(pendientes.back().second, il - pendientes.back().second).count(QLatin1Char('\n')) == 1;
        if (!clave.isEmpty() && encima) {
            // Los comentarios seguidos, sin una línea en blanco entre ellos, y
            // las líneas en blanco de antes. Uno separado por una línea en
            // blanco ya no es «justo encima»: se pierde
            int g = int(pendientes.size()) - 1;
            while (g > 0 && t.mid(pendientes[g - 1].second, pendientes[g].first - pendientes[g - 1].second)
                                    .count(QLatin1Char('\n')) <= 1)
                --g;
            int desde = seg;
            for (int k = 0; k < g; ++k) {
                r.perdidos << resumen(t, pendientes[k].first, pendientes[k].second - 3);
                desde = pendientes[k].second;
                const int nl = int(t.indexOf(QLatin1Char('\n'), desde));
                if (nl >= 0 && nl < pendientes[k + 1].first) desde = nl + 1;
            }
            r.prefijos.insert(clave, t.mid(desde, il - desde));
        } else {
            for (const auto& c : pendientes) r.perdidos << resumen(t, c.first, c.second - 3);
        }
        pendientes.clear();
        p = fin;
        if (p < t.size() && t[p] == QLatin1Char('\n')) ++p;
        seg = p;
    }
    for (const auto& c : pendientes) r.perdidos << resumen(t, c.first, c.second - 3);
    // Y lo que haya tras </placa>
    const int cierre = int(t.indexOf(QLatin1String("</placa>"), p));
    if (cierre >= 0) {
        auto it = re_com.globalMatch(t.mid(cierre));
        while (it.hasNext()) {
            const auto m = it.next();
            const int de = cierre + int(m.capturedStart());
            r.perdidos << resumen(t, de, de + int(m.capturedLength()) - 3);
        }
    }
    return r;
}

// --- Abrir -------------------------------------------------------------------

QStringList pon_comentarios(const QString& texto, Documento& d)
{
    const Comentarios cm = comentarios_de(texto);
    d.cabecera_propia = cm.cabecera != cabecera_por_omision(d.nombre);
    d.cabecera = d.cabecera_propia ? cm.cabecera : QString();
    d.prefijos.clear();
    for (auto it = cm.prefijos.cbegin(); it != cm.prefijos.cend(); ++it) {
        if (it.key() == QLatin1String("build") && it.value() == QLatin1String(PREFIJO_BUILD)) continue;
        d.prefijos.insert(it.key(), it.value());
    }
    return cm.perdidos;
}

Abierta abre_placa(const QString& texto, const Catalogo& c, const QString& carpeta)
{
    Abierta ab;
    auto falla = [&](const QString& e) {
        ab.error = e;
        ab.doc = Documento();
        return ab;
    };
    QString err;
    const PlacaLeida p = lee_placa(texto, &err);
    if (!err.isEmpty()) return falla(err);
    const Biblioteca* bib = c.biblioteca();
    Documento& d = ab.doc;
    d.nombre = p.nombre.isEmpty() ? QStringLiteral("placa") : p.nombre;

    const PlacaLeida::Componente* componente_de = nullptr;
    auto busca_componente = [&](const QString& id) -> const PlacaLeida::Componente* {
        for (const PlacaLeida::Componente& co : p.componentes)
            if (co.id == id) return &co;
        return nullptr;
    };
    auto busca_mcu = [&](const QString& id) -> const PlacaLeida::Mcu* {
        for (const PlacaLeida::Mcu& m : p.mcus)
            if (m.id == id || (m.id.isEmpty() && id == QLatin1String("u0"))) return &m;
        return nullptr;
    };
    auto sueltos_de = [](const PlacaLeida::Componente& co) {
        QStringList s;
        for (const auto& pn : co.pines)
            if (!s.contains(pn.first)) s << pn.first;
        return s;
    };
    // Una instancia de una pieza de tipo `tipo`: de su fuente, de su tipo o,
    // si no, el glifo genérico
    auto instancia_de = [&](const QString& fuente, const QString& tipo, bool mcu,
                            const PlacaLeida::Componente* co, QString* aviso) -> std::optional<Instancia> {
        // De su fuente, si es del mismo tipo que dice el XML
        if (const Entrada* e = fuente.isEmpty() ? nullptr : bib->por_fuente(fuente)) {
            const Instancia i = c.nueva(*e);
            if (i.tipo == tipo) return i;
        }
        if (const Entrada* e = bib->busca(mcu ? Entrada::Mcu : Entrada::Pieza, tipo)) {
            if (!fuente.isEmpty())
                *aviso = QStringLiteral("la biblioteca no tiene %1: se usa %2").arg(fuente, e->fuente);
            return c.nueva(*e);
        }
        if (mcu) return std::nullopt;
        Instancia i;
        i.tipo = tipo;
        i.fuente = fuente.isEmpty() ? QStringLiteral("piezas/") + tipo : fuente;
        if (co) i.sueltos = sueltos_de(*co);
        *aviso = QStringLiteral("la biblioteca no tiene el tipo %1: se dibuja con el glifo genérico").arg(tipo);
        return i;
    };
    (void)componente_de;
    // Los <retardo>... de un <componente>: los que su ficha admite. Los demás
    // se dicen, y se pierden al exportar
    auto hijos_de = [&](const PlacaLeida::Componente& co) {
        const QStringList no = hijos_no_admitidos(co, c);
        if (!no.isEmpty())
            ab.avisos << QStringLiteral("%1: lleva %2, que un %3 no admite: se pierde al exportarla")
                             .arg(co.id, no.join(QStringLiteral(", ")), co.tipo);
        QVector<Hijo> r;
        for (const Hijo& h : co.hijos)
            if (!no.contains(QLatin1Char('<') + h.nombre + QLatin1Char('>'))) r.push_back(h);
        return r;
    };

    QRectF marco;
    bool hay_build = false;
    QXmlStreamReader x(sin_comentarios(texto));
    bool dentro = false;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isEndElement() && x.name() == QLatin1String("build")) dentro = false;
        if (!x.isStartElement()) continue;
        const auto at = x.attributes();
        if (x.name() == QLatin1String("build")) {
            dentro = hay_build = true;
        } else if (dentro && x.name() == QLatin1String("marco")) {
            marco = QRectF(num(at, "x"), num(at, "y"), num(at, "ancho"), num(at, "alto"));
        } else if (dentro && x.name() == QLatin1String("instancia")) {
            const QString id = at.value(QLatin1String("id")).toString();
            const QString fuente = at.value(QLatin1String("fuente")).toString();
            const PlacaLeida::Componente* co = busca_componente(id);
            const PlacaLeida::Mcu* m = co ? nullptr : busca_mcu(id);
            if (!co && !m) {
                ab.avisos << QStringLiteral("%1: tiene <instancia> y no <componente> ni <mcu>: se descarta").arg(id);
                continue;
            }
            QString aviso;
            const auto i0 = instancia_de(fuente, co ? co->tipo : m->tipo, m != nullptr, co, &aviso);
            if (!i0) return falla(QStringLiteral("la biblioteca no tiene el MCU %1").arg(m->tipo));
            if (!aviso.isEmpty()) ab.avisos << id + QStringLiteral(": ") + aviso;
            Instancia i = *i0;
            i.id = id;
            i.pos = QPointF(num(at, "x"), num(at, "y"));
            i.giro = int(num(at, "giro")) % 360;
            i.escala = num(at, "escala", 1.0);
            i.detalle = at.value(QLatin1String("dibujo")) == QLatin1String("detalle");
            if (co) {
                for (auto it = co->atributos.cbegin(); it != co->atributos.cend(); ++it)
                    i.atributos.insert(it.key(), it.value());
                i.hijos = hijos_de(*co);
                i.refs = co->refs;
            }
            d.instancias.push_back(i);
        } else if (dentro && x.name() == QLatin1String("conexion")) {
            Conexion k;
            k.a = at.value(QLatin1String("a")).toString();
            k.b = at.value(QLatin1String("b")).toString();
            k.tramos = at.value(QLatin1String("trazado")) == QLatin1String("tramos");
            k.horizontal = at.value(QLatin1String("eje")) != QLatin1String("v");
            for (const QString& v : at.value(QLatin1String("codos")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts))
                k.codos << v.toDouble();
            k.visible = at.value(QLatin1String("visible")) != QLatin1String("no");
            d.conexiones.push_back(k);
        }
    }
    if (x.hasError()) return falla(x.errorString());
    if (!hay_build) return falla(QStringLiteral("la placa no lleva <build>: no se hizo con mcu-sim-build"));
    for (const QString& n : p.no_soportado)
        ab.avisos << QStringLiteral("lleva %1, que mcu-sim-build no dibuja: se pierde al exportarla").arg(n);

    // Las conexiones a instancias que no están (descartadas): fuera
    for (int k = int(d.conexiones.size()) - 1; k >= 0; --k)
        if (!d.instancia(id_de(d.conexiones[k].a)) || !d.instancia(id_de(d.conexiones[k].b)))
            d.conexiones.removeAt(k);

    // El marco es explícito solo si no es el automático (antes de la bandeja)
    if (!marco.isEmpty() && !parecidos(marco, marco_efectivo(d, c))) d.marco = marco;

    // La bandeja: lo que el XML tiene y el <build> no
    const QRectF m = marco.isEmpty() ? marco_efectivo(d, c) : marco;
    auto a_la_bandeja = [&](Instancia i, const QString& id) {
        i.id = id;
        const int k = int(ab.bandeja.size());
        i.pos = QPointF(m.left() - 15 - 25 * (k / 6), m.top() + 8 + 15 * (k % 6));
        d.instancias.push_back(i);
        ab.bandeja << id;
    };
    for (const PlacaLeida::Mcu& mc : p.mcus) {
        const QString id = mc.id.isEmpty() ? QStringLiteral("u0") : mc.id;
        if (d.instancia(id)) continue;
        QString aviso;
        const auto i = instancia_de(QString(), mc.tipo, true, nullptr, &aviso);
        if (!i) return falla(QStringLiteral("la biblioteca no tiene el MCU %1").arg(mc.tipo));
        a_la_bandeja(*i, id);
    }
    for (const PlacaLeida::Componente& co : p.componentes) {
        if (d.instancia(co.id)) continue;
        QString aviso;
        auto i = instancia_de(QString(), co.tipo, false, &co, &aviso);
        if (!aviso.isEmpty()) ab.avisos << co.id + QStringLiteral(": ") + aviso;
        i->atributos = co.atributos;
        i->hijos = hijos_de(co);
        i->refs = co.refs;
        a_la_bandeja(*i, co.id);
    }
    if (!ab.bandeja.isEmpty())
        ab.avisos << QStringLiteral("sin <instancia> en el <build>, a la bandeja (a la izquierda): %1")
                         .arg(ab.bandeja.join(QStringLiteral(", ")));

    // Cuántos de cada serie abierta: los que usen sus <pin> o sus conexiones
    for (Instancia& i : d.instancias) {
        const FichaPieza* f = i.clase == Instancia::Pieza ? c.pieza(i.tipo) : nullptr;
        if (!f || f->series.isEmpty()) continue;
        QStringList usados;
        for (const Conexion& k : d.conexiones)
            for (const QString& r : {k.a, k.b})
                if (id_de(r) == i.id) usados << terminal_de(r);
        if (const PlacaLeida::Componente* co = busca_componente(i.id))
            for (const auto& pn : co->pines) usados << pn.first;
        int hasta = 0;
        for (const QString& t : usados)
            for (const Serie& s : f->series)
                if (t.startsWith(s.prefijo)) {
                    bool ok = false;
                    const int n = t.mid(s.prefijo.size()).toInt(&ok);
                    if (ok) hasta = std::max(hasta, n - s.desde + 1);
                }
        i.n_serie = std::max(i.n_serie, hasta);
    }

    // --- Las uniones las manda el XML -----------------------------------------
    // Cada terminal del documento, en la forma de `particion`: mcu:NODO para
    // una patilla, el número para el pin de un conector
    auto canonico = [&](const QString& ref) -> QString {
        const Instancia* i = d.instancia(id_de(ref));
        if (!i) return ref;
        const QString t = terminal_de(ref);
        if (i->clase == Instancia::Mcu) {
            const QString n = c.nodo_mcu(*i, t);
            return n.isEmpty() ? ref : QStringLiteral("mcu:") + n;
        }
        if (es_conector(i->tipo)) {
            const int k = int(pines_conector(i->atributos).indexOf(t));
            if (k >= 0) return i->id + QLatin1Char('.') + QString::number(k + 1);
        }
        return ref;
    };
    // Y al revés: el terminal del documento de un miembro de una red
    auto del_documento = [&](const QString& mbr) -> QString {
        if (mbr.startsWith(QLatin1String("mcu:"))) {
            for (const Instancia& i : d.instancias)
                if (i.clase == Instancia::Mcu) {
                    const QString pos = c.posicion_mcu(i, mbr.mid(4));
                    if (!pos.isEmpty()) return i.id + QLatin1Char('.') + pos;
                }
            return {};
        }
        const Instancia* i = d.instancia(id_de(mbr));
        if (!i) return {};
        if (es_conector(i->tipo)) {
            bool ok = false;
            const int k = terminal_de(mbr).toInt(&ok);
            const QStringList ns = pines_conector(i->atributos);
            if (ok && k >= 1 && k <= ns.size()) return i->id + QLatin1Char('.') + ns[k - 1];
        }
        return c.terminales(*i).contains(terminal_de(mbr)) ? mbr : QString();
    };
    const Particion px = particion(p, c);
    QMap<QString, int> red_de;
    QVector<QStringList> redes;
    for (const QStringList& r : px) {
        for (const QString& mbr : r) red_de.insert(mbr, int(redes.size()));
        redes << r;
    }
    // Las <nodo une> que no toca ningún <pin>: un puente entre dos pads
    QSet<QString> puentes;
    for (const PlacaLeida::Nodo& nd : p.nodos)
        for (const QString& a : nd.une)
            for (const QString& b : nd.une) puentes.insert(a + QLatin1Char('|') + b);
    // 1. Fuera lo que el XML no une
    int quitadas = 0;
    for (int k = int(d.conexiones.size()) - 1; k >= 0; --k) {
        const QString a = canonico(d.conexiones[k].a), b = canonico(d.conexiones[k].b);
        if (a == b) continue;
        const bool misma = red_de.contains(a) && red_de.contains(b) && red_de.value(a) == red_de.value(b);
        const bool puente = a.startsWith(QLatin1String("mcu:")) && b.startsWith(QLatin1String("mcu:")) &&
                            puentes.contains(a.mid(4) + QLatin1Char('|') + b.mid(4));
        if (misma || puente) continue;
        d.conexiones.removeAt(k);
        ++quitadas;
    }
    // 2. Lo que el XML une y el <build> no: en curva, desde el primero
    QMap<QString, QString> padre;
    std::function<QString(const QString&)> raiz = [&](const QString& v) -> QString {
        const QString q = padre.value(v, v);
        if (q == v) return v;
        const QString r = raiz(q);
        padre[v] = r;
        return r;
    };
    for (const Conexion& k : d.conexiones) {
        const QString a = raiz(canonico(k.a)), b = raiz(canonico(k.b));
        if (a != b) padre[a] = b;
    }
    int anadidas = 0;
    for (const QStringList& r : redes) {
        QString primero, raiz_primero;
        for (const QString& mbr : r) {
            const QString t = del_documento(mbr);
            if (t.isEmpty()) continue;
            if (primero.isEmpty()) {
                primero = t;
                raiz_primero = raiz(mbr);
                continue;
            }
            const QString rm = raiz(mbr);
            if (rm == raiz(raiz_primero)) continue;
            Conexion k;
            k.a = primero;
            k.b = t;
            d.conexiones.push_back(k);
            padre[rm] = raiz(raiz_primero);
            ++anadidas;
        }
    }
    if (quitadas)
        ab.avisos << QStringLiteral("%1 conexiones del <build> unían lo que el XML no une: se quitan").arg(quitadas);
    if (anadidas)
        ab.avisos << QStringLiteral("%1 uniones del XML no estaban en el <build>: se añaden en curva").arg(anadidas);

    // Las redes que son bus: un terminal de cada una
    for (const PlacaLeida::Nodo& nd : p.nodos) {
        if (!nd.bus) continue;
        QString t;
        for (const PlacaLeida::Componente& co : p.componentes)
            for (const auto& [pin, nodo] : co.pines)
                if (t.isEmpty() && nodo == nd.id) t = co.id + QLatin1Char('.') + pin;
        for (const Instancia& i : d.instancias)
            if (t.isEmpty() && i.clase == Instancia::Mcu) {
                const QString pos = c.posicion_mcu(i, nd.id);
                if (!pos.isEmpty()) t = i.id + QLatin1Char('.') + pos;
            }
        if (t.isEmpty() && nd.id.contains(QLatin1Char('.'))) t = nd.id;   // un pin de conector
        if (!t.isEmpty()) d.bus << t;
    }

    // Lo que no son patillas, y el dibujo propio
    copia_placa(p, d);
    if (!p.ilustracion.isEmpty())
        d.dibujo = carpeta.isEmpty() ? p.ilustracion : ruta_desde(carpeta, p.ilustracion);

    // Los comentarios
    ab.perdidos = pon_comentarios(texto, d);
    if (!ab.perdidos.isEmpty())
        ab.avisos << QStringLiteral("%1 comentarios no están justo encima de un <mcu>, un <nodo>, un "
                                    "<componente>, una <transmision>, la <ilustracion>, la <vista3d>, el <analizador> o el "
                                    "<build>, y se pierden al exportar:\n    %2")
                         .arg(ab.perdidos.size()).arg(ab.perdidos.join(QStringLiteral("\n    ")));
    return ab;
}

Documento abre_build(const QString& texto, const Catalogo& c, QString* error)
{
    const Abierta a = abre_placa(texto, c);
    if (error) *error = a.error;
    return a.doc;
}

} // namespace mcusim::build
