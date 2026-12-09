#include "exporta_placa.h"

#include "carpetas_busqueda.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTransform>

#include <cmath>

namespace mcusim::build {

namespace {

QString n(double v)
{
    QString s = QString::number(std::round(v * 100) / 100, 'f', 2);
    while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.'))))
        s.chop(1);
    return s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

QString esc(const QString& s)
{
    return s.toHtmlEscaped();
}

// El contenido de la pieza: su <g id="$" ...> ... </g>, sin el id de la raíz
// y con los de dentro con el id de la pieza
QString contenido(const QString& svg, const QString& id)
{
    const int i = svg.indexOf(QLatin1String("<g id=\"$\""));
    const int j = svg.lastIndexOf(QLatin1String("</g>"));
    if (i < 0 || j < i) return {};
    QString g = svg.mid(i, j + 4 - i);
    g.replace(0, int(qstrlen("<g id=\"$\"")), QStringLiteral("<g"));
    g.replace(QStringLiteral("id=\"$."), QStringLiteral("id=\"%1.").arg(id));
    return g;
}

} // namespace

QString cabecera_por_omision(const QString& nombre)
{
    return QStringLiteral("<!-- %1: placa hecha con %2 (doc/analisis_build.md de mcu-sim).\n"
                          "     Al reabrirla, el lienzo sale del <build>. Se conservan este comentario\n"
                          "     y el que se escriba justo encima de un <mcu>, un <nodo>, un\n"
                          "     <componente> o el <build>; los <pin> y los <nodo> se vuelven a\n"
                          "     calcular de las conexiones. -->\n").arg(esc(nombre), QLatin1String(PROGRAMA));
}

QRectF caja_instancia(const Instancia& i, const Catalogo& c)
{
    const QSizeF t = c.dibujo(i).tam * i.escala;
    const bool de_lado = i.giro == 90 || i.giro == 270;
    const QSizeF s = de_lado ? QSizeF(t.height(), t.width()) : t;
    return QRectF(i.pos.x() - s.width() / 2, i.pos.y() - s.height() / 2, s.width(), s.height());
}

QRectF marco_efectivo(const Documento& d, const Catalogo& c)
{
    if (d.marco.isValid() && !d.marco.isEmpty()) return d.marco;
    QRectF r;
    for (const Instancia& i : d.instancias) r = r.isNull() ? caja_instancia(i, c) : r.united(caja_instancia(i, c));
    if (r.isNull()) return QRectF(0, 0, 50, 30);
    return r.adjusted(-3, -3, 3, 3);
}

QString ruta_dibujo(const Documento& d, const QString& carpeta)
{
    if (d.dibujo.isEmpty()) return {};
    if (carpeta.isEmpty() || QFileInfo(d.dibujo).isRelative()) return d.dibujo;
    return ruta_relativa(carpeta, d.dibujo);
}

QVector<OrdenPlaca> orden_placa(const Documento& d)
{
    // La base: las piezas en su orden, y cada cadena tras la última de sus
    // piezas (o al final)
    QVector<OrdenPlaca> base;
    QMap<QString, int> pos;              // id -> sitio en `base`
    for (int i = 0; i < d.instancias.size(); ++i) {
        if (d.instancias[i].clase == Instancia::Mcu) continue;
        pos.insert(d.instancias[i].id, int(base.size()));
        base.push_back({false, i});
    }
    for (int t = 0; t < d.transmisiones.size(); ++t) {
        int tras = -1;
        for (const QString& p : d.transmisiones[t].cadena) tras = std::max(tras, pos.value(p, -1));
        const OrdenPlaca x{true, t};
        if (tras < 0) base.push_back(x);
        else base.insert(tras + 1, x);
        pos.clear();
        for (int k = 0; k < base.size(); ++k)
            pos.insert(base[k].transmision ? d.transmisiones[base[k].indice].id
                                           : d.instancias[base[k].indice].id, k);
    }
    // Lo referido, antes que quien lo refiere: el primero de la base que ya
    // puede ir; con un ciclo, el primero que quede
    auto id_de_item = [&](const OrdenPlaca& x) {
        return x.transmision ? d.transmisiones[x.indice].id : d.instancias[x.indice].id;
    };
    auto deps = [&](const OrdenPlaca& x) {
        QStringList r;
        if (x.transmision) r = d.transmisiones[x.indice].cadena;
        else for (const Referencia& f : d.instancias[x.indice].refs) r << f.componente;
        r.removeAll(id_de_item(x));
        QStringList out;
        for (const QString& k : r) if (pos.contains(k)) out << k;
        return out;
    };
    QVector<OrdenPlaca> out;
    QSet<QString> puestos;
    while (!base.isEmpty()) {
        int k = 0;
        for (; k < base.size(); ++k) {
            bool listo = true;
            for (const QString& dep : deps(base[k])) listo = listo && puestos.contains(dep);
            if (listo) break;
        }
        if (k == base.size()) k = 0;
        puestos.insert(id_de_item(base[k]));
        out.push_back(base[k]);
        base.removeAt(k);
    }
    return out;
}

QString xml_placa(const Documento& d, const Catalogo& c, const Redes& r, const QString& carpeta)
{
    QString o;
    o += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    o += d.cabecera_propia ? d.cabecera : cabecera_por_omision(d.nombre);
    o += QStringLiteral("<placa nombre=\"%1\"").arg(esc(d.nombre));
    const QString dib = ruta_dibujo(d, carpeta);
    if (!dib.isEmpty()) o += QStringLiteral(" ilustracion=\"%1\"").arg(esc(dib));
    for (const auto& a : d.atributos_placa) o += QStringLiteral(" %1=\"%2\"").arg(a.first, esc(a.second));
    o += QStringLiteral(">\n");
    auto prefijo = [&](const QString& k) { return d.prefijos.value(k); };
    for (const Instancia& i : d.instancias)
        if (i.clase == Instancia::Mcu)
            o += prefijo(QStringLiteral("mcu:") + i.id) +
                 QStringLiteral("  <mcu tipo=\"%1\" id=\"%2\"/>\n").arg(esc(i.tipo), esc(i.id));
    for (const NodoDeclarado& nd : r.nodos) {
        o += prefijo(QStringLiteral("nodo:") + nd.id);
        o += QStringLiteral("  <nodo id=\"%1\"").arg(esc(nd.id));
        if (!nd.une.isEmpty()) o += QStringLiteral(" une=\"%1\"").arg(esc(nd.une.join(QLatin1Char(' '))));
        if (nd.externo) o += QStringLiteral(" externo=\"si\"");
        if (nd.bus) o += QStringLiteral(" bus=\"si\"");
        o += QStringLiteral("/>\n");
    }
    for (const OrdenPlaca& x : orden_placa(d)) {
        if (x.transmision) {
            const Transmision& t = d.transmisiones[x.indice];
            o += prefijo(QStringLiteral("transmision:") + t.id);
            o += QStringLiteral("  <transmision id=\"%1\" cadena=\"%2\"/>\n")
                     .arg(esc(t.id), esc(t.cadena.join(QLatin1Char(' '))));
            continue;
        }
        const Instancia& i = d.instancias[x.indice];
        const FichaPieza* f = c.pieza(i.tipo);
        o += prefijo(QStringLiteral("componente:") + i.id);
        o += QStringLiteral("  <componente tipo=\"%1\" id=\"%2\"").arg(esc(i.tipo), esc(i.id));
        for (auto it = i.atributos.cbegin(); it != i.atributos.cend(); ++it) {
            const Atributo* a = f ? f->atributo(it.key()) : nullptr;
            if (it.value().isEmpty() || (a && a->omision == it.value())) continue;
            o += QStringLiteral(" %1=\"%2\"").arg(it.key(), esc(it.value()));
        }
        QStringList pines;
        for (const QString& t : c.terminales(i)) {
            const QString ref = i.id + QLatin1Char('.') + t;
            if (r.nodo_de.contains(ref))
                pines << QStringLiteral("    <pin nombre=\"%1\" nodo=\"%2\"/>\n").arg(esc(t), esc(r.nodo_de.value(ref)));
        }
        // Lo demás de dentro, tras los <pin>: los <retardo>..., tal cual
        for (const Hijo& h : i.hijos) pines << QStringLiteral("    ") + xml_hijo(h) + QLatin1Char('\n');
        for (const Referencia& f : i.refs)
            pines << QStringLiteral("    <ref nombre=\"%1\" componente=\"%2\"/>\n").arg(esc(f.nombre), esc(f.componente));
        if (pines.isEmpty()) {
            o += QStringLiteral("/>\n");
        } else {
            o += QStringLiteral(">\n") + pines.join(QString()) + QStringLiteral("  </componente>\n");
        }
    }
    // La tabla de la ilustración y la vista 3D, tal cual
    if (!d.ilustracion.isEmpty()) o += prefijo(QStringLiteral("ilustracion")) + QStringLiteral("  ") + d.ilustracion + QLatin1Char('\n');
    if (!d.vista3d.isEmpty()) o += prefijo(QStringLiteral("vista3d")) + QStringLiteral("  ") + d.vista3d + QLatin1Char('\n');
    // El analizador lógico (fase G), tal cual: mcu-sim-build no lo edita
    if (!d.analizador.isEmpty())
        o += prefijo(QStringLiteral("analizador")) + QStringLiteral("  ") + d.analizador + QLatin1Char('\n');
    // El <build> (§7): lo que solo usa mcu-sim-build
    const QRectF m = marco_efectivo(d, c);
    o += d.prefijos.contains(QStringLiteral("build")) ? prefijo(QStringLiteral("build"))
                                                       : QString::fromLatin1(PREFIJO_BUILD);
    o += QStringLiteral("  <build version=\"1\" programa=\"%1\">\n").arg(QLatin1String(PROGRAMA));
    o += QStringLiteral("    <marco x=\"%1\" y=\"%2\" ancho=\"%3\" alto=\"%4\"/>\n")
             .arg(n(m.x()), n(m.y()), n(m.width()), n(m.height()));
    for (const Instancia& i : d.instancias) {
        o += QStringLiteral("    <instancia id=\"%1\" fuente=\"%2\" x=\"%3\" y=\"%4\"")
                 .arg(esc(i.id), esc(i.fuente), n(i.pos.x()), n(i.pos.y()));
        if (i.giro) o += QStringLiteral(" giro=\"%1\"").arg(i.giro);
        if (i.escala != 1.0) o += QStringLiteral(" escala=\"%1\"").arg(n(i.escala));
        if (i.clase == Instancia::Mcu && i.detalle) o += QStringLiteral(" dibujo=\"detalle\"");
        o += QStringLiteral("/>\n");
    }
    for (const Conexion& x : d.conexiones) {
        o += QStringLiteral("    <conexion a=\"%1\" b=\"%2\"").arg(esc(x.a), esc(x.b));
        if (x.tramos) {
            o += QStringLiteral(" trazado=\"tramos\" eje=\"%1\"").arg(x.horizontal ? QLatin1Char('h') : QLatin1Char('v'));
            if (!x.codos.isEmpty()) {
                QStringList cs;
                for (double v : x.codos) cs << n(v);
                o += QStringLiteral(" codos=\"%1\"").arg(cs.join(QLatin1Char(' ')));
            }
        }
        if (!x.visible) o += QStringLiteral(" visible=\"no\"");
        o += QStringLiteral("/>\n");
    }
    o += QStringLiteral("  </build>\n</placa>\n");
    return o;
}

QString svg_placa(const Documento& d, const Catalogo& c)
{
    const QRectF m = marco_efectivo(d, c);
    const double W = m.width() * 10, H = m.height() * 10;
    QString o;
    o += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    o += QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.2\" baseProfile=\"tiny\" "
                        "viewBox=\"0 0 %1 %2\" width=\"%3mm\" height=\"%4mm\">\n")
             .arg(n(W), n(H), QString::number(m.width(), 'f', 2), QString::number(m.height(), 'f', 2));
    o += QStringLiteral("<!--\n  %1: el dibujo de la placa, compuesto por %2 con los dibujos de su\n"
                        "  biblioteca (doc/analisis_build.md de mcu-sim, §5.3). Unidades de 0,1 mm.\n"
                        "  Cada pieza es un <g> con su id; sus patillas, ID.terminal. Las\n"
                        "  conexiones de la placa no se dibujan: solo se ven en mcu-sim-build.\n-->\n")
             .arg(esc(d.nombre), QLatin1String(PROGRAMA));
    o += QStringLiteral("<rect x=\"0\" y=\"0\" width=\"%1\" height=\"%2\" rx=\"20\" fill=\"#1d5c3a\" "
                        "stroke=\"#0f3a22\" stroke-width=\"4\"/>\n").arg(n(W), n(H));
    for (const Instancia& i : d.instancias) {
        const Dibujo dib = c.dibujo(i);
        if (!dib.valido()) continue;
        const double cx = (i.pos.x() - m.x()) * 10, cy = (i.pos.y() - m.y()) * 10;
        const double w = dib.tam.width() * 10, h = dib.tam.height() * 10;
        o += QStringLiteral("<g id=\"%1\" transform=\"translate(%2,%3)").arg(esc(i.id), n(cx), n(cy));
        if (i.giro) o += QStringLiteral(" rotate(%1)").arg(i.giro);
        if (i.escala != 1.0) o += QStringLiteral(" scale(%1)").arg(n(i.escala));
        o += QStringLiteral(" translate(%1,%2)\">\n").arg(n(-w / 2), n(-h / 2));
        o += contenido(dib.svg, i.id) + QStringLiteral("\n</g>\n");
    }
    o += QStringLiteral("</svg>\n");
    return o;
}

QString exporta(const Documento& d, const Catalogo& c, const QString& ruta_xml)
{
    const Redes r = calcula_redes(d, c);
    const QFileInfo fi(ruta_xml);
    const QString ruta_svg = fi.dir().filePath(fi.completeBaseName() + QStringLiteral(".svg"));
    // Con dibujo propio, el compuesto no se escribe: el propio puede ser
    // justo ese fichero
    QVector<std::pair<QString, QString>> ficheros{{ruta_xml, xml_placa(d, c, r, fi.absolutePath())}};
    if (d.dibujo.isEmpty()) ficheros.push_back({ruta_svg, svg_placa(d, c)});
    for (const auto& [ruta, texto] : ficheros) {
        QFile f(ruta);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return QStringLiteral("%1: no se puede escribir").arg(ruta);
        f.write(texto.toUtf8());
    }
    return {};
}

} // namespace mcusim::build
