// =============================================================================
// ventana_ayuda.cpp — véase ventana_ayuda.h
// =============================================================================
#include "ventana_ayuda.h"

#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace mcusim {

VistaSvg::VistaSvg(QWidget* padre) : QWidget(padre)
{
    setObjectName(QStringLiteral("ayuda_dibujo"));
    setMinimumHeight(120);
}

bool VistaSvg::carga(const QString& fichero)
{
    const bool ok = !fichero.isEmpty() && svg_.load(fichero) && svg_.isValid();
    if (!ok) svg_.load(QByteArray());
    setVisible(ok);
    update();
    return ok;
}

void VistaSvg::vacia()
{
    svg_.load(QByteArray());
    setVisible(false);
}

void VistaSvg::paintEvent(QPaintEvent*)
{
    if (!svg_.isValid()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QSizeF t = svg_.viewBoxF().size();
    if (t.isEmpty()) t = svg_.defaultSize();
    if (t.isEmpty()) t = QSizeF(4, 3);
    const QRectF caja = QRectF(rect()).adjusted(6, 6, -6, -6);
    t.scale(caja.size(), Qt::KeepAspectRatio);
    const QRectF r(caja.center() - QPointF(t.width() / 2, t.height() / 2), t);
    svg_.render(&p, r);
}

namespace {

QTextBrowser* nuevo_navegador(QWidget* padre, const QString& nombre)
{
    auto* b = new QTextBrowser(padre);
    b->setObjectName(nombre);
    b->setOpenLinks(false);
    b->setOpenExternalLinks(false);
    return b;
}

} // namespace

VentanaAyuda::VentanaAyuda(const QString& titulo, QWidget* padre) : QWidget(padre, Qt::Window)
{
    setWindowTitle(titulo + QStringLiteral(" — mcu-sim-gui"));
    resize(980, 700);
    auto* caja = new QVBoxLayout(this);
    caja->setContentsMargins(4, 4, 4, 4);
    pila_ = new QStackedWidget(this);
    caja->addWidget(pila_, 1);
    pie_ = new QLabel(this);
    pie_->setObjectName(QStringLiteral("ayuda_pie"));
    pie_->setVisible(false);
    caja->addWidget(pie_);

    // Documento: el índice y el texto
    auto* corte = new QSplitter(Qt::Horizontal, pila_);
    indice_ = new QTreeWidget(corte);
    indice_->setObjectName(QStringLiteral("ayuda_indice"));
    indice_->setHeaderHidden(true);
    doc_ = nuevo_navegador(corte, QStringLiteral("ayuda_texto"));
    corte->addWidget(indice_);
    corte->addWidget(doc_);
    corte->setStretchFactor(0, 1);
    corte->setStretchFactor(1, 3);
    corte->setSizes({250, 730});
    pila_->addWidget(corte);
    connect(doc_, &QTextBrowser::anchorClicked, this, &VentanaAyuda::sigue_enlace);
    connect(indice_, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem* it) { ir_a(it->data(0, Qt::UserRole).toInt()); });

    // Lista: el filtro y los elementos a la izquierda; el texto y el dibujo a
    // la derecha
    auto* corte2 = new QSplitter(Qt::Horizontal, pila_);
    auto* izq = new QWidget(corte2);
    auto* ci = new QVBoxLayout(izq);
    ci->setContentsMargins(0, 0, 0, 0);
    cabecera_ = new QLabel(izq);
    cabecera_->setObjectName(QStringLiteral("ayuda_cabecera"));
    cabecera_->setWordWrap(true);
    cabecera_->setVisible(false);
    filtro_ = new QLineEdit(izq);
    filtro_->setObjectName(QStringLiteral("ayuda_filtro"));
    filtro_->setPlaceholderText(tr("Filtrar..."));
    filtro_->setClearButtonEnabled(true);
    lista_ = new QListWidget(izq);
    lista_->setObjectName(QStringLiteral("ayuda_lista"));
    ci->addWidget(cabecera_);
    ci->addWidget(filtro_);
    ci->addWidget(lista_, 1);
    derecha_ = new QSplitter(Qt::Vertical, corte2);
    ficha_ = nuevo_navegador(derecha_, QStringLiteral("ayuda_ficha"));
    dibujo_ = new VistaSvg(derecha_);
    dibujo_->setVisible(false);
    derecha_->addWidget(ficha_);
    derecha_->addWidget(dibujo_);
    derecha_->setStretchFactor(0, 1);
    derecha_->setStretchFactor(1, 1);
    corte2->addWidget(izq);
    corte2->addWidget(derecha_);
    corte2->setStretchFactor(0, 1);
    corte2->setStretchFactor(1, 3);
    corte2->setSizes({260, 720});
    pila_->addWidget(corte2);
    connect(ficha_, &QTextBrowser::anchorClicked, this, &VentanaAyuda::sigue_enlace);
    connect(filtro_, &QLineEdit::textChanged, this, &VentanaAyuda::filtra);
    connect(lista_, &QListWidget::currentRowChanged, this, &VentanaAyuda::elige);
}

