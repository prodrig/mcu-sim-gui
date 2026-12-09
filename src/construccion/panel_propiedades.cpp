#include "panel_propiedades.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QXmlStreamReader>

#include <functional>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include "catalogo.h"
#include "exporta_placa.h"
#include "ficha.h"
#include "lienzo.h"

namespace mcusim::build {

PanelPropiedades::PanelPropiedades(Lienzo* l, QWidget* padre) : QWidget(padre), l_(l)
{
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(4, 4, 4, 4);
    titulo_ = new QLabel(this);
    titulo_->setWordWrap(true);
    titulo_->setTextFormat(Qt::RichText);
    v->addWidget(titulo_);
    auto* sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    cuerpo_ = new QWidget(sc);
    form_ = new QFormLayout(cuerpo_);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    sc->setWidget(cuerpo_);
    v->addWidget(sc, 1);
    connect(l_, &Lienzo::seleccion_cambiada, this, &PanelPropiedades::actualiza);
    actualiza();
}

void PanelPropiedades::limpia()
{
    // Que lo que se va no mande nada al irse (un editingFinished al perder el foco)
    for (QWidget* w : cuerpo_->findChildren<QWidget*>()) w->blockSignals(true);
    while (form_->rowCount()) form_->removeRow(0);
}

void PanelPropiedades::actualiza()
{
    limpia();
    const QStringList ids = l_->instancias_elegidas();
    const int k = l_->conexion_elegida();
    if (ids.size() == 1) instancia(ids.front());
    else if (k >= 0) conexion(k);
    else if (ids.size() > 1) titulo_->setText(QStringLiteral("<b>%1 piezas</b>").arg(ids.size()));
    else placa();
    const QStringList& ts = l_->terminales_elegidos();
    if (!ts.isEmpty())
        form_->addRow(new QLabel(QStringLiteral("<i>Para unir (Ctrl+U o Ctrl+T):</i><br>%1")
                                     .arg(ts.join(QStringLiteral(" → ")).toHtmlEscaped()), cuerpo_));
}

void PanelPropiedades::instancia(const QString& id)
{
    const Documento& d = l_->documento();
    const Instancia* ip = d.instancia(id);
    if (!ip) return;
    const Instancia i = *ip;
    const Catalogo* c = l_->catalogo();
    titulo_->setText(QStringLiteral("<b>%1</b> — %2%3").arg(i.id.toHtmlEscaped(), i.tipo.toHtmlEscaped(),
                     i.perfil.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(i.perfil.toHtmlEscaped())));
    // Cambia la instancia con `f` y lo manda
    auto cambia = [this, id](const QString& que, auto f) {
        Documento n = l_->documento();
        Instancia* x = n.instancia(id);
        if (!x) return;
        f(*x);
        if (n != l_->documento()) l_->cambia(n, que);
    };

    auto* eid = new QLineEdit(i.id, cuerpo_);
    form_->addRow(QStringLiteral("Id"), eid);
    connect(eid, &QLineEdit::editingFinished, this, [this, eid, id] {
        const QString nuevo = eid->text().trimmed();
        if (nuevo == id) return;
        Documento n = l_->documento();
        const QString m = motivo_id_invalido(n, nuevo);
        if (!m.isEmpty()) {
            eid->setToolTip(m);
            eid->setStyleSheet(QStringLiteral("color: #c00"));
            emit l_->mensaje(QStringLiteral("%1: %2").arg(nuevo, m));
            return;
        }
        n.renombra(id, nuevo);
        l_->cambia(n, QStringLiteral("renombrar %1").arg(nuevo));
        l_->elige_instancia(nuevo);
    });

    auto* giro = new QComboBox(cuerpo_);
    for (int g : {0, 90, 180, 270}) giro->addItem(QStringLiteral("%1°").arg(g), g);
    giro->setCurrentIndex(i.giro / 90);
    form_->addRow(QStringLiteral("Giro"), giro);
    connect(giro, &QComboBox::activated, this, [cambia, giro](int) {
        cambia(QStringLiteral("girar"), [g = giro->currentData().toInt()](Instancia& x) { x.giro = g; });
    });

    auto* esc = new QDoubleSpinBox(cuerpo_);
    esc->setRange(0.25, 4.0);
    esc->setSingleStep(0.25);
    esc->setDecimals(2);
    esc->setValue(i.escala);
    form_->addRow(QStringLiteral("Escala"), esc);
    connect(esc, &QDoubleSpinBox::editingFinished, this, [cambia, esc] {
        cambia(QStringLiteral("escalar"), [v = esc->value()](Instancia& x) { x.escala = v; });
    });

    if (i.clase == Instancia::Mcu) {
        auto* det = new QCheckBox(QStringLiteral("Dibujo detallado, con el nombre de cada patilla"), cuerpo_);
        det->setChecked(i.detalle);
        form_->addRow(QString(), det);
        connect(det, &QCheckBox::toggled, this, [cambia](bool s) {
            cambia(QStringLiteral("dibujo del MCU"), [s](Instancia& x) { x.detalle = s; });
        });
        if (const FichaMcu* m = c->mcu(i.tipo))
            form_->addRow(new QLabel(QStringLiteral("<small>%1, %2 patillas</small>")
                                         .arg(m->encapsulado.toHtmlEscaped()).arg(m->patillas.size()), cuerpo_));
        return;
    }
    const FichaPieza* f = c->pieza(i.tipo);
    if (!f) return;
    if (!f->resumen.isEmpty()) {
        auto* r = new QLabel(QStringLiteral("<small>%1</small>").arg(f->resumen.toHtmlEscaped()), cuerpo_);
        r->setWordWrap(true);
        form_->addRow(r);
    }
    if (!f->series.isEmpty()) {
        auto* n = new QSpinBox(cuerpo_);
        n->setRange(1, 64);
        n->setValue(i.n_serie);
        QStringList ps;
        for (const Serie& s : f->series) ps << s.prefijo + QStringLiteral("…");
        n->setToolTip(QStringLiteral("Cuántos terminales de %1 se dibujan").arg(ps.join(QStringLiteral(", "))));
        form_->addRow(QStringLiteral("Terminales %1").arg(ps.join(QStringLiteral(", "))), n);
        connect(n, &QSpinBox::editingFinished, this, [cambia, n] {
            cambia(QStringLiteral("terminales"), [v = n->value()](Instancia& x) { x.n_serie = v; });
        });
    }
    for (const Atributo& a : f->atributos) {
        auto* e = new QLineEdit(i.atributos.value(a.nombre), cuerpo_);
        e->setPlaceholderText(a.omision);
        e->setToolTip(a.texto);
        form_->addRow(a.nombre, e);
        connect(e, &QLineEdit::editingFinished, this, [cambia, e, n = a.nombre] {
            cambia(QStringLiteral("%1=").arg(n), [n, v = e->text().trimmed()](Instancia& x) {
                if (v.isEmpty()) x.atributos.remove(n);
                else x.atributos.insert(n, v);
            });
        });
    }
    // Sus referencias: por cada una, las piezas de su tipo
    for (const RefFicha& rf : f->referencias) {
        if (rf.serie) continue;          // e0, e1... de una Transmision: son su cadena=
        for (const QString& nombre : rf.nombres) {
            auto* cb = new QComboBox(cuerpo_);
            cb->addItem(QStringLiteral("—"), QString());
            for (const Instancia& o : d.instancias)
                if (o.id != i.id && (rf.tipo.isEmpty() || o.tipo == rf.tipo)) cb->addItem(o.id, o.id);
            const QString actual = i.ref(nombre);
            if (!actual.isEmpty() && cb->findData(actual) < 0) cb->addItem(actual + QStringLiteral(" (no está)"), actual);
            cb->setCurrentIndex(std::max(0, cb->findData(actual)));
            cb->setToolTip(rf.texto);
            form_->addRow(QStringLiteral("→ %1%2").arg(nombre, rf.tipo.isEmpty() ? QString()
                                                                                  : QStringLiteral(" (%1)").arg(rf.tipo)),
                          cb);
            connect(cb, &QComboBox::activated, this, [cambia, cb, nombre](int) {
                cambia(QStringLiteral("<ref %1>").arg(nombre), [nombre, v = cb->currentData().toString()](Instancia& x) {
                    for (int k = int(x.refs.size()) - 1; k >= 0; --k)
                        if (x.refs[k].nombre == nombre) {
                            if (v.isEmpty()) x.refs.removeAt(k);
                            else x.refs[k].componente = v;
                            return;
                        }
                    if (!v.isEmpty()) x.refs.push_back({nombre, v});
                });
            });
        }
    }
    // Los otros elementos que admite dentro (los <retardo> de una Logica):
    // uno por línea, como en el XML, y «Aplicar»
    for (const HijoFicha& h : f->hijos) {
        QStringList lineas;
        for (const Hijo& x : i.hijos)
            if (x.nombre == h.nombre) lineas << xml_hijo(x);
        auto* t = new QPlainTextEdit(lineas.join(QLatin1Char('\n')), cuerpo_);
        t->setPlaceholderText(QStringLiteral("<%1 .../>, uno por línea").arg(h.nombre));
        t->setToolTip(h.texto);
        t->setLineWrapMode(QPlainTextEdit::NoWrap);
        t->setFixedHeight(t->fontMetrics().lineSpacing() * 5 + 10);
        form_->addRow(QStringLiteral("<%1>").arg(h.nombre), t);
        auto* aplica = new QPushButton(QStringLiteral("Aplicar"), cuerpo_);
        auto* estado = new QLabel(cuerpo_);
        estado->setWordWrap(true);
        form_->addRow(aplica, estado);
        connect(aplica, &QPushButton::clicked, this, [this, cambia, t, estado, n = h.nombre] {
            QString err;
            const QVector<Hijo> nuevos = lee_hijos(t->toPlainText(), n, &err);
            if (!err.isEmpty()) {
                estado->setText(QStringLiteral("<span style=\"color:#c00\">%1</span>").arg(err.toHtmlEscaped()));
                emit l_->mensaje(QStringLiteral("<%1>: %2").arg(n, err));
                return;
            }
            estado->clear();
            // Los de este nombre, en el sitio del primero; los demás, igual
            cambia(QStringLiteral("<%1>").arg(n), [n, nuevos](Instancia& x) {
                QVector<Hijo> r;
                bool puestos = false;
                for (const Hijo& y : x.hijos) {
                    if (y.nombre != n) { r.push_back(y); continue; }
                    if (!puestos) { r += nuevos; puestos = true; }
                }
                if (!puestos) r += nuevos;
                x.hijos = r;
            });
        });
    }
}

void PanelPropiedades::conexion(int k)
{
    const Documento& d = l_->documento();
    const Conexion c = d.conexiones.value(k);
    titulo_->setText(QStringLiteral("<b>Conexión</b> %1 — %2").arg(c.a.toHtmlEscaped(), c.b.toHtmlEscaped()));
    auto cambia = [this, k](const QString& que, auto f) {
        Documento n = l_->documento();
        if (k >= n.conexiones.size()) return;
        f(n, n.conexiones[k]);
        if (n != l_->documento()) l_->cambia(n, que);
    };
    auto* t = new QComboBox(cuerpo_);
    t->addItems({QStringLiteral("Curva"), QStringLiteral("Tramos")});
    t->setCurrentIndex(c.tramos ? 1 : 0);
    form_->addRow(QStringLiteral("Trazado"), t);
    connect(t, &QComboBox::activated, this, [this, t, c](int) {
        if ((t->currentIndex() == 1) != c.tramos) l_->alterna_trazado();
    });
    auto* vis = new QCheckBox(QStringLiteral("Se ve en la placa"), cuerpo_);
    vis->setChecked(c.visible);
    vis->setToolTip(QStringLiteral("Una conexión oculta une igual: es lo que va por debajo de la placa"));
    form_->addRow(QString(), vis);
    connect(vis, &QCheckBox::toggled, this, [cambia](bool s) {
        cambia(s ? QStringLiteral("mostrar") : QStringLiteral("ocultar"), [s](Documento&, Conexion& x) { x.visible = s; });
    });
    // El bus es de la red entera
    const Redes& r = l_->redes();
    QStringList red;
    for (const Red& x : r.redes)
        if (x.terminales.contains(c.a)) red = x.terminales;
    bool es_bus = false;
    for (const QString& b : d.bus) es_bus = es_bus || red.contains(b);
    auto* bus = new QCheckBox(QStringLiteral("La red es un bus"), cuerpo_);
    bus->setChecked(es_bus);
    bus->setToolTip(QStringLiteral("bus=\"si\": varias salidas a la vez no son un cortocircuito (I2C, 1-Wire, RESET...)"));
    form_->addRow(QString(), bus);
    connect(bus, &QCheckBox::toggled, this, [cambia, red, a = c.a](bool s) {
        cambia(QStringLiteral("bus"), [s, red, a](Documento& n, Conexion&) {
            n.bus.erase(std::remove_if(n.bus.begin(), n.bus.end(), [&](const QString& b) { return red.contains(b); }),
                        n.bus.end());
            if (s) n.bus << a;
        });
    });
    QString nodo;
    for (const Red& x : r.redes)
        if (x.terminales.contains(c.a)) nodo = x.nodo;
    form_->addRow(QStringLiteral("Nodo"), new QLabel(nodo.toHtmlEscaped(), cuerpo_));
    form_->addRow(new QLabel(QStringLiteral("<small>%1</small>").arg(red.join(QStringLiteral(", ")).toHtmlEscaped()), cuerpo_));
}

void PanelPropiedades::placa()
{
    const Documento& d = l_->documento();
    titulo_->setText(QStringLiteral("<b>La placa</b>"));
    auto* n = new QLineEdit(d.nombre, cuerpo_);
    form_->addRow(QStringLiteral("Nombre"), n);
    connect(n, &QLineEdit::editingFinished, this, [this, n] {
        Documento x = l_->documento();
        x.nombre = n->text().trimmed();
        if (!x.nombre.isEmpty() && x != l_->documento()) l_->cambia(x, QStringLiteral("nombre"));
    });
    const bool a_mano = d.marco.isValid() && !d.marco.isEmpty();
    auto* m = new QCheckBox(QStringLiteral("Marco a mano"), cuerpo_);
    m->setChecked(a_mano);
    m->setToolTip(QStringLiteral("Sin marcar, el marco es lo que ocupan las piezas y 3 mm más"));
    form_->addRow(QString(), m);
    connect(m, &QCheckBox::toggled, this, [this](bool s) { l_->marco_a_mano(s); });
    const QRectF r = marco_efectivo(d, *l_->catalogo());
    form_->addRow(QStringLiteral("Marco"), new QLabel(QStringLiteral("%1 × %2 mm").arg(r.width(), 0, 'f', 1).arg(r.height(), 0, 'f', 1), cuerpo_));
    form_->addRow(QStringLiteral("Piezas"), new QLabel(QString::number(d.instancias.size()), cuerpo_));
    form_->addRow(QStringLiteral("Conexiones"), new QLabel(QString::number(d.conexiones.size()), cuerpo_));

    // El dibujo propio
    if (!d.dibujo.isEmpty()) {
        auto* dp = new QCheckBox(QStringLiteral("Dibujo propio: %1").arg(QFileInfo(d.dibujo).fileName()), cuerpo_);
        dp->setChecked(true);
        dp->setToolTip(QStringLiteral("%1\nLa ventana usa este dibujo, y mcu-sim-build no escribe el suyo. Sin "
                                      "marcar, se compone con los dibujos de la biblioteca, como una placa nueva")
                           .arg(d.dibujo));
        form_->addRow(QString(), dp);
        connect(dp, &QCheckBox::toggled, this, [this](bool s) {
            if (s) return;
            Documento x = l_->documento();
            x.dibujo.clear();
            l_->cambia(x, QStringLiteral("dibujo compuesto"));
        });
    }

    // Lo que no son patillas: las cadenas, la ilustración y la vista 3D, como
    // XML, con «Aplicar»
    auto bloque = [this](const QString& etiqueta, const QString& texto, const QString& ayuda, int lineas,
                         std::function<QString(const QString&, Documento&)> aplica) {
        auto* t = new QPlainTextEdit(texto, cuerpo_);
        t->setLineWrapMode(QPlainTextEdit::NoWrap);
        t->setToolTip(ayuda);
        t->setPlaceholderText(ayuda.section(QLatin1Char('\n'), 0, 0));
        t->setFixedHeight(t->fontMetrics().lineSpacing() * lineas + 10);
        form_->addRow(etiqueta, t);
        auto* b = new QPushButton(QStringLiteral("Aplicar"), cuerpo_);
        auto* estado = new QLabel(cuerpo_);
        estado->setWordWrap(true);
        form_->addRow(b, estado);
        connect(b, &QPushButton::clicked, this, [this, t, estado, etiqueta, aplica] {
            Documento x = l_->documento();
            const QString e = aplica(t->toPlainText(), x);
            if (!e.isEmpty()) {
                estado->setText(QStringLiteral("<span style=\"color:#c00\">%1</span>").arg(e.toHtmlEscaped()));
                emit l_->mensaje(QStringLiteral("%1: %2").arg(etiqueta, e));
                return;
            }
            estado->clear();
            if (x != l_->documento()) l_->cambia(x, etiqueta);
        });
    };
    QStringList ts;
    for (const Transmision& t : d.transmisiones)
        ts << QStringLiteral("<transmision id=\"%1\" cadena=\"%2\"/>").arg(t.id, t.cadena.join(QLatin1Char(' ')));
    bloque(QStringLiteral("<transmision>"), ts.join(QLatin1Char('\n')),
           QStringLiteral("<transmision id=\"TX\" cadena=\"MOTX AX HX CX\"/>, una por línea\n"
                          "Una cadena mecánica: los motores y los elementos que mueven, en orden"),
           4, [](const QString& txt, Documento& x) -> QString {
               QString e;
               const QVector<Hijo> hs = lee_hijos(txt, QStringLiteral("transmision"), &e);
               if (!e.isEmpty()) return e;
               QVector<Transmision> nuevas;
               for (const Hijo& h : hs) {
                   Transmision t;
                   for (const auto& a : h.atributos) {
                       if (a.first == QLatin1String("id")) t.id = a.second;
                       else if (a.first == QLatin1String("cadena"))
                           t.cadena = a.second.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                       else return QStringLiteral("<transmision>: no tiene el atributo %1 (solo id y cadena)").arg(a.first);
                   }
                   if (t.id.isEmpty() || t.cadena.isEmpty()) return QStringLiteral("<transmision> necesita id y cadena");
                   if (x.indice(t.id) >= 0) return QStringLiteral("«%1» ya es una pieza").arg(t.id);
                   for (const Transmision& o : nuevas)
                       if (o.id == t.id) return QStringLiteral("«%1» sale dos veces").arg(t.id);
                   for (const QString& p : t.cadena)
                       if (x.indice(p) < 0) return QStringLiteral("%1: la placa no tiene la pieza «%2»").arg(t.id, p);
                   nuevas.push_back(t);
               }
               x.transmisiones = nuevas;
               return {};
           });
    auto un_elemento = [](const QString& nombre) {
        return [nombre](const QString& txt, Documento& x) -> QString {
            const QString t = txt.trimmed();
            if (!t.isEmpty()) {
                QXmlStreamReader r(t);
                int prof = 0, raices = 0;
                while (!r.atEnd()) {
                    r.readNext();
                    if (r.isStartElement() && prof++ == 0) {
                        ++raices;
                        if (r.name() != nombre) return QStringLiteral("aquí va un <%1>, no <%2>").arg(nombre, r.name().toString());
                    }
                    if (r.isEndElement()) --prof;
                }
                if (r.hasError()) return r.errorString();
                if (raices != 1) return QStringLiteral("un solo <%1>").arg(nombre);
            }
            (nombre == QLatin1String("vista3d")      ? x.vista3d
             : nombre == QLatin1String("analizador") ? x.analizador
                                                     : x.ilustracion) = t;
            return {};
        };
    };
    bloque(QStringLiteral("<ilustracion>"), d.ilustracion,
           QStringLiteral("<ilustracion> ... </ilustracion>, tal cual\n"
                          "La tabla de enlaces de la ventana: qué efecto tiene cada pieza en el dibujo "
                          "(doc/parts.md §2.6 de mcu-sim). Vacía: no hay"),
           6, un_elemento(QStringLiteral("ilustracion")));
    bloque(QStringLiteral("<vista3d>"), d.vista3d,
           QStringLiteral("<vista3d ...> ... </vista3d>, tal cual\n"
                          "La vista 3D de la ventana. Vacía: no hay"),
           6, un_elemento(QStringLiteral("vista3d")));
    bloque(QStringLiteral("<analizador>"), d.analizador,
           QStringLiteral("<analizador> ... </analizador>, tal cual\n"
                          "Las sondas, los decodificadores y el disparo con los que la ventana abre la placa "
                          "(doc/parts.md §2.9 de mcu-sim). Vacío: no hay"),
           4, un_elemento(QStringLiteral("analizador")));
    auto* ayuda = new QLabel(QStringLiteral(
        "<small>Arrastra piezas desde la biblioteca. Ctrl+clic en los terminales para elegirlos, y "
        "Ctrl+U (curva) o Ctrl+T (tramos) para unirlos: con más de dos, en estrella desde el primero. "
        "R gira, Supr borra, las flechas mueven (con Mayúsculas, 1 mm). En una conexión de tramos "
        "elegida, arrastra un tramo para moverlo y haz doble clic para añadir un codo. Ctrl+rueda: zoom.</small>"),
        cuerpo_);
    ayuda->setWordWrap(true);
    form_->addRow(ayuda);
}

} // namespace mcusim::build
