// =============================================================================
// carpetas_ui.cpp — Ver carpetas_ui.h
// =============================================================================
#include "carpetas_ui.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace mcusim {

DialogoCarpetas::DialogoCarpetas(const QStringList& lista, bool elegir, QWidget* padre)
    : QDialog(padre), elegir_(elegir)
{
    setWindowTitle(elegir ? tr("Catalogo de placas y sistemas") : tr("Carpetas de busqueda"));
    auto* v = new QVBoxLayout(this);
    auto* ayuda = new QLabel(
        tr("Las carpetas en las que se buscan las placas y los sistemas que se nombran sin ruta "
           "(<tt>fichero=\"nucleo_f446re.xml\"</tt> en un sistema, o la placa que se lanza), "
           "<b>en este orden</b>: primero junto al sistema, y luego en cada una. Con dos "
           "ficheros del mismo nombre vale el de la primera carpeta que lo tiene."),
        this);
    ayuda->setWordWrap(true);
    v->addWidget(ayuda);

    auto* sp = new QSplitter(Qt::Vertical, this);
    auto* arriba = new QWidget(sp);
    auto* h = new QHBoxLayout(arriba);
    h->setContentsMargins(0, 0, 0, 0);
    lista_ = new QListWidget(arriba);
    lista_->setObjectName(QStringLiteral("carpetas"));
    lista_->setDragDropMode(QAbstractItemView::InternalMove);
    h->addWidget(lista_, 1);
    auto* bv = new QVBoxLayout;
    auto boton = [&](const QString& t, const char* nombre) {
        auto* b = new QPushButton(t, arriba);
        b->setObjectName(QLatin1String(nombre));
        bv->addWidget(b);
        return b;
    };
    auto* mas = boton(tr("Añadir…"), "anadir");
    auto* mod = boton(tr("Modificar…"), "modificar");
    auto* sube = boton(tr("Subir"), "subir");
    auto* baja = boton(tr("Bajar"), "bajar");
    auto* menos = boton(tr("Quitar"), "quitar");
    bv->addStretch();
    h->addLayout(bv);

    arbol_ = new QTreeWidget(sp);
    arbol_->setObjectName(QStringLiteral("catalogo"));
    arbol_->setHeaderLabels({tr("Fichero"), tr("Que es"), tr("Nombre"), tr("Carpeta")});
    arbol_->setRootIsDecorated(false);
    arbol_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    sp->addWidget(arriba);
    sp->addWidget(arbol_);
    sp->setStretchFactor(1, 2);
    v->addWidget(sp, 1);
    estado_ = new QLabel(this);
    estado_->setObjectName(QStringLiteral("estado"));
    estado_->setWordWrap(true);
    v->addWidget(estado_);

    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    v->addWidget(bb);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (elegir_) {
        bb->button(QDialogButtonBox::Ok)->setText(tr("Elegir"));
        connect(arbol_, &QTreeWidget::itemDoubleClicked, this, [this] {
            if (elegida()) accept();
        });
    }

    connect(mas, &QPushButton::clicked, this, [this] {
        const QString c = QFileDialog::getExistingDirectory(this, tr("Carpeta de busqueda"));
        if (!c.isEmpty()) anade(c);
    });
    connect(mod, &QPushButton::clicked, this, [this] {
        const int f = lista_->currentRow();
        if (f < 0) return;
        const QString c = QFileDialog::getExistingDirectory(this, tr("Carpeta de busqueda"),
                                                            lista_->item(f)->text());
        if (!c.isEmpty()) modifica(f, c);
    });
    connect(sube, &QPushButton::clicked, this, [this] { mueve(lista_->currentRow(), -1); });
    connect(baja, &QPushButton::clicked, this, [this] { mueve(lista_->currentRow(), 1); });
    connect(menos, &QPushButton::clicked, this, [this] { quita(lista_->currentRow()); });
    // Arrastrando, o con un doble clic (que modifica a mano)
    connect(lista_->model(), &QAbstractItemModel::rowsMoved, this, &DialogoCarpetas::rehace_catalogo);
    connect(lista_, &QListWidget::itemChanged, this, &DialogoCarpetas::rehace_catalogo);

    pon_lista(lista);
    resize(760, 520);
}