QTextBrowser* VentanaAyuda::texto() const
{
    return pila_->currentIndex() == 0 ? doc_ : ficha_;
}

bool VentanaAyuda::documento(const QUrl& fuente)
{
    pila_->setCurrentIndex(0);
    const QString f = fuente.scheme() == QLatin1String("qrc")
                          ? QStringLiteral(":") + fuente.path()
                          : fuente.toLocalFile();
    if (!QFileInfo::exists(f)) {
        doc_->setHtml(tr("<p>No está: <code>%1</code></p>").arg(fuente.toString().toHtmlEscaped()));
        rehace_indice();
        return false;
    }
    // El Markdown SIN HTML: un `*<retardo>*` de la guía es texto, y como HTML
    // abriría una etiqueta que se traga el resto del documento. Las imágenes
    // y los enlaces se resuelven desde el documento (`setBaseUrl`)
    QFile fi(f);
    if (!fi.open(QIODevice::ReadOnly)) return false;
    fuente_ = fuente;
    doc_->clear();
    doc_->document()->setBaseUrl(fuente);
    doc_->document()->setMarkdown(QString::fromUtf8(fi.readAll()),
                                  QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub |
                                                                  QTextDocument::MarkdownNoHTML));
    rehace_indice();
    return true;
}

void VentanaAyuda::html(const QString& h)
{
    pila_->setCurrentIndex(0);
    fuente_ = QUrl();
    doc_->document()->setBaseUrl(QUrl());
    doc_->setHtml(h);
    rehace_indice();
}

void VentanaAyuda::lista(const QStringList& nombres, const QStringList& pistas, Detalle detalle,
                         const QString& cabecera)
{
    pila_->setCurrentIndex(1);
    detalle_ = std::move(detalle);
    cabecera_->setText(cabecera);
    cabecera_->setVisible(!cabecera.isEmpty());
    lista_->clear();
    for (int i = 0; i < nombres.size(); ++i) {
        auto* it = new QListWidgetItem(nombres.at(i), lista_);
        if (i < pistas.size()) it->setToolTip(pistas.at(i));
    }
    ficha_->clear();
    dibujo_->vacia();
    filtra(filtro_->text());
    if (lista_->count() > 0) lista_->setCurrentRow(0);
}

void VentanaAyuda::elige(int i)
{
    if (i < 0 || i >= lista_->count() || !detalle_) return;
    if (lista_->currentRow() != i) {
        lista_->setCurrentRow(i);       // vuelve aquí por la señal
        return;
    }
    QString h, svg;
    detalle_(i, h, svg);
    ficha_->setHtml(h);
    dibujo_->carga(svg);
}

void VentanaAyuda::filtra(const QString& t)
{
    const QString f = t.trimmed();
    for (int i = 0; i < lista_->count(); ++i) {
        QListWidgetItem* it = lista_->item(i);
        it->setHidden(!f.isEmpty() && !it->text().contains(f, Qt::CaseInsensitive) &&
                      !it->toolTip().contains(f, Qt::CaseInsensitive));
    }
}

