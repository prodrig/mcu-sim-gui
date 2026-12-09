#include "ventana_build.h"

#include "carpetas_ui.h"

#include <QJsonArray>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QToolBar>
#include <QUndoCommand>
#include <QUndoStack>

#include "abre.h"
#include "biblioteca.h"
#include "catalogo.h"
#include "exporta_placa.h"
#include "importa.h"
#include "lienzo.h"
#include "lienzo_sistema.h"
#include "panel_sistema.h"
#include "sistema.h"
#include "panel_biblioteca.h"
#include "panel_propiedades.h"
#include "redes.h"
#include "valida.h"

namespace mcusim::build {

// --- La configuración --------------------------------------------------------

QString ConfigBuild::ruta_por_omision()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
           QStringLiteral("/mcu-sim-build.json");
}

ConfigBuild ConfigBuild::lee(const QString& r)
{
    ConfigBuild c;
    c.ruta = r.isEmpty() ? ruta_por_omision() : r;
    QFile f(c.ruta);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        c.mcu_sim = o.value(QLatin1String("mcu_sim")).toString();
        c.ultima_carpeta = o.value(QLatin1String("ultima_carpeta")).toString();
        if (o.contains(QLatin1String("carpetas_busqueda"))) {
            c.carpetas_dadas = true;
            for (const QJsonValue& v : o.value(QLatin1String("carpetas_busqueda")).toArray())
                if (!v.toString().trimmed().isEmpty()) c.carpetas << v.toString();
        }
    }
    if (c.mcu_sim.isEmpty()) c.mcu_sim = qEnvironmentVariable("MCU_SIM");
    return c;
}

QStringList ConfigBuild::carpetas_absolutas() const
{
    if (!carpetas_dadas) return carpetas_por_omision(mcu_sim);
    QStringList l;
    for (const QString& c : carpetas) l << QDir::cleanPath(QDir(QFileInfo(ruta).path()).absoluteFilePath(c));
    return l;
}

bool ConfigBuild::guarda() const
{
    QDir().mkpath(QFileInfo(ruta).path());
    QFile f(ruta);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    QJsonObject o;
    o.insert(QLatin1String("mcu_sim"), mcu_sim);
    o.insert(QLatin1String("ultima_carpeta"), ultima_carpeta);
    if (carpetas_dadas) o.insert(QLatin1String("carpetas_busqueda"), QJsonArray::fromStringList(carpetas));
    f.write(QJsonDocument(o).toJson());
    return true;
}

// --- Deshacer: el documento entero ------------------------------------------

namespace {
class Instantanea : public QUndoCommand {
public:
    Instantanea(std::function<void(const Documento&)> pon, Documento antes, Documento despues, const QString& t)
        : QUndoCommand(t), pon_(std::move(pon)), antes_(std::move(antes)), despues_(std::move(despues)) {}
    void undo() override { pon_(antes_); }
    void redo() override { pon_(despues_); }
private:
    std::function<void(const Documento&)> pon_;
    Documento antes_, despues_;
};
class InstantaneaSistema : public QUndoCommand {
public:
    InstantaneaSistema(std::function<void(const Sistema&)> pon, Sistema antes, Sistema despues, const QString& t)
        : QUndoCommand(t), pon_(std::move(pon)), antes_(std::move(antes)), despues_(std::move(despues)) {}
    void undo() override { pon_(antes_); }
    void redo() override { pon_(despues_); }
private:
    std::function<void(const Sistema&)> pon_;
    Sistema antes_, despues_;
};
} // namespace

// --- La ventana --------------------------------------------------------------

