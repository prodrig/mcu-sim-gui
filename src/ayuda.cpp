// =============================================================================
// ayuda.cpp — véase ayuda.h
// =============================================================================
#include "ayuda.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace mcusim {

QString version_gui()
{
    const QString v = QCoreApplication::applicationVersion();
    if (!v.isEmpty()) return v;
#ifdef MCU_SIM_GUI_VERSION
    return QStringLiteral(MCU_SIM_GUI_VERSION);
#else
    return QStringLiteral("(sin versión)");
#endif
}

QString texto_versiones(const QHash<QString, QString>& hola)
{
    const QString sim = hola.value(QStringLiteral("mcu_sim")).trimmed();
    return QStringLiteral("mcu-sim-gui %1 · mcu-sim %2")
        .arg(version_gui(), sim.isEmpty() ? QStringLiteral("(versión desconocida)") : sim);
}

namespace {

// El comentario de cabecera, sin las líneas de rayas o de signos de igual que
// lo enmarcan, y sin la sangría común
QString limpia_comentario(const QString& c)
{
    QStringList ls = c.split(QLatin1Char('\n'));
    // La primera línea va pegada a «<!--»: su sangría no cuenta
    const bool pegada = !ls.isEmpty() && !ls.first().trimmed().isEmpty();
    QString primera;
    if (pegada && ls.size() > 1) primera = ls.takeFirst().trimmed();
    const bool hueco = !ls.isEmpty() && ls.first().trimmed().isEmpty();
    static const QRegularExpression raya(QStringLiteral("^\\s*[=\\-*#_~]{4,}\\s*$"));
    QStringList bien;
    for (const QString& l : ls) {
        // Solo las líneas que no son más que rayas: «==== TITULO ====» se queda
        if (raya.match(l).hasMatch()) continue;
        bien << l;
    }
    while (!bien.isEmpty() && bien.first().trimmed().isEmpty()) bien.removeFirst();
    while (!bien.isEmpty() && bien.last().trimmed().isEmpty()) bien.removeLast();
    int sangria = 1 << 30;
    for (const QString& l : bien) {
        if (l.trimmed().isEmpty()) continue;
        int i = 0;
        while (i < l.size() && l.at(i) == QLatin1Char(' ')) ++i;
        sangria = qMin(sangria, i);
    }
    if (sangria == (1 << 30)) sangria = 0;
    for (QString& l : bien) {
        if (l.trimmed().isEmpty()) l.clear();
        else {
            l = l.mid(sangria);
            while (!l.isEmpty() && l.back().isSpace()) l.chop(1);
        }
    }
    if (!primera.isEmpty() && !QRegularExpression(QStringLiteral("^[=\\-*#_~]{4,}$")).match(primera).hasMatch())
    {
        if (hueco && !bien.isEmpty()) bien.prepend(QString());
        bien.prepend(primera);
    }
    return bien.join(QLatin1Char('\n'));
}

QString esc(const QString& s) { return s.toHtmlEscaped(); }

} // namespace