QStringList DialogoCarpetas::lista() const
{
    QStringList l;
    for (int i = 0; i < lista_->count(); ++i) {
        const QString t = lista_->item(i)->text().trimmed();
        if (!t.isEmpty()) l << t;
    }
    return l;
}

void DialogoCarpetas::pon_lista(const QStringList& l)
{
    lista_->clear();
    for (const QString& c : l) {
        auto* it = new QListWidgetItem(c, lista_);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
    }
    rehace_catalogo();
}

void DialogoCarpetas::anade(const QString& carpeta)
{
    const QString c = QDir::cleanPath(carpeta);
    if (lista().contains(c)) return;
    auto* it = new QListWidgetItem(c, lista_);
    it->setFlags(it->flags() | Qt::ItemIsEditable);
    lista_->setCurrentItem(it);
    rehace_catalogo();
}

void DialogoCarpetas::modifica(int fila, const QString& carpeta)
{
    if (fila < 0 || fila >= lista_->count()) return;
    lista_->item(fila)->setText(QDir::cleanPath(carpeta));
    rehace_catalogo();
}

void DialogoCarpetas::mueve(int fila, int delta)
{
    const int a = fila + delta;
    if (fila < 0 || fila >= lista_->count() || a < 0 || a >= lista_->count()) return;
    QListWidgetItem* it = lista_->takeItem(fila);
    lista_->insertItem(a, it);
    lista_->setCurrentRow(a);
    rehace_catalogo();
}

void DialogoCarpetas::quita(int fila)
{
    if (fila < 0 || fila >= lista_->count()) return;
    delete lista_->takeItem(fila);
    rehace_catalogo();
}

const EntradaCatalogo* DialogoCarpetas::elegida() const
{
    const QTreeWidgetItem* it = arbol_->currentItem();
    if (!it) return nullptr;
    const int i = it->data(0, Qt::UserRole).toInt();
    return i >= 0 && i < entradas_.size() ? &entradas_[i] : nullptr;
}

void DialogoCarpetas::rehace_catalogo()
{
    const QStringList l = lista();
    entradas_ = catalogo(l);
    arbol_->clear();
    int tapadas = 0, placas = 0, sistemas = 0;
    for (int i = 0; i < entradas_.size(); ++i) {
        const EntradaCatalogo& e = entradas_[i];
        auto* it = new QTreeWidgetItem(arbol_, {e.fichero, e.sistema ? tr("sistema") : tr("placa"), e.nombre,
                                                e.carpeta});
        it->setData(0, Qt::UserRole, i);
        it->setToolTip(0, e.ruta);
        if (!e.tapada_por.isEmpty()) {
            ++tapadas;
            for (int c = 0; c < 4; ++c) it->setForeground(c, QBrush(Qt::gray));
            it->setToolTip(0, tr("%1\ntapada por %2, de una carpeta anterior: con este nombre se usa "
                                 "aquella").arg(e.ruta, e.tapada_por));
        } else (e.sistema ? sistemas : placas)++;
    }
    QStringList faltan;
    for (const QString& c : l)
        if (!QFileInfo(c).isDir()) faltan << c;
    QString t = tr("%1 placas y %2 sistemas que se encuentran por su nombre").arg(placas).arg(sistemas);
    if (tapadas) t += tr("; %1 tapados por otro del mismo nombre de una carpeta anterior (en gris)").arg(tapadas);
    if (!faltan.isEmpty()) t += tr(". <b>No existen</b>: %1").arg(faltan.join(QStringLiteral(", ")).toHtmlEscaped());
    estado_->setText(t);
}

} // namespace mcusim