VentanaBuild::VentanaBuild(const QString& datos, const QString& config, QWidget* padre)
    : QMainWindow(padre), cfg_(ConfigBuild::lee(config))
{
    // Las carpetas de búsqueda valen desde ya: para leer los sistemas
    pon_carpetas_globales(cfg_.carpetas_absolutas());
    const QString d = datos.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : datos;
    bib_ = new Biblioteca(d);
    cat_ = new Catalogo(bib_);
    pila_ = new QUndoStack(this);
    lienzo_ = new Lienzo(cat_, this);
    lienzo_sis_ = new LienzoSistema(bib_, this);
    centro_ = new QStackedWidget(this);
    centro_->addWidget(lienzo_);
    centro_->addWidget(lienzo_sis_);
    setCentralWidget(centro_);

    panel_bib_ = new PanelBiblioteca(bib_, this);
    auto* db = new QDockWidget(QStringLiteral("Biblioteca"), this);
    db->setObjectName(QStringLiteral("biblioteca"));
    db->setWidget(panel_bib_);
    addDockWidget(Qt::LeftDockWidgetArea, db);
    panel_prop_ = new PanelPropiedades(lienzo_, this);
    panel_sis_ = new PanelSistema(lienzo_sis_, this);
    props_ = new QStackedWidget(this);
    props_->addWidget(panel_prop_);
    props_->addWidget(panel_sis_);
    auto* dp = new QDockWidget(QStringLiteral("Propiedades"), this);
    dp->setObjectName(QStringLiteral("propiedades"));
    dp->setWidget(props_);
    addDockWidget(Qt::RightDockWidgetArea, dp);
    log_ = new QPlainTextEdit(this);
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(2000);
    auto* dl = new QDockWidget(QStringLiteral("Mensajes"), this);
    dl->setObjectName(QStringLiteral("mensajes"));
    dl->setWidget(log_);
    addDockWidget(Qt::BottomDockWidgetArea, dl);

    // Las acciones
    auto* m_arch = menuBar()->addMenu(QStringLiteral("&Archivo"));
    auto* a_nuevo = m_arch->addAction(QStringLiteral("&Nueva placa"), this, [this] {
        if (puede_cerrar()) nuevo();
    });
    a_nuevo->setShortcut(QKeySequence::New);
    auto* a_nuevo_sis = m_arch->addAction(QStringLiteral("Nuevo &sistema"), this, [this] {
        if (puede_cerrar()) nuevo_sistema();
    });
    a_nuevo_sis->setShortcut(QStringLiteral("Ctrl+Shift+N"));
    a_nuevo_sis->setToolTip(QStringLiteral("Placas de la pestaña Tarjetas, enchufadas con acoples y hilos"));
    auto* a_abrir = m_arch->addAction(QStringLiteral("&Abrir…"), this, &VentanaBuild::abre_dialogo);
    a_abrir->setShortcut(QKeySequence::Open);
    auto* a_exp = m_arch->addAction(QStringLiteral("&Exportar"), this, [this] { exporta_dialogo(false); });
    a_exp->setShortcut(QKeySequence::Save);
    a_exp->setToolTip(QStringLiteral("Escribe el XML de la placa y su SVG, o el del sistema (valida antes con mcu-sim)"));
    auto* a_como = m_arch->addAction(QStringLiteral("Exportar &como…"), this, [this] { exporta_dialogo(true); });
    a_como->setShortcut(QKeySequence::SaveAs);
    m_arch->addSeparator();
    m_arch->addAction(QStringLiteral("Abrir del &catálogo…"), this, [this] { abre_del_catalogo(); })
        ->setObjectName(QStringLiteral("abrir_catalogo"));
    m_arch->addAction(QStringLiteral("Carpetas de &búsqueda…"), this, [this] { edita_carpetas(); })
        ->setObjectName(QStringLiteral("carpetas_busqueda"));
    m_arch->addAction(QStringLiteral("A&justes…"), this, &VentanaBuild::ajustes);
    m_arch->addSeparator();
    auto* a_salir = m_arch->addAction(QStringLiteral("&Salir"), this, &QWidget::close);
    a_salir->setShortcut(QKeySequence::Quit);

    auto* m_ed = menuBar()->addMenu(QStringLiteral("&Editar"));
    QAction* a_des = pila_->createUndoAction(this, QStringLiteral("Deshacer"));
    a_des->setShortcut(QKeySequence::Undo);
    QAction* a_reh = pila_->createRedoAction(this, QStringLiteral("Rehacer"));
    a_reh->setShortcut(QKeySequence::Redo);
    m_ed->addAction(a_des);
    m_ed->addAction(a_reh);
    m_ed->addSeparator();
    a_girar_ = m_ed->addAction(QStringLiteral("&Girar 90°"), this, [this] { modo_ == EnPlaca ? lienzo_->gira(90) : lienzo_sis_->gira(90); });
    a_girar_->setShortcut(Qt::Key_R);
    a_borrar_ = m_ed->addAction(QStringLiteral("&Borrar"), this, [this] { modo_ == EnPlaca ? lienzo_->borra() : lienzo_sis_->borra(); });
    a_borrar_->setShortcuts({QKeySequence::Delete, Qt::Key_Backspace});

    auto* m_con = menuBar()->addMenu(QStringLiteral("&Conexiones"));
    a_unir_curva_ = m_con->addAction(QStringLiteral("Unir con &curva"), this, [this] { modo_ == EnPlaca ? lienzo_->une(false) : lienzo_sis_->une(false); });
    a_unir_curva_->setShortcut(QStringLiteral("Ctrl+U"));
    a_unir_tramos_ = m_con->addAction(QStringLiteral("Unir en &tramos"), this, [this] { modo_ == EnPlaca ? lienzo_->une(true) : lienzo_sis_->une(true); });
    a_unir_tramos_->setShortcut(QStringLiteral("Ctrl+T"));
    a_acoplar_ = m_con->addAction(QStringLiteral("&Acoplar los conectores"), this, [this] { lienzo_sis_->acopla(); });
    a_acoplar_->setShortcut(QStringLiteral("Ctrl+K"));
    a_acoplar_->setToolTip(QStringLiteral("En un sistema: enchufa los conectores de los pines elegidos, uno de cada"));
    m_con->addSeparator();
    a_trazado_ = m_con->addAction(QStringLiteral("Curva ↔ tramos"), this, [this] { modo_ == EnPlaca ? lienzo_->alterna_trazado() : lienzo_sis_->alterna_trazado(); });
    a_trazado_->setShortcut(QStringLiteral("Ctrl+L"));
    a_visible_ = m_con->addAction(QStringLiteral("&Ocultar / mostrar"), this, [this] { modo_ == EnPlaca ? lienzo_->alterna_visible() : lienzo_sis_->alterna_visible(); });
    a_visible_->setShortcut(QStringLiteral("Ctrl+H"));
    a_ocultas_ = m_con->addAction(QStringLiteral("Ver las ocultas"));
    a_ocultas_->setCheckable(true);
    a_ocultas_->setChecked(true);
    connect(a_ocultas_, &QAction::toggled, lienzo_, &Lienzo::mostrar_ocultas);
    connect(a_ocultas_, &QAction::toggled, lienzo_sis_, &LienzoSistema::mostrar_ocultas);

    auto* m_placa = menuBar()->addMenu(QStringLiteral("&Ver"));
    auto* a_val = m_placa->addAction(QStringLiteral("&Validar con mcu-sim"), this, &VentanaBuild::valida_ahora);
    a_val->setShortcut(QStringLiteral("F5"));
    auto* a_ver = m_placa->addAction(QStringLiteral("&Verlo todo"), this, [this] {
        modo_ == EnPlaca ? lienzo_->ajusta_vista() : lienzo_sis_->ajusta_vista();
    });
    a_ver->setShortcut(QStringLiteral("Ctrl+0"));

    auto* tb = addToolBar(QStringLiteral("Placa"));
    tb->setObjectName(QStringLiteral("barra"));
    tb->addAction(a_nuevo);
    tb->addAction(a_nuevo_sis);
    tb->addAction(a_abrir);
    tb->addAction(a_exp);
    tb->addSeparator();
    tb->addAction(a_des);
    tb->addAction(a_reh);
    tb->addSeparator();
    tb->addAction(a_unir_curva_);
    tb->addAction(a_unir_tramos_);
    tb->addAction(a_acoplar_);
    tb->addAction(a_trazado_);
    tb->addAction(a_visible_);
    tb->addAction(a_girar_);
    tb->addAction(a_borrar_);
    tb->addSeparator();
    tb->addAction(a_val);
    tb->addAction(a_ver);

    connect(lienzo_, &Lienzo::cambiado, this, &VentanaBuild::cambiado);
    connect(lienzo_, &Lienzo::mensaje, this, [this](const QString& t) { dice(t); });
    connect(lienzo_, &Lienzo::seleccion_cambiada, this, &VentanaBuild::actualiza_acciones);
    connect(lienzo_sis_, &LienzoSistema::cambiado, this, &VentanaBuild::cambiado_sistema);
    connect(lienzo_sis_, &LienzoSistema::mensaje, this, [this](const QString& t) { if (!t.isEmpty()) dice(t); });
    connect(lienzo_sis_, &LienzoSistema::seleccion_cambiada, this, &VentanaBuild::actualiza_acciones);
    connect(panel_bib_, &PanelBiblioteca::mensaje, this, [this](const QString& t) { dice(t); });
    connect(panel_bib_, &PanelBiblioteca::refrescada, this, [this] {
        cat_->olvida();
        lienzo_->pon_documento(lienzo_->documento());
        lienzo_sis_->olvida_tarjetas();
        lienzo_sis_->pon_sistema(lienzo_sis_->sistema());
    });
    connect(panel_bib_, &PanelBiblioteca::pedida, this, [this](const Entrada& e) {
        if (modo_ == EnPlaca) lienzo_->coloca(e, lienzo_->mapToScene(lienzo_->viewport()->rect().center()));
        else lienzo_sis_->coloca(e, lienzo_sis_->mapToScene(lienzo_sis_->viewport()->rect().center()));
    });
    connect(pila_, &QUndoStack::cleanChanged, this, &VentanaBuild::actualiza_titulo);

    // La biblioteca: del índice, y si no hay carpetas, las de mcu-sim
    QApplication::setOverrideCursor(Qt::WaitCursor);
    bib_->abre();
    QApplication::restoreOverrideCursor();
    carpetas_iniciales();
    panel_bib_->rellena();
    for (const QString& e : bib_->errores()) dice(e, true);

    resize(1400, 880);
    nuevo();
}

