// =============================================================================
// carpetas_busqueda.cpp — Ver carpetas_busqueda.h
// =============================================================================
#include "carpetas_busqueda.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

namespace mcusim {

namespace {
QString con_barra(const QString& c)
{
    if (c.isEmpty() || c.endsWith(QLatin1Char('/')) || c.endsWith(QLatin1Char('\\'))) return c;
    return c + QLatin1Char('/');
}
bool hay(const QString& r) { return QFileInfo(r).isFile(); }
}

QString busca_placa(const QString& f, const QString& carpeta, const QStringList& lista, QStringList* buscadas)
{
    QStringList nombres{f};
    if (!f.endsWith(QLatin1String(".xml"))) nombres << f + QStringLiteral(".xml");
    if (QDir::isAbsolutePath(f)) {
        for (const QString& n : nombres)
            if (hay(n)) return QDir::cleanPath(n);
        if (buscadas) *buscadas << f;
        return QString();
    }
    QStringList sitios{con_barra(carpeta)};
    for (const QString& c : lista)
        if (!c.trimmed().isEmpty()) sitios << con_barra(c);
    for (const QString& c : sitios) {
        for (const QString& n : nombres)
            if (hay(c + n)) {
                // Con «..», desde la carpeta como está en el disco: limpiar la
                // ruta a mano subiría por otro sitio si hay un enlace (en
                // macOS, /var es /private/var)
                if (n.contains(QLatin1String(".."))) {
                    const QString base = QFileInfo(c.isEmpty() ? QStringLiteral(".") : c).canonicalFilePath();
                    if (!base.isEmpty()) return QDir::cleanPath(QDir(base).absoluteFilePath(n));
                }
                return QDir::cleanPath(QFileInfo(c + n).absoluteFilePath());
            }
        if (buscadas) *buscadas << (c.isEmpty() ? QStringLiteral(".") : c);
    }
    return QString();
}

QStringList argumentos_buscar(const QStringList& lista)
{
    QStringList a;
    for (const QString& c : lista)
        if (!c.trimmed().isEmpty()) a << QStringLiteral("--buscar") << c;
    return a;
}

QString nombre_si_se_encuentra(const QString& ruta, const QString& carpeta, const QStringList& lista)
{
    const QString n = QFileInfo(ruta).fileName();
    if (n.isEmpty()) return QString();
    const QString r = busca_placa(n, carpeta, lista);
    if (r.isEmpty()) return QString();
    const QString a = QDir::cleanPath(QFileInfo(r).absoluteFilePath());
    const QString b = QDir::cleanPath(QFileInfo(ruta).absoluteFilePath());
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0 ? n : QString();
#else
    return a == b ? n : QString();
#endif
}

QString raiz_xml(const QString& ruta, QString* nombre)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    // Lo de antes de la raíz: la declaración, comentarios largos (las placas
    // de mcu-sim llevan una cabecera de decenas de líneas)
    const QString t = QString::fromUtf8(f.read(64 * 1024));
    int i = 0;
    while (i < t.size()) {
        const int lt = t.indexOf(QLatin1Char('<'), i);
        if (lt < 0) return QString();
        if (t.mid(lt, 4) == QLatin1String("<!--")) {
            const int fin = t.indexOf(QLatin1String("-->"), lt + 4);
            if (fin < 0) return QString();
            i = fin + 3;
            continue;
        }
        if (t.mid(lt, 2) == QLatin1String("<?") || t.mid(lt, 2) == QLatin1String("<!")) {
            const int fin = t.indexOf(QLatin1Char('>'), lt);
            if (fin < 0) return QString();
            i = fin + 1;
            continue;
        }
        static const QRegularExpression re(QStringLiteral("^<([A-Za-z_][\\w.-]*)([^>]*)>"));
        const auto m = re.match(t.mid(lt, 4096));
        if (!m.hasMatch()) return QString();
        if (nombre) {
            static const QRegularExpression rn(QStringLiteral("\\bnombre\\s*=\\s*\"([^\"]*)\""));
            const auto mn = rn.match(m.captured(2));
            *nombre = mn.hasMatch() ? mn.captured(1) : QString();
        }
        return m.captured(1);
    }
    return QString();
}

QVector<EntradaCatalogo> catalogo(const QStringList& lista)
{
    QVector<EntradaCatalogo> r;
    QHash<QString, QString> visto;   // fichero -> ruta del primero
    for (const QString& c : lista) {
        if (c.trimmed().isEmpty()) continue;
        const QDir d(c);
        const QStringList fs = d.entryList({QStringLiteral("*.xml")}, QDir::Files, QDir::Name);
        for (const QString& f : fs) {
            EntradaCatalogo e;
            e.fichero = f;
            e.ruta = QDir::cleanPath(d.absoluteFilePath(f));
            e.carpeta = c;
            const QString raiz = raiz_xml(e.ruta, &e.nombre);
            if (raiz != QLatin1String("placa") && raiz != QLatin1String("sistema")) continue;
            e.sistema = raiz == QLatin1String("sistema");
            const QString clave =
#ifdef Q_OS_WIN
                f.toLower();
#else
                f;
#endif
            if (visto.contains(clave)) e.tapada_por = visto.value(clave);
            else visto.insert(clave, e.ruta);
            r << e;
        }
    }
    return r;
}

namespace {
QString real(const QString& r)
{
    const QString c = QFileInfo(r).canonicalFilePath();
    return c.isEmpty() ? QDir::cleanPath(QFileInfo(r).absoluteFilePath()) : c;
}
}

QString ruta_relativa(const QString& carpeta, const QString& ruta)
{
    const QString c = QFileInfo(carpeta).canonicalFilePath(), r = QFileInfo(ruta).canonicalFilePath();
    if (c.isEmpty() || r.isEmpty()) return QDir(carpeta).relativeFilePath(ruta);
    return QDir(c).relativeFilePath(r);
}

QString ruta_desde(const QString& carpeta, const QString& rel)
{
    if (QDir::isAbsolutePath(rel)) return QDir::cleanPath(rel);
    return QDir::cleanPath(QDir(real(carpeta)).absoluteFilePath(rel));
}

namespace {
QStringList& globales()
{
    static QStringList l;
    return l;
}
}
void pon_carpetas_globales(const QStringList& l) { globales() = l; }
QStringList carpetas_globales() { return globales(); }

QStringList carpetas_por_omision(const QString& ejecutable, const QString& directorio)
{
    QStringList candidatas;
    if (!ejecutable.isEmpty()) {
        const QDir e = QFileInfo(ejecutable).absoluteDir();
        candidatas << e.absoluteFilePath(QStringLiteral("../placas")) << e.absoluteFilePath(QStringLiteral("placas"));
    }
    if (!directorio.isEmpty()) candidatas << QDir(directorio).absoluteFilePath(QStringLiteral("placas"));
    for (const QString& c : candidatas)
        if (QFileInfo(c).isDir()) return {QDir::cleanPath(c)};
    return {};
}

} // namespace mcusim