ResumenXml resume_xml(const QString& ruta, const QStringList& carpetas)
{
    ResumenXml r;
    r.ruta = QFileInfo(ruta).absoluteFilePath();
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = f.errorString();
        return r;
    }
    // Los comentarios se quitan ANTES de leer el XML: los de las placas de
    // mcu-sim llevan órdenes con `--ms=800`, y un `--` dentro de un
    // comentario no es XML válido (mcu-sim los lee igual, y la biblioteca de
    // mcu-sim-build los quita como aquí). El primero, si va antes de la raíz,
    // es la cabecera
    QByteArray t = f.readAll();
    {
        const int c0 = t.indexOf("<!--");
        int raiz = 0;
        for (int i = 0; i < t.size(); ++i) {
            if (t.at(i) != '<' || i + 1 >= t.size()) continue;
            const char n = t.at(i + 1);
            if (n == '?' || n == '!') continue;
            raiz = i;
            break;
        }
        if (c0 >= 0 && c0 < raiz) {
            const int c1 = t.indexOf("-->", c0 + 4);
            if (c1 > c0) r.comentario = limpia_comentario(QString::fromUtf8(t.mid(c0 + 4, c1 - c0 - 4)));
        }
        QByteArray sin;
        int i = 0;
        while (i < t.size()) {
            const int a = t.indexOf("<!--", i);
            if (a < 0) {
                sin += t.mid(i);
                break;
            }
            sin += t.mid(i, a - i);
            const int b = t.indexOf("-->", a + 4);
            if (b < 0) break;
            i = b + 3;
        }
        t = sin;
    }
    QXmlStreamReader x(t);
    QString ilustracion;
    int nivel = 0;
    QHash<QString, int> idx;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isEndElement()) --nivel;
        if (!x.isStartElement()) continue;
        ++nivel;
        const QString n = x.name().toString();
        const auto at = x.attributes();
        if (nivel == 1) {
            r.raiz = n;
            r.nombre = at.value(QLatin1String("nombre")).toString();
            ilustracion = at.value(QLatin1String("ilustracion")).toString();
            if (n != QLatin1String("placa") && n != QLatin1String("sistema")) {
                r.error = QStringLiteral("la raíz es <%1>, no <placa> ni <sistema>").arg(n);
                return r;
            }
            continue;
        }
        if (n == QLatin1String("mcu") && at.hasAttribute(QLatin1String("ref"))) {
            // En un sistema: el firmware de un MCU de una de sus placas
            r.firmwares << QStringLiteral("%1: %2").arg(at.value(QLatin1String("ref")).toString(),
                                                          at.value(QLatin1String("firmware")).toString());
        } else if (n == QLatin1String("mcu")) {
            r.mcus << QStringLiteral("%1: %2").arg(at.value(QLatin1String("id")).toString(),
                                                     at.value(QLatin1String("tipo")).toString());
        } else if (n == QLatin1String("componente")) {
            const QString t = at.value(QLatin1String("tipo")).toString();
            if (!idx.contains(t)) {
                idx.insert(t, r.piezas.size());
                r.piezas.append({t, 0});
            }
            ++r.piezas[idx.value(t)].second;
        } else if (n == QLatin1String("placa") && r.raiz == QLatin1String("sistema")) {
            const QString id = at.value(QLatin1String("id")).toString();
            const QString fichero = at.value(QLatin1String("fichero")).toString();
            QString t = QStringLiteral("%1: %2").arg(id, fichero);
            // Sus MCUs: los de su XML, buscado como lo busca mcu-sim
            {
                const QString f = busca_placa(fichero, QFileInfo(r.ruta).absolutePath(), carpetas);
                if (f.isEmpty() || QFileInfo(f).absoluteFilePath() == r.ruta) {
                    t += QStringLiteral(" (no se encuentra)");
                } else {
                    const ResumenXml p = resume_xml(f);
                    QStringList tipos;
                    for (const QString& m : p.mcus) {
                        tipos << m.section(QStringLiteral(": "), 1);
                        r.mcus << id + QLatin1Char('/') + m;
                    }
                    if (!tipos.isEmpty()) t += QStringLiteral(" (%1)").arg(tipos.join(QStringLiteral(", ")));
                }
            }
            r.placas << t;
        } else if (n == QLatin1String("hilo")) {
            ++r.hilos;
        } else if (n == QLatin1String("pin")) {
            ++r.pines;
        }
    }
    if (x.hasError() && r.raiz.isEmpty()) r.error = x.errorString();
    // El dibujo: el que declara, o el del mismo nombre
    const QFileInfo fi(r.ruta);
    QStringList candidatos;
    if (!ilustracion.isEmpty()) candidatos << fi.dir().filePath(ilustracion);
    candidatos << fi.dir().filePath(fi.completeBaseName() + QStringLiteral(".svg"));
    for (const QString& c : candidatos)
        if (QFileInfo(c).isFile()) {
            r.svg = QFileInfo(c).absoluteFilePath();
            break;
        }
    return r;
}

QString html_resumen(const ResumenXml& r)
{
    QString h;
    const bool sistema = r.raiz == QLatin1String("sistema");
    h += QStringLiteral("<h2>%1</h2>").arg(esc(r.nombre.isEmpty() ? QFileInfo(r.ruta).fileName() : r.nombre));
    h += QStringLiteral("<p><b>%1</b> &nbsp; <code>%2</code></p>")
             .arg(sistema ? QStringLiteral("Sistema") : QStringLiteral("Placa"), esc(r.ruta));
    if (!r.error.isEmpty()) {
        h += QStringLiteral("<p style='color:#c0392b'>No se puede leer: %1</p>").arg(esc(r.error));
        return h;
    }
    QStringList datos;
    if (!r.mcus.isEmpty())
        datos << QStringLiteral("<b>MCU</b>: %1").arg(esc(r.mcus.join(QStringLiteral(", "))));
    else
        datos << (sistema ? QStringLiteral("<b>MCU</b>: ninguno en sus placas")
                          : QStringLiteral("<b>MCU</b>: ninguno (placa sin microcontrolador)"));
    if (sistema) {
        datos << QStringLiteral("<b>Placas</b> (%1): %2").arg(r.placas.size()).arg(esc(r.placas.join(QStringLiteral(", "))));
        if (!r.firmwares.isEmpty())
            datos << QStringLiteral("<b>Firmware</b>: %1").arg(esc(r.firmwares.join(QStringLiteral(", "))));
        datos << QStringLiteral("<b>Hilos</b>: %1").arg(r.hilos);
    }
    if (!r.piezas.isEmpty()) {
        QStringList p;
        int total = 0;
        for (const auto& t : r.piezas) {
            p << (t.second > 1 ? QStringLiteral("%1 × %2").arg(t.second).arg(esc(t.first)) : esc(t.first));
            total += t.second;
        }
        datos << QStringLiteral("<b>Piezas</b> (%1): %2").arg(total).arg(p.join(QStringLiteral(", ")));
    }
    if (r.pines > 0) datos << QStringLiteral("<b>Pines en sus conectores</b>: %1").arg(r.pines);
    datos << QStringLiteral("<b>Dibujo</b>: %1")
                 .arg(r.svg.isEmpty() ? QStringLiteral("no tiene uno propio") : esc(QFileInfo(r.svg).fileName()));
    h += QStringLiteral("<ul><li>") + datos.join(QStringLiteral("</li><li>")) + QStringLiteral("</li></ul>");
    if (!r.comentario.isEmpty()) h += html_pre(r.comentario);
    return h;
}