VentanaBuild::~VentanaBuild()
{
    // Primero lo que mira al lienzo y a la biblioteca, luego ellos; la pila
    // avisa de que queda limpia al irse
    pila_->disconnect(this);
    delete pila_;
    delete panel_prop_;
    delete panel_sis_;
    delete panel_bib_;
    delete lienzo_;
    delete lienzo_sis_;
    lienzo_ = nullptr;
    lienzo_sis_ = nullptr;
    delete cat_;
    delete bib_;
}

void VentanaBuild::carpetas_iniciales()
{
    if (!bib_->carpetas().isEmpty()) return;
    // MCU_SIM_SRC, o el src/ del ejecutable de mcu-sim (src/build/mcu-sim)
    QStringList srcs;
    if (!qEnvironmentVariable("MCU_SIM_SRC").isEmpty()) srcs << qEnvironmentVariable("MCU_SIM_SRC");
    // (o la carpeta del ejecutable: en un paquete de mcu-sim, biblioteca/ y
    // placas/ van a su lado)
    if (!cfg_.mcu_sim.isEmpty()) {
        srcs << QFileInfo(cfg_.mcu_sim).absolutePath();
        srcs << QFileInfo(cfg_.mcu_sim).absoluteDir().filePath(QStringLiteral(".."));
    }
    for (const QString& s : srcs) {
        const QString b = QDir(s).filePath(QStringLiteral("biblioteca"));
        if (!QFileInfo(b + QStringLiteral("/piezas")).isDir()) continue;
        bib_->anade_carpeta(QDir::cleanPath(b));
        const QString p = QDir(s).filePath(QStringLiteral("placas"));
        if (QFileInfo(p).isDir()) bib_->anade_carpeta(QDir::cleanPath(p));
        QApplication::setOverrideCursor(Qt::WaitCursor);
        bib_->refresca(true);
        QApplication::restoreOverrideCursor();
        dice(QStringLiteral("biblioteca: importada la de mcu-sim, %1").arg(QDir::cleanPath(b)));
        return;
    }
    dice(QStringLiteral("la biblioteca está vacía: «Carpetas…» para importar la de mcu-sim (src/biblioteca) y sus placas (src/placas)"));
}

