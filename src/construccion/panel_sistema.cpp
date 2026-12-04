#include "panel_sistema.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QVBoxLayout>

#include "lienzo_sistema.h"

namespace mcusim::build {

PanelSistema::PanelSistema(LienzoSistema* l, QWidget* padre) : QWidget(padre), l_(l)
{
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(4, 4, 4, 4);
    titulo_ = new QLabel(this);
    titulo_->setWordWrap(true);
    v->addWidget(titulo_);
    auto* sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    cuerpo_ = new QWidget(sc);
    form_ = new QFormLayout(cuerpo_);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    sc->setWidget(cuerpo_);
    v->addWidget(sc, 1);
    connect(l_, &LienzoSistema::seleccion_cambiada, this, &PanelSistema::actualiza);
    actualiza();
}

void PanelSistema::limpia()
{
    for (QWidget* w : cuerpo_->findChildren<QWidget*>()) w->blockSignals(true);
    while (form_->rowCount()) form_->removeRow(0);
}

void PanelSistema::actualiza()
{
    limpia();
    const QStringList ps = l_->placas_elegidas();
    const QString ln = l_->linea_elegida();
    if (ps.size() == 1) placa(ps.front());
    else if (!ln.isEmpty()) linea(ln);
    else if (ps.size() > 1) titulo_->setText(QStringLiteral("<b>%1 placas</b>").arg(ps.size()));
    else sistema();
    if (!l_->pines_elegidos().isEmpty())
        form_->addRow(new QLabel(QStringLiteral("<i>Elegidos (Ctrl+U o Ctrl+T para unir con hilos, Ctrl+K para "
                                                "acoplar sus conectores):</i><br>%1")
                                     .arg(l_->pines_elegidos().join(QStringLiteral(" → ")).toHtmlEscaped()),
                                 cuerpo_));
}

void PanelSistema::placa(const QString& id)
{
    const Sistema& s = l_->sistema();
    const PlacaSis* pp = s.placa(id);
    if (!pp) return;
    const PlacaSis p = *pp;
    const Tarjeta& t = l_->tarjeta(p);
    titulo_->setText(QStringLiteral("<b>%1</b> — %2").arg(id.toHtmlEscaped(), t.nombre.toHtmlEscaped()));
    auto cambia = [this, id](const QString& que, auto f) {
        Sistema n = l_->sistema();
        PlacaSis* x = n.placa(id);
        if (!x) return;
        f(n, *x);
        if (n != l_->sistema()) l_->cambia(n, que);
    };
    auto* eid = new QLineEdit(id, cuerpo_);
    form_->addRow(QStringLiteral("Id"), eid);
    connect(eid, &QLineEdit::editingFinished, this, [this, eid, id] {
        const QString nuevo = eid->text().trimmed();
        if (nuevo == id) return;
        Sistema n = l_->sistema();
        const QString m = motivo_id_placa(n, nuevo);
        if (!m.isEmpty()) {
            eid->setStyleSheet(QStringLiteral("color: #c00"));
            eid->setToolTip(m);
            emit l_->mensaje(QStringLiteral("%1: %2").arg(nuevo, m));
            return;
        }
        n.renombra(id, nuevo);
        l_->cambia(n, QStringLiteral("renombrar %1").arg(nuevo));
        l_->elige_placa(nuevo);
    });
    auto* f = new QLabel(p.dentro ? QStringLiteral("<i>escrita dentro del sistema</i>")
                                  : QStringLiteral("<small>%1</small>").arg(p.ruta.toHtmlEscaped()), cuerpo_);
    f->setWordWrap(true);
    form_->addRow(QStringLiteral("Fichero"), f);
    if (t.generica)
        form_->addRow(new QLabel(QStringLiteral("<small>Sin dibujo: se ve con sus conectores</small>"), cuerpo_));
    auto* giro = new QComboBox(cuerpo_);
    giro->addItem(QStringLiteral("El de la placa (%1°)").arg(t.giro), -1);
    for (int g : {0, 90, 180, 270}) giro->addItem(QStringLiteral("%1°").arg(g), g);
    giro->setCurrentIndex(p.giro ? 1 + *p.giro / 90 : 0);
    form_->addRow(QStringLiteral("Giro"), giro);
    connect(giro, &QComboBox::activated, this, [cambia, giro, this](int) {
        const int g = giro->currentData().toInt();
        cambia(QStringLiteral("girar"), [g, this](Sistema&, PlacaSis& x) {
            const QPointF c = caja_placa(x, l_->tarjeta(x)).center();
            if (g < 0) x.giro.reset();
            else x.giro = g;
            const QPointF c2 = caja_placa(x, l_->tarjeta(x)).center();
            x.pos += c - c2;
            x.con_sitio = true;
        });
    });
    auto* esc = new QDoubleSpinBox(cuerpo_);
    esc->setRange(0.25, 4);
    esc->setSingleStep(0.25);
    esc->setValue(p.escala.value_or(1.0));
    form_->addRow(QStringLiteral("Escala"), esc);
    connect(esc, &QDoubleSpinBox::editingFinished, this, [cambia, esc] {
        const double v = esc->value();
        cambia(QStringLiteral("escalar"), [v](Sistema&, PlacaSis& x) {
            if (v == 1.0 && !x.escala) return;
            x.escala = v;
        });
    });
    for (const QString& u : t.mcus) {
        const QString ref = id + QLatin1Char('/') + u;
        const McuSis* m = s.mcu(ref);
        auto* fw = new QLineEdit(m ? m->atributo(QStringLiteral("firmware")) : QString(), cuerpo_);
        fw->setPlaceholderText(QStringLiteral("el de la placa, o ninguno"));
        fw->setToolTip(QStringLiteral("<mcu ref=\"%1\" firmware=...>: el firmware de este chip en el montaje").arg(ref));
        form_->addRow(QStringLiteral("Firmware de %1").arg(u), fw);
        connect(fw, &QLineEdit::editingFinished, this, [this, fw, ref] {
            Sistema n = l_->sistema();
            McuSis* x = n.mcu(ref);
            const QString v = fw->text().trimmed();
            if (!x) {
                if (v.isEmpty()) return;
                n.mcus.push_back({ref, {}});
                x = &n.mcus.back();
            }
            x->pon(QStringLiteral("firmware"), v);
            if (x->atributos.isEmpty())
                for (int k = 0; k < n.mcus.size(); ++k)
                    if (n.mcus[k].ref == ref) n.mcus.removeAt(k);
            if (n != l_->sistema()) l_->cambia(n, QStringLiteral("firmware"));
        });
    }
}

void PanelSistema::linea(const QString& ln)
{
    const Sistema& s = l_->sistema();
    const bool acople = ln.startsWith(QLatin1String("acople "));
    titulo_->setText(QStringLiteral("<b>%1</b><br>%2").arg(acople ? QStringLiteral("Acople") : QStringLiteral("Hilo"),
                                                          ln.mid(ln.indexOf(QLatin1Char(' ')) + 1).toHtmlEscaped()));
    if (acople)
        for (int k = 0; k < s.acoples.size(); ++k)
            if (s.acoples[k].linea() == ln && s.acoples[k].conectores.size() == 2) {
                auto* esp = new QCheckBox(QStringLiteral("En espejo: cara a cara"), cuerpo_);
                esp->setChecked(s.acoples[k].espejo);
                esp->setToolTip(QStringLiteral("espejo=\"si\": el pin k de uno va con el que le cae enfrente en el otro"));
                form_->addRow(QString(), esp);
                connect(esp, &QCheckBox::toggled, this, [this, k](bool v) {
                    Sistema n = l_->sistema();
                    n.acoples[k].espejo = v;
                    l_->cambia(n, QStringLiteral("espejo"));
                });
                // El giro: una placa vista desde abajo. Es de las DOS PLACAS,
                // no de un acople: cambia todos los que hay entre ellas
                const auto pq = placas_del_acople(s.acoples[k]);
                if (!pq.first.isEmpty()) {
                    auto* gi = new QCheckBox(QStringLiteral("Girado 180°: %1 o %2 se ve desde abajo")
                                                 .arg(pq.first, pq.second), cuerpo_);
                    gi->setObjectName(QStringLiteral("giro"));
                    gi->setChecked(s.acoples[k].giro);
                    gi->setToolTip(QStringLiteral("giro=\"180\": la unión entre pines va girada 180 grados. "
                                                  "Cambia todos los acoples entre %1 y %2, que van con el mismo giro")
                                       .arg(pq.first, pq.second));
                    form_->addRow(QString(), gi);
                    connect(gi, &QCheckBox::toggled, this, [this, pq](bool v) {
                        Sistema n = l_->sistema();
                        for (AcopleSis& x : n.acoples)
                            if (placas_del_acople(x) == pq) x.giro = v;
                        // Una pila entre las dos no gira: entonces no se puede
                        const QString e = giro_incoherente(n);
                        if (!e.isEmpty()) {
                            emit l_->mensaje(QStringLiteral("no se gira: %1").arg(e));
                            return;
                        }
                        l_->cambia(n, QStringLiteral("giro"));
                    });
                }
                const QString inco = giro_incoherente(s);
                if (!inco.isEmpty()) {
                    auto* av = new QLabel(QStringLiteral("<font color=\"#b00\">%1</font>").arg(inco.toHtmlEscaped()),
                                          cuerpo_);
                    av->setObjectName(QStringLiteral("giro_incoherente"));
                    av->setWordWrap(true);
                    form_->addRow(QString(), av);
                }
                // Dos de distinto tamaño: dónde cae el 1 del pequeño
                const GeomCon* g0 = l_->forma(s.acoples[k].conectores[0]);
                const GeomCon* g1 = l_->forma(s.acoples[k].conectores[1]);
                if (!s.acoples[k].primer_pin.isEmpty() || (g0 && g1 && g0->n() != g1->n())) {
                    auto* pp = new QLineEdit(s.acoples[k].primer_pin, cuerpo_);
                    pp->setObjectName(QStringLiteral("primer_pin"));
                    pp->setToolTip(QStringLiteral("primer_pin: el pin del conector grande (número o nombre) "
                                                  "donde cae el 1 del pequeño"));
                    form_->addRow(QStringLiteral("Primer pin"), pp);
                    QString grande;
                    QStringList toca;
                    const QString e = l_->ocupados(s.acoples[k], grande, toca);
                    auto* info = new QLabel(e.isEmpty() ? (grande.isEmpty() ? QString()
                                                           : QStringLiteral("En %1, del %2 al %3")
                                                                 .arg(grande, toca.value(0), toca.value(toca.size() - 1)))
                                                        : QStringLiteral("<font color=\"#b00\">%1</font>").arg(e.toHtmlEscaped()),
                                            cuerpo_);
                    info->setWordWrap(true);
                    form_->addRow(QString(), info);
                    connect(pp, &QLineEdit::editingFinished, this, [this, k, pp] {
                        Sistema n = l_->sistema();
                        if (k >= n.acoples.size() || n.acoples[k].primer_pin == pp->text().trimmed()) return;
                        n.acoples[k].primer_pin = pp->text().trimmed();
                        l_->cambia(n, QStringLiteral("primer pin"));
                    });
                }
            }
    auto* vis = new QCheckBox(QStringLiteral("Se ve"), cuerpo_);
    vis->setChecked(!s.ocultas.contains(ln));
    vis->setToolTip(QStringLiteral("Una línea oculta une igual: es lo que va en el <build> del sistema"));
    form_->addRow(QString(), vis);
    connect(vis, &QCheckBox::toggled, this, [this, ln](bool v) {
        Sistema n = l_->sistema();
        if (v) n.ocultas.remove(ln);
        else n.ocultas.insert(ln);
        l_->cambia(n, v ? QStringLiteral("mostrar") : QStringLiteral("ocultar"));
    });
    auto* tr = new QComboBox(cuerpo_);
    tr->addItems({QStringLiteral("Curva"), QStringLiteral("Tramos")});
    tr->setCurrentIndex(s.ruta(ln) ? 1 : 0);
    form_->addRow(QStringLiteral("Trazado"), tr);
    connect(tr, &QComboBox::activated, this, [this, tr, ln](int) {
        if ((tr->currentIndex() == 1) != (l_->sistema().ruta(ln) != nullptr)) l_->alterna_trazado();
    });
}

void PanelSistema::sistema()
{
    const Sistema& s = l_->sistema();
    titulo_->setText(QStringLiteral("<b>El sistema</b>"));
    auto* nm = new QLineEdit(s.nombre, cuerpo_);
    form_->addRow(QStringLiteral("Nombre"), nm);
    connect(nm, &QLineEdit::editingFinished, this, [this, nm] {
        Sistema n = l_->sistema();
        n.nombre = nm->text().trimmed();
        if (!n.nombre.isEmpty() && n != l_->sistema()) l_->cambia(n, QStringLiteral("nombre"));
    });
    if (s.lienzo) {
        auto* lz = new QCheckBox(QStringLiteral("Lienzo fijo (lienzo=)"), cuerpo_);
        lz->setChecked(true);
        lz->setToolTip(QStringLiteral("Sin marcar, el lienzo es el que haga falta para que quepa todo"));
        form_->addRow(QString(), lz);
        connect(lz, &QCheckBox::toggled, this, [this](bool v) {
            if (v) return;
            Sistema n = l_->sistema();
            n.lienzo.reset();
            l_->cambia(n, QStringLiteral("lienzo automático"));
        });
    }
    form_->addRow(QStringLiteral("Placas"), new QLabel(QString::number(s.placas.size()), cuerpo_));
    form_->addRow(QStringLiteral("Acoples"), new QLabel(QString::number(s.acoples.size()), cuerpo_));
    form_->addRow(QStringLiteral("Hilos"), new QLabel(QString::number(s.hilos.size()), cuerpo_));
    if (!s.carpeta.isEmpty())
        form_->addRow(QStringLiteral("Carpeta"), new QLabel(QStringLiteral("<small>%1</small>").arg(s.carpeta.toHtmlEscaped()), cuerpo_));
    auto* ayuda = new QLabel(QStringLiteral(
        "<small>Arrastra placas desde la pestaña Tarjetas. Ctrl+clic en los pines de sus conectores para "
        "elegirlos; Ctrl+U (curva) o Ctrl+T (tramos) los une con hilos, en estrella desde el primero; "
        "Ctrl+K acopla los conectores enteros (un pin de cada uno). R gira, Supr borra, las flechas "
        "mueven. Lo que el sistema ya tenía y no se cambia -comentarios, &lt;memoria&gt;, &lt;jumper&gt;, "
        "placas escritas dentro- se queda tal cual.</small>"), cuerpo_);
    ayuda->setWordWrap(true);
    form_->addRow(ayuda);
}

} // namespace mcusim::build
