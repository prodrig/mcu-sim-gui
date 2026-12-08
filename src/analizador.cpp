#include "analizador.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStringListModel>
#include <QVBoxLayout>
#include <cmath>

namespace mcusim {

Analizador::Analizador(QWidget* padre) : QWidget(padre)
{
    setObjectName(QStringLiteral("analizador"));
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(4, 4, 4, 4);
    v->setSpacing(4);

    auto* arriba = new QHBoxLayout;
    entrada_ = new QLineEdit(this);
    entrada_->setObjectName(QStringLiteral("sonda"));
    entrada_->setPlaceholderText(tr("PA5, N/u0.PA5, LD1.encendido, clr:analogica:0.01..."));
    entrada_->setToolTip(tr("Una sonda, como la --sonda de mcu-sim: un nodo o PIEZA.OBSERVABLE, y "
                            "si se quiere :digital o :analogica, y el umbral de una digital o la "
                            "banda muerta de una analogica"));
    modelo_completa_ = new QStringListModel(this);
    auto* comp = new QCompleter(modelo_completa_, this);
    comp->setCaseSensitivity(Qt::CaseInsensitive);
    comp->setFilterMode(Qt::MatchContains);
    entrada_->setCompleter(comp);
    auto* anadir = new QPushButton(tr("Añadir"), this);
    auto* quitar = new QPushButton(tr("Quitar"), this);
    quitar->setToolTip(tr("Quita la sonda elegida en el visor (un clic en su nombre)"));
    modo_ = new QComboBox(this);
    modo_->addItem(tr("Con huecos"));
    modo_->addItem(tr("Completa"));
    modo_->setToolTip(tr("Si la ventana no da abasto: con huecos, el modelo tira lo que no cabe y "
                         "lo dice; completa, la simulacion espera a la ventana"));
    capturar_ = new QPushButton(tr("Capturar"), this);
    capturar_->setObjectName(QStringLiteral("capturar"));
    capturar_->setToolTip(tr("Pide estas sondas al modelo. Antes de arrancar se piden solas"));
    capturar_->setEnabled(false);
    arriba->addWidget(entrada_, 3);
    arriba->addWidget(anadir);
    arriba->addWidget(quitar);
    arriba->addWidget(modo_);
    arriba->addWidget(capturar_);
    v->addLayout(arriba);

    auto* medio = new QHBoxLayout;
    lista_ = new QLabel(this);
    lista_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lista_->setWordWrap(true);
    auto* ajustar = new QPushButton(tr("Ajustar"), this);
    ajustar->setToolTip(tr("Todo lo capturado. La rueda acerca y aleja; arrastrar desplaza"));
    seguir_ = new QCheckBox(tr("Seguir"), this);
    seguir_->setChecked(true);
    auto* exportar = new QPushButton(tr("Exportar VCD..."), this);
    medio->addWidget(lista_, 1);
    medio->addWidget(ajustar);
    medio->addWidget(seguir_);
    medio->addWidget(exportar);
    v->addLayout(medio);

    visor_ = new VisorOndas(this);
    visor_->pon_historia(&h_);
    v->addWidget(visor_, 1);
    medidas_ = new QLabel(this);
    medidas_->setObjectName(QStringLiteral("medidas"));
    medidas_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(medidas_);

    connect(anadir, &QPushButton::clicked, this, [this] {
        if (anade(entrada_->text())) entrada_->clear();
    });
    connect(entrada_, &QLineEdit::returnPressed, this, [this] {
        if (anade(entrada_->text())) entrada_->clear();
    });
    connect(quitar, &QPushButton::clicked, this, [this] { quita(visor_->elegida()); });
    connect(modo_, &QComboBox::currentIndexChanged, this,
            [this] { emit cambian_sondas(sondas_, completa()); });
    connect(capturar_, &QPushButton::clicked, this,
            [this] { emit pide_captura(sondas_, completa()); });
    connect(ajustar, &QPushButton::clicked, this, [this] {
        seguir_->setChecked(false);
        visor_->ajusta();
    });
    connect(seguir_, &QCheckBox::toggled, visor_, &VisorOndas::pon_seguir);
    connect(visor_, &VisorOndas::vista_cambiada, this, [this] {
        if (seguir_->isChecked() != visor_->seguir()) {
            const QSignalBlocker b(seguir_);
            seguir_->setChecked(visor_->seguir());
        }
        pon_medidas();
    });
    connect(visor_, &VisorOndas::cursores, this, &Analizador::pon_medidas);
    connect(visor_, &VisorOndas::cambia_eleccion, this, &Analizador::pon_medidas);
    connect(exportar, &QPushButton::clicked, this, &Analizador::exporta_con_dialogo);
    pinta_lista();
    pon_medidas();
}

bool Analizador::completa() const { return modo_->currentIndex() == 1; }
void Analizador::pon_completa(bool si)
{
    const QSignalBlocker b(modo_);
    modo_->setCurrentIndex(si ? 1 : 0);
}

void Analizador::pon_sondas(const QStringList& s)
{
    sondas_.clear();
    for (const QString& x : s)
        if (!x.trimmed().isEmpty() && !sondas_.contains(x.trimmed())) sondas_ << x.trimmed();
    pinta_lista();
}

bool Analizador::anade(const QString& sonda)
{
    const QString s = sonda.trimmed();
    if (s.isEmpty() || sondas_.contains(s)) return false;
    sondas_ << s;
    pinta_lista();
    emit cambian_sondas(sondas_, completa());
    return true;
}

void Analizador::quita(int k)
{
    // La elegida es de lo capturado; se quita por su texto
    QString t;
    if (k >= 0 && k < h_.n_sondas()) t = h_.texto(k);
    else if (k >= 0 && k < sondas_.size()) t = sondas_[k];
    if (t.isEmpty() || !sondas_.removeOne(t)) return;
    pinta_lista();
    emit cambian_sondas(sondas_, completa());
}

bool Analizador::quita(const QString& sonda)
{
    if (!sondas_.removeOne(sonda.trimmed())) return false;
    pinta_lista();
    emit cambian_sondas(sondas_, completa());
    return true;
}

void Analizador::pon_candidatos(const QStringList& c)
{
    candidatos_ = c;
    modelo_completa_->setStringList(c);
}

void Analizador::pon_modelo(bool si) { capturar_->setEnabled(si); }

void Analizador::pinta_lista()
{
    lista_->setText(sondas_.isEmpty()
                        ? tr("Sin sondas: escribe una arriba -un nodo o PIEZA.OBSERVABLE- y pulsa Añadir")
                        : tr("Sondas: %1").arg(sondas_.join(QStringLiteral(", "))));
}

void Analizador::empieza(quint32 id)
{
    h_.empieza(id, sondas_);
    visor_->pon_historia(&h_);
    visor_->pon_cursores(-1, -1);
    visor_->pon_vista(0, 1e9);
    visor_->pon_seguir(seguir_->isChecked());
    pon_medidas();
}

void Analizador::llegan(quint32 captura, quint64 t_desde, quint64 t_hasta, quint64 hueco_desde,
                        quint64 hueco_hasta, const std::vector<proto::Cambio>& regs)
{
    h_.anade(captura, t_desde, t_hasta, hueco_desde, hueco_hasta, regs);
    visor_->actualiza();
}

QString Analizador::medidas() const { return medidas_->text(); }

void Analizador::pon_medidas()
{
    QStringList l;
    const double a = visor_->cursor_a(), b = visor_->cursor_b();
    if (a >= 0) l << tr("A %1").arg(VisorOndas::tiempo(a));
    if (b >= 0) l << tr("B %1").arg(VisorOndas::tiempo(b));
    if (a >= 0 && b >= 0 && a != b) {
        const double d = std::fabs(b - a);
        l << tr("Δt %1 (1/Δt %2)").arg(VisorOndas::tiempo(d)).arg(QString::number(1e12 / d, 'g', 6) +
                                                                   QStringLiteral(" Hz"));
    }
    const int k = visor_->elegida();
    if (k >= 0 && k < h_.n_sondas() && !h_.analogica(k)) {
        double t0 = visor_->t0(), t1 = visor_->t1();
        QString donde = tr("en lo que se ve");
        if (a >= 0 && b >= 0 && a != b) {
            t0 = std::min(a, b);
            t1 = std::max(a, b);
            donde = tr("entre A y B");
        }
        const HistoriaOndas::Medidas m = h_.mide(k, t0, t1);
        QString t = tr("%1, %2: %3 subidas, %4 bajadas").arg(h_.nombre(k), donde).arg(m.subidas).arg(m.bajadas);
        if (m.periodo_ps > 0)
            t += tr("; periodo %1, %2 Hz").arg(VisorOndas::tiempo(m.periodo_ps))
                     .arg(QString::number(m.frecuencia_hz, 'g', 6));
        if (m.ciclo >= 0) t += tr(", ciclo %1 %").arg(QString::number(m.ciclo * 100, 'f', 1));
        if (m.pulso_max_ps > 0)
            t += tr("; pulsos a 1 de %1 a %2").arg(VisorOndas::tiempo(m.pulso_min_ps),
                                                    VisorOndas::tiempo(m.pulso_max_ps));
        if (h_.en_hueco(t0, t1)) t += tr(" (hay un hueco: falta algo)");
        l << t;
    } else if (k >= 0 && k < h_.n_sondas()) {
        const double t = a >= 0 ? a : visor_->t1();
        const HistoriaOndas::Valor v = h_.valor(k, t);
        if (v.hay) l << tr("%1 en %2: %3").arg(h_.nombre(k), VisorOndas::tiempo(t),
                                               v.z() ? QStringLiteral("Z") : QString::number(v.v, 'g', 6));
    }
    if (h_.olvidados()) l << tr("(lo mas viejo, olvidado: %1 registros)").arg(h_.olvidados());
    medidas_->setText(l.isEmpty() ? tr("Un clic en las ondas pone el cursor A; Mayúsculas+clic, el B")
                                  : l.join(QStringLiteral("   ·   ")));
}

void Analizador::exporta_con_dialogo()
{
    const QString r = QFileDialog::getSaveFileName(this, tr("Exportar las ondas"), QStringLiteral("ondas.vcd"),
                                                   tr("Ondas VCD (*.vcd)"));
    if (r.isEmpty()) return;
    QString e;
    if (!h_.exporta_vcd(r, &e)) QMessageBox::warning(this, tr("Exportar"), tr("No se pudo: %1").arg(e));
}

} // namespace mcusim