const Documento& VentanaBuild::documento() const { return lienzo_->documento(); }
const Sistema& VentanaBuild::sistema() const { return lienzo_sis_->sistema(); }

void VentanaBuild::pon_modo(Modo m)
{
    modo_ = m;
    centro_->setCurrentIndex(m == EnPlaca ? 0 : 1);
    props_->setCurrentIndex(m == EnPlaca ? 0 : 1);
    a_acoplar_->setVisible(m == EnSistema);
    // La biblioteca, en la pestaña que se usa
    if (auto* tabs = panel_bib_->findChild<QTabWidget*>()) tabs->setCurrentIndex(m == EnPlaca ? 0 : 1);
    actualiza_acciones();
}

void VentanaBuild::pon_sistema(const Sistema& x)
{
    poniendo_ = true;
    lienzo_sis_->pon_sistema(x);
    poniendo_ = false;
    actualiza_titulo();
}

void VentanaBuild::cambiado_sistema(const Sistema& x, const QString& que)
{
    if (poniendo_) return;
    pila_->push(new InstantaneaSistema([this](const Sistema& y) { pon_sistema(y); }, lienzo_sis_->sistema(), x, que));
}

void VentanaBuild::nuevo_sistema()
{
    ruta_.clear();
    perdidos_.clear();
    pila_->clear();
    lienzo_sis_->olvida_pines();
    pon_modo(EnSistema);
    pon_sistema(mcusim::build::Sistema());
    pila_->setClean();
    lienzo_sis_->pon_zoom(3);
    lienzo_sis_->centerOn(100, 60);
    actualiza_titulo();
}

QString VentanaBuild::mensajes() const { return log_->toPlainText(); }

void VentanaBuild::dice(const QString& t, bool error)
{
    log_->appendPlainText((error ? QStringLiteral("✗ ") : QString()) + t);
    statusBar()->showMessage(t, 6000);
}

void VentanaBuild::pon(const Documento& d)
{
    poniendo_ = true;
    lienzo_->pon_documento(d);
    poniendo_ = false;
    informa_redes();
    actualiza_titulo();
}

void VentanaBuild::cambiado(const Documento& d, const QString& que)
{
    if (poniendo_) return;
    pila_->push(new Instantanea([this](const Documento& x) { pon(x); }, lienzo_->documento(), d, que));
}

void VentanaBuild::informa_redes()
{
    const Redes& r = lienzo_->redes();
    static QString ultimo;
    QStringList ls;
    for (const QString& e : r.errores) ls << QStringLiteral("✗ ") + e;
    for (const QString& a : r.avisos) ls << QStringLiteral("⚠ ") + a;
    if (!r.sin_conectar.isEmpty())
        ls << QStringLiteral("⚠ sin conectar (en rojo): %1").arg(r.sin_conectar.join(QStringLiteral(", ")));
    const QString t = ls.join(QLatin1Char('\n'));
    if (t != ultimo && !t.isEmpty()) log_->appendPlainText(t);
    ultimo = t;
}

void VentanaBuild::actualiza_titulo()
{
    const QString n = !ruta_.isEmpty() ? QFileInfo(ruta_).fileName()
                      : modo_ == EnPlaca ? lienzo_->documento().nombre : lienzo_sis_->sistema().nombre;
    setWindowTitle(QStringLiteral("%1%2 — mcu-sim-build").arg(n, pila_->isClean() ? QString() : QStringLiteral(" *")));
}