void VentanaAyuda::ir_a(int posicion)
{
    QTextCursor c(doc_->document());
    c.setPosition(posicion);
    doc_->setTextCursor(c);
    // El título arriba del todo, no donde haya quedado
    const int y = doc_->cursorRect(c).top();
    doc_->verticalScrollBar()->setValue(doc_->verticalScrollBar()->value() + y);
}

QString VentanaAyuda::ancla(const QString& titulo)
{
    QString a;
    for (const QChar c : titulo.trimmed().toLower()) {
        if (c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('_')) a += c;
        else if (c.isSpace()) a += QLatin1Char('-');
    }
    return a;
}

bool VentanaAyuda::ir_al_ancla(const QString& a)
{
    const auto it = anclas_.constFind(a.toLower());
    if (it == anclas_.constEnd()) return false;
    ir_a(it.value());
    return true;
}

void VentanaAyuda::rehace_indice()
{
    indice_->clear();
    anclas_.clear();
    for (QTextBlock b = doc_->document()->begin(); b.isValid(); b = b.next())
        if (b.blockFormat().headingLevel() > 0) {
            const QString k = ancla(b.text());
            if (!anclas_.contains(k)) anclas_.insert(k, b.position());
        }
    QTreeWidgetItem* padres[7] = {};
    for (QTextBlock b = doc_->document()->begin(); b.isValid(); b = b.next()) {
        const int n = b.blockFormat().headingLevel();
        if (n < 1 || n > 3 || b.text().trimmed().isEmpty()) continue;
        QTreeWidgetItem* padre = nullptr;
        for (int k = n - 1; k >= 1 && !padre; --k) padre = padres[k];
        auto* it = padre ? new QTreeWidgetItem(padre) : new QTreeWidgetItem(indice_);
        it->setText(0, b.text().trimmed());
        it->setData(0, Qt::UserRole, b.position());
        padres[n] = it;
        for (int k = n + 1; k < 7; ++k) padres[k] = nullptr;
    }
    indice_->expandToDepth(0);
    indice_->setVisible(indice_->topLevelItemCount() > 0);
}

QStringList VentanaAyuda::titulos() const
{
    QStringList t;
    std::function<void(QTreeWidgetItem*)> recorre = [&](QTreeWidgetItem* it) {
        t << it->text(0);
        for (int i = 0; i < it->childCount(); ++i) recorre(it->child(i));
    };
    for (int i = 0; i < indice_->topLevelItemCount(); ++i) recorre(indice_->topLevelItem(i));
    return t;
}

void VentanaAyuda::sigue_enlace(const QUrl& u)
{
    pie_->setVisible(false);
    const QString s = u.scheme();
    if (s == QLatin1String("http") || s == QLatin1String("https") || s == QLatin1String("mailto")) {
        QDesktopServices::openUrl(u);
        return;
    }
    auto* b = qobject_cast<QTextBrowser*>(sender());
    if (!b) b = texto();
    // Un ancla de la misma página: la de un título, como en GitHub, o una
    // <a name> del HTML
    const QUrl base = b == doc_ ? fuente_ : QUrl();
    const QUrl r = base.resolved(u);
    if (u.hasFragment() && (u.path().isEmpty() || r.adjusted(QUrl::RemoveFragment) == base)) {
        if (b != doc_ || !ir_al_ancla(u.fragment())) b->scrollToAnchor(u.fragment());
        return;
    }
    // Otro documento: solo si viaja con el programa
    const QString f = r.scheme() == QLatin1String("qrc") ? QStringLiteral(":") + r.path() : r.toLocalFile();
    if (!f.isEmpty() && QFileInfo(f).isFile() && b == doc_) {
        if (f.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)) {
            documento(r.adjusted(QUrl::RemoveFragment));
            if (r.hasFragment()) ir_al_ancla(r.fragment());
            return;
        }
        if (r.scheme() != QLatin1String("qrc")) {
            QDesktopServices::openUrl(r);
            return;
        }
    }
    pie_->setText(tr("«%1» no viaja con la ayuda: está en la carpeta doc/ del código fuente "
                     "(Ayuda ▸ Compilación dice de dónde se obtiene)")
                      .arg(u.toString()));
    pie_->setVisible(true);
}

} // namespace mcusim