QString html_pre(const QString& texto)
{
    return QStringLiteral("<pre style='white-space:pre-wrap'>%1</pre>").arg(esc(texto));
}

QString html_opciones(const ArgumentosCli& a)
{
    QString h;
    h += QStringLiteral("<h2>Las opciones de %1</h2>").arg(esc(a.programa.isEmpty() ? QStringLiteral("mcu-sim") : a.programa));
    if (!a.version.isEmpty()) h += QStringLiteral("<p>Versión %1</p>").arg(esc(a.version));
    if (!a.posicionales.isEmpty()) {
        h += QStringLiteral("<h3>Lo que va sin guion</h3><table border='1' cellspacing='0' cellpadding='4'>"
                            "<tr><th>Nombre</th><th>Tipo</th><th></th><th>Para qué</th></tr>");
        for (const PosicionalCli& p : a.posicionales)
            h += QStringLiteral("<tr><td><code>%1</code></td><td>%2</td><td>%3</td><td>%4</td></tr>")
                     .arg(esc(p.nombre), esc(p.tipo),
                          p.obligatorio ? QStringLiteral("obligatorio") : QStringLiteral("opcional"),
                          esc(p.ayuda));
        h += QStringLiteral("</table>");
    }
    // Por grupos, en el orden en que llegan
    QStringList grupos;
    for (const OpcionCli& o : a.opciones)
        if (!grupos.contains(o.grupo)) grupos << o.grupo;
    for (const QString& g : grupos) {
        h += QStringLiteral("<h3>%1</h3><table border='1' cellspacing='0' cellpadding='4'>"
                            "<tr><th>Opción</th><th>Valor</th><th>Por omisión</th><th>Para qué</th></tr>")
                 .arg(g.isEmpty() ? QStringLiteral("Generales") : esc(g));
        for (const OpcionCli& o : a.opciones) {
            if (o.grupo != g) continue;
            QString valor;
            if (o.forma == QLatin1String("valor")) valor = o.tipo;
            else if (o.forma == QLatin1String("valor_opcional")) valor = QStringLiteral("[") + o.tipo + QStringLiteral("]");
            else if (o.forma == QLatin1String("accion")) valor = QStringLiteral("(acción)");
            if (!o.unidad.isEmpty()) valor += QStringLiteral(" ") + o.unidad;
            if (o.repetible) valor += QStringLiteral(", repetible");
            QString ayuda = esc(o.ayuda);
            if (!o.ejemplo.isEmpty())
                ayuda += QStringLiteral("<br><i>p. ej.</i> <code>%1=%2</code>").arg(esc(o.nombre), esc(o.ejemplo));
            h += QStringLiteral("<tr><td><code>%1</code></td><td>%2</td><td>%3</td><td>%4</td></tr>")
                     .arg(esc(o.nombre), esc(valor), esc(o.omision), ayuda);
        }
        h += QStringLiteral("</table>");
    }
    return h;
}

QString carpeta_piezas(const QString& ejecutable, const QString& directorio)
{
    QStringList bases;
    const QFileInfo fe(ejecutable);
    if (!ejecutable.isEmpty()) {
        bases << fe.absoluteDir().absolutePath();
        QDir arriba = fe.absoluteDir();
        if (arriba.cdUp()) bases << arriba.absolutePath();
    }
    if (!directorio.isEmpty()) bases << QDir(directorio).absolutePath();
    for (const QString& b : bases) {
        const QString c = QDir(b).filePath(QStringLiteral("biblioteca/piezas"));
        if (QFileInfo(c).isDir()) return QDir(c).absolutePath();
    }
    return {};
}

QStringList tipos_de_piezas(const QString& carpeta)
{
    QStringList t;
    if (carpeta.isEmpty()) return t;
    const QStringList fs = QDir(carpeta).entryList({QStringLiteral("*.pieza.xml")}, QDir::Files, QDir::Name);
    for (const QString& f : fs) t << f.left(f.size() - int(sizeof(".pieza.xml") - 1));
    t.sort(Qt::CaseInsensitive);
    return t;
}

} // namespace mcusim