void VentanaBuild::actualiza_acciones()
{
    const bool sis = modo_ == EnSistema;
    const bool piezas = sis ? !lienzo_sis_->placas_elegidas().isEmpty() : !lienzo_->instancias_elegidas().isEmpty();
    const bool lineas = sis ? !lienzo_sis_->lineas_elegidas().isEmpty() : !lienzo_->conexiones_elegidas().isEmpty();
    a_girar_->setEnabled(piezas);
    a_borrar_->setEnabled(piezas || lineas);
    a_trazado_->setEnabled(lineas);
    a_visible_->setEnabled(lineas);
    const bool dos = (sis ? lienzo_sis_->pines_elegidos().size() : lienzo_->terminales_elegidos().size()) >= 2;
    a_unir_curva_->setEnabled(dos);
    a_unir_tramos_->setEnabled(dos);
    a_acoplar_->setEnabled(sis && dos);
}

void VentanaBuild::nuevo()
{
    ruta_.clear();
    perdidos_.clear();
    pila_->clear();
    lienzo_->olvida_terminales();
    pon_modo(EnPlaca);
    pon(Documento());
    pila_->setClean();
    lienzo_->pon_zoom(6);
    lienzo_->centerOn(50, 40);
    actualiza_acciones();
}

bool VentanaBuild::puede_cerrar()
{
    if (pila_->isClean()) return true;
    const auto r = QMessageBox::question(this, QStringLiteral("mcu-sim-build"),
                                         modo_ == EnPlaca ? QStringLiteral("La placa tiene cambios sin exportar. ¿Se exporta?")
                                                        : QStringLiteral("El sistema tiene cambios sin guardar. ¿Se guarda?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Cancel) return false;
    if (r == QMessageBox::Save) {
        exporta_dialogo(false);
        return pila_->isClean();
    }
    return true;
}

void VentanaBuild::closeEvent(QCloseEvent* e)
{
    if (!puede_cerrar()) {
        e->ignore();
        return;
    }
    cfg_.guarda();
    bib_->guarda();
    e->accept();
}

bool VentanaBuild::abre(const QString& ruta, QString* error, ComoAbrir como)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    const QString t = QString::fromUtf8(f.readAll());
    if (es_sistema(t)) return abre_sistema(t, ruta, error);
    QString e;
    Documento d;
    QStringList avisos;
    if (!tiene_build(t) && como != Reconstruir) {
        // D3-C: una placa que no se hizo aquí no se edita como placa
        if (como == Preguntar) {
            QMessageBox m(QMessageBox::Question, QStringLiteral("Abrir"),
                          QStringLiteral("%1 no se hizo con mcu-sim-build.").arg(QFileInfo(ruta).fileName()),
                          QMessageBox::NoButton, this);
            m.setInformativeText(QStringLiteral("Se puede abrir como un sistema de una tarjeta, para enchufarle "
                                                "otras, o reconstruir en el lienzo con piezas de la biblioteca: "
                                                "en rejilla, con sus comentarios y su dibujo, que la ventana "
                                                "sigue usando."));
            auto* bs = m.addButton(QStringLiteral("Como sistema"), QMessageBox::AcceptRole);
            auto* br = m.addButton(QStringLiteral("Reconstruirla"), QMessageBox::DestructiveRole);
            m.addButton(QMessageBox::Cancel);
            m.exec();
            if (m.clickedButton() == br) return abre(ruta, error, Reconstruir);
            if (m.clickedButton() != bs) return false;
        }
        mcusim::build::Sistema x;
        x.nombre = QFileInfo(ruta).completeBaseName();
        PlacaSis p;
        const Tarjeta tj = lee_tarjeta(ruta);
        p.id = id_placa_libre(x, tj.nombre.isEmpty() ? x.nombre : tj.nombre);
        p.ruta = QFileInfo(ruta).absoluteFilePath();
        p.con_sitio = true;
        x.placas << p;
        x.carpeta = QFileInfo(ruta).absolutePath();
        ruta_.clear();
        perdidos_.clear();
        pila_->clear();
        pon_modo(EnSistema);
        pon_sistema(x);
        pila_->resetClean();
        actualiza_titulo();
        lienzo_sis_->ajusta_vista();
        dice(QStringLiteral("%1: abierta como un sistema de una tarjeta, %2").arg(QFileInfo(ruta).fileName(), p.id));
        return true;
    }
    const QString carpeta = QFileInfo(ruta).absolutePath();
    if (tiene_build(t)) {
        const Abierta ab = abre_placa(t, *cat_, carpeta);
        e = ab.error;
        d = ab.doc;
        avisos = ab.avisos;
        perdidos_ = ab.perdidos;
    } else {
        // Una placa que no salió de aquí: se reconstruye en rejilla, con sus
        // comentarios y SU DIBUJO -el de ilustracion=, o el SVG de al lado-,
        // que la ventana sigue usando
        const PlacaLeida p = lee_placa(t, &e);
        if (e.isEmpty()) d = reconstruye(p, *cat_, &e);
        perdidos_.clear();
        if (!d.instancias.isEmpty()) {
            const QString svg = p.ilustracion.isEmpty()
                                    ? QDir(carpeta).filePath(QFileInfo(ruta).completeBaseName() + QStringLiteral(".svg"))
                                    : QDir(carpeta).absoluteFilePath(p.ilustracion);
            if (QFileInfo::exists(svg)) d.dibujo = QFileInfo(svg).absoluteFilePath();
            perdidos_ = pon_comentarios(t, d);
            dice(QStringLiteral("%1 no se hizo con mcu-sim-build: se reconstruye, con las piezas en rejilla%2")
                     .arg(QFileInfo(ruta).fileName(),
                          d.dibujo.isEmpty() ? QString()
                                             : QStringLiteral(", y conserva su dibujo (%1)").arg(QFileInfo(svg).fileName())));
            if (!perdidos_.isEmpty())
                avisos << QStringLiteral("%1 comentarios no están justo encima de un elemento, y se pierden al "
                                         "exportar:\n    %2").arg(perdidos_.size()).arg(perdidos_.join(QStringLiteral("\n    ")));
        }
    }
    if (d.instancias.isEmpty()) {
        if (error) *error = e.isEmpty() ? QStringLiteral("la placa no tiene nada que dibujar") : e;
        return false;
    }
    pila_->clear();
    lienzo_->olvida_terminales();
    pon_modo(EnPlaca);
    pon(d);
    for (const QString& a : avisos) dice(QStringLiteral("%1: %2").arg(QFileInfo(ruta).fileName(), a));
    // Una reconstruida no se ha exportado: se queda con cambios y sin ruta.
    // Una propia que se ha tenido que arreglar al abrirla, con cambios
    if (tiene_build(t)) {
        ruta_ = ruta;
        if (avisos.isEmpty()) pila_->setClean();
        else pila_->resetClean();
    } else {
        ruta_.clear();
        pila_->resetClean();
    }
    actualiza_titulo();
    lienzo_->ajusta_vista();
    return true;
}

bool VentanaBuild::abre_sistema(const QString& texto, const QString& ruta, QString* error)
{
    QString e;
    const QString carpeta = QFileInfo(ruta).absolutePath();
    const mcusim::build::Sistema x = lee_sistema(texto, carpeta, &e);
    if (!e.isEmpty()) {
        if (error) *error = e;
        return false;
    }
    ruta_ = ruta;
    perdidos_.clear();
    pila_->clear();
    lienzo_sis_->olvida_pines();
    lienzo_sis_->olvida_tarjetas();
    pon_modo(EnSistema);
    pon_sistema(x);
    for (const PlacaSis& p : x.placas) {
        const Tarjeta& t = lienzo_sis_->tarjeta(p);
        if (!t.error.isEmpty()) dice(QStringLiteral("%1: %2").arg(p.id, t.error), true);
        else if (t.generica) dice(QStringLiteral("%1: %2 no tiene dibujo; se ve con sus conectores").arg(p.id, t.nombre));
    }
    pila_->setClean();
    actualiza_titulo();
    lienzo_sis_->ajusta_vista();
    return true;
}

void VentanaBuild::abre_dialogo()
{
    if (!puede_cerrar()) return;
    const QString r = QFileDialog::getOpenFileName(this, QStringLiteral("Abrir una placa o un sistema"), cfg_.ultima_carpeta,
                                                   QStringLiteral("Placas y sistemas (*.xml)"));
    if (r.isEmpty()) return;
    cfg_.ultima_carpeta = QFileInfo(r).path();
    QString e;
    if (!abre(r, &e)) QMessageBox::warning(this, QStringLiteral("Abrir"), QStringLiteral("%1:\n%2").arg(r, e));
}

bool VentanaBuild::exporta_sistema(const QString& ruta, bool pregunta)
{
    mcusim::build::Sistema x = lienzo_sis_->sistema();
    if (x.placas.isEmpty()) {
        dice(QStringLiteral("el sistema está vacío"), true);
        return false;
    }
    const QString carpeta = QFileInfo(ruta).absolutePath();
    // Una placa sin ruta relativa posible (otra unidad de Windows): se copia
    // junto al sistema, con su dibujo
    for (PlacaSis& p : x.placas) {
        if (p.dentro || !QFileInfo(QDir(carpeta).relativeFilePath(p.ruta)).isAbsolute()) continue;
        // Si se encuentra por su nombre en las carpetas de búsqueda, va así
        if (!nombre_si_se_encuentra(p.ruta, carpeta, carpetas_globales()).isEmpty()) continue;
        if (pregunta &&
            QMessageBox::question(this, QStringLiteral("Guardar"),
                                  QStringLiteral("%1 está en otra unidad y el sistema no puede nombrarla con una ruta "
                                                 "relativa. ¿Se copia junto al sistema, con su dibujo?")
                                      .arg(p.ruta)) != QMessageBox::Yes)
            return false;
        const QString copia = QDir(carpeta).filePath(QFileInfo(p.ruta).fileName());
        QFile::copy(p.ruta, copia);
        const QString svg = QFileInfo(p.ruta).path() + QLatin1Char('/') + QFileInfo(p.ruta).completeBaseName() + QStringLiteral(".svg");
        if (QFileInfo::exists(svg)) QFile::copy(svg, QDir(carpeta).filePath(QFileInfo(svg).fileName()));
        p.ruta = copia;
        dice(QStringLiteral("%1: copiada junto al sistema").arg(QFileInfo(copia).fileName()));
    }
    // Validar: una copia, con las rutas absolutas, en una carpeta temporal
    if (!cfg_.mcu_sim.isEmpty()) {
        QTemporaryDir tmp;
        const QString r = tmp.path() + QStringLiteral("/sistema.xml");
        QFile f(r);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(texto_sistema(x, tmp.path(), true).toUtf8());
            f.close();
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const Validacion v = valida_fichero(cfg_.mcu_sim, r);
        QApplication::restoreOverrideCursor();
        if (!v.lanzado) {
            dice(QStringLiteral("no se pudo ejecutar %1: se guarda sin validar").arg(cfg_.mcu_sim), true);
        } else if (!v.valida) {
            dice(QStringLiteral("mcu-sim no lo valida:\n%1").arg(v.texto()), true);
            if (!pregunta) return false;
            QMessageBox m(QMessageBox::Warning, QStringLiteral("Guardar"),
                          QStringLiteral("mcu-sim no valida el sistema. ¿Se escribe igual?"),
                          QMessageBox::Yes | QMessageBox::No, this);
            m.setDetailedText(v.texto());
            m.setDefaultButton(QMessageBox::No);
            if (m.exec() != QMessageBox::Yes) return false;
        } else {
            dice(QStringLiteral("mcu-sim lo valida"));
        }
    }
    const QString texto = texto_sistema(x, carpeta);
    QFile f(ruta);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        dice(QStringLiteral("%1: %2").arg(ruta, f.errorString()), true);
        return false;
    }
    f.write(texto.toUtf8());
    f.close();
    // Lo escrito es el sistema de ahora: el texto que se editará después
    mcusim::build::Sistema y = lee_sistema(texto, carpeta);
    ruta_ = ruta;
    pila_->clear();
    pon_sistema(y);
    pila_->setClean();
    actualiza_titulo();
    dice(QStringLiteral("guardado: %1").arg(QDir::toNativeSeparators(ruta)));
    return true;
}

bool VentanaBuild::exporta_a(const QString& ruta, bool pregunta)
{
    if (modo_ == EnSistema) return exporta_sistema(ruta, pregunta);
    const Documento& d = lienzo_->documento();
    if (d.instancias.isEmpty()) {
        dice(QStringLiteral("la placa está vacía"), true);
        return false;
    }
    const Redes& r = lienzo_->redes();
    if (!r.errores.isEmpty()) {
        for (const QString& e : r.errores) dice(e, true);
        if (pregunta)
            QMessageBox::warning(this, QStringLiteral("Exportar"),
                                 QStringLiteral("La placa tiene errores y no se exporta:\n\n%1").arg(r.errores.join(QLatin1Char('\n'))));
        return false;
    }
    if (!cfg_.mcu_sim.isEmpty()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const Validacion v = valida(cfg_.mcu_sim, d, *cat_);
        QApplication::restoreOverrideCursor();
        if (!v.lanzado) {
            dice(QStringLiteral("no se pudo ejecutar %1: se exporta sin validar").arg(cfg_.mcu_sim), true);
        } else if (!v.valida) {
            dice(QStringLiteral("mcu-sim no la valida:\n%1").arg(v.texto()), true);
            if (!pregunta) return false;
            QMessageBox m(QMessageBox::Warning, QStringLiteral("Exportar"),
                          QStringLiteral("mcu-sim no valida la placa. ¿Se escribe igual?"),
                          QMessageBox::Yes | QMessageBox::No, this);
            m.setDetailedText(v.texto());
            m.setDefaultButton(QMessageBox::No);
            if (m.exec() != QMessageBox::Yes) return false;
        } else {
            dice(QStringLiteral("mcu-sim la valida"));
        }
    } else {
        dice(QStringLiteral("sin mcu-sim en los ajustes: se exporta sin validar"));
    }
    if (!perdidos_.isEmpty() && pregunta) {
        QMessageBox m(QMessageBox::Question, QStringLiteral("Exportar"),
                      QStringLiteral("%1 comentarios de la placa no están justo encima de un <mcu>, un "
                                     "<nodo>, un <componente> o el <build>, y se pierden. ¿Se exporta?")
                          .arg(perdidos_.size()),
                      QMessageBox::Yes | QMessageBox::No, this);
        m.setDetailedText(perdidos_.join(QLatin1Char('\n')));
        if (m.exec() != QMessageBox::Yes) return false;
    }
    const QString e = exporta(d, *cat_, ruta);
    if (!e.isEmpty()) {
        dice(e, true);
        if (pregunta) QMessageBox::warning(this, QStringLiteral("Exportar"), e);
        return false;
    }
    ruta_ = ruta;
    perdidos_.clear();
    pila_->setClean();
    actualiza_titulo();
    dice(QStringLiteral("exportada: %1 y su .svg").arg(QDir::toNativeSeparators(ruta)));
    return true;
}

void VentanaBuild::exporta_dialogo(bool como)
{
    QString r = ruta_;
    if (como || r.isEmpty()) {
        const QString nombre = modo_ == EnPlaca ? lienzo_->documento().nombre : lienzo_sis_->sistema().nombre;
        const QString propuesta = QDir(cfg_.ultima_carpeta).filePath(nombre + QStringLiteral(".xml"));
        r = QFileDialog::getSaveFileName(this, modo_ == EnPlaca ? QStringLiteral("Exportar la placa")
                                                              : QStringLiteral("Guardar el sistema"),
                                         propuesta, QStringLiteral("XML (*.xml)"));
        if (r.isEmpty()) return;
        if (!r.endsWith(QLatin1String(".xml"))) r += QStringLiteral(".xml");
        cfg_.ultima_carpeta = QFileInfo(r).path();
    }
    exporta_a(r, true);
}

void VentanaBuild::valida_ahora()
{
    if (cfg_.mcu_sim.isEmpty()) {
        dice(QStringLiteral("para validar hace falta mcu-sim: dilo en Archivo → Ajustes"), true);
        return;
    }
    Validacion v;
    if (modo_ == EnSistema) {
        QTemporaryDir tmp;
        const QString r = tmp.path() + QStringLiteral("/sistema.xml");
        QFile f(r);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(texto_sistema(lienzo_sis_->sistema(), tmp.path(), true).toUtf8());
            f.close();
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        v = valida_fichero(cfg_.mcu_sim, r);
        QApplication::restoreOverrideCursor();
        if (!v.lanzado) dice(QStringLiteral("no se pudo ejecutar %1").arg(cfg_.mcu_sim), true);
        else dice(QStringLiteral("%1\n%2").arg(v.valida ? QStringLiteral("✓ mcu-sim lo valida") : QStringLiteral("✗ mcu-sim no lo valida"),
                                               v.texto()), !v.valida);
        return;
    }
    const Redes& r = lienzo_->redes();
    for (const QString& e : r.errores) dice(e, true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    v = valida(cfg_.mcu_sim, lienzo_->documento(), *cat_);
    QApplication::restoreOverrideCursor();
    if (!v.lanzado) dice(QStringLiteral("no se pudo ejecutar %1").arg(cfg_.mcu_sim), true);
    else dice(QStringLiteral("%1\n%2").arg(v.valida ? QStringLiteral("✓ mcu-sim la valida") : QStringLiteral("✗ mcu-sim no la valida"),
                                           v.texto()), !v.valida);
}

void VentanaBuild::pon_carpetas(const QStringList& l)
{
    cfg_.carpetas = l;
    cfg_.carpetas_dadas = true;
    cfg_.guarda();
    pon_carpetas_globales(cfg_.carpetas_absolutas());
    dice(l.isEmpty() ? QStringLiteral("sin carpetas de búsqueda")
                     : QStringLiteral("carpetas de búsqueda: %1").arg(l.join(QStringLiteral(", "))));
}

bool VentanaBuild::edita_carpetas()
{
    DialogoCarpetas d(cfg_.carpetas_absolutas(), false, this);
    d.setObjectName(QStringLiteral("dialogo_carpetas"));
    if (d.exec() != QDialog::Accepted) return false;
    pon_carpetas(d.lista());
    return true;
}

bool VentanaBuild::abre_del_catalogo()
{
    if (!puede_cerrar()) return false;
    DialogoCarpetas d(cfg_.carpetas_absolutas(), true, this);
    d.setObjectName(QStringLiteral("dialogo_catalogo"));
    if (d.exec() != QDialog::Accepted) return false;
    if (d.lista() != cfg_.carpetas_absolutas()) pon_carpetas(d.lista());
    const EntradaCatalogo* x = d.elegida();
    if (!x) return false;
    QString e;
    if (!abre(x->ruta, &e)) {
        QMessageBox::warning(this, QStringLiteral("Abrir"), QStringLiteral("%1:\n%2").arg(x->ruta, e));
        return false;
    }
    return true;
}

void VentanaBuild::ajustes()
{
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("Ajustes"));
    auto* f = new QFormLayout(&d);
    auto* e = new QLineEdit(cfg_.mcu_sim, &d);
    auto* b = new QPushButton(QStringLiteral("…"), &d);
    auto* h = new QHBoxLayout;
    h->addWidget(e);
    h->addWidget(b);
    f->addRow(QStringLiteral("mcu-sim"), h);
    f->addRow(new QLabel(QStringLiteral("<small>El ejecutable de mcu-sim: con él se valida cada placa antes de "
                                        "exportarla (mcu-sim --valida)</small>"), &d));
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
    f->addRow(bb);
    connect(b, &QPushButton::clicked, &d, [&] {
        const QString r = QFileDialog::getOpenFileName(&d, QStringLiteral("mcu-sim"), e->text());
        if (!r.isEmpty()) e->setText(r);
    });
    connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    d.resize(520, 120);
    if (d.exec() != QDialog::Accepted) return;
    cfg_.mcu_sim = e->text().trimmed();
    cfg_.guarda();
}

} // namespace mcusim::build
