#include "lienzo_sistema.h"

#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QPainterPathStroker>
#include <QSvgRenderer>
#include <QWheelEvent>

#include <cmath>
#include <memory>

#include "biblioteca.h"
#include "lienzo.h"
#include "trazado.h"

namespace mcusim::build {

namespace {
const QColor COLOR_HILO(30, 70, 160);
const QColor COLOR_ACOPLE(120, 60, 150);
const QColor COLOR_ELEGIDO(230, 120, 0);
double redondea(double v) { return std::round(v * 10.0) / 10.0; }
QString placa_de(const QString& ref) { return ref.section(QLatin1Char('/'), 0, 0); }
QString clave_tarjeta(const PlacaSis& p) { return p.dentro ? QStringLiteral("dentro:") + p.id : p.ruta; }
} // namespace

// --- Los elementos -----------------------------------------------------------

class ItemTarjeta : public QGraphicsItem {
public:
    ItemTarjeta(LienzoSistema* l, const PlacaSis& p, const Tarjeta& t)
        : l_(l), id_(p.id), caja_(QPointF(0, 0), t.tam)
    {
        r_ = std::make_unique<QSvgRenderer>(t.svg.toUtf8());
        setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
        setTransform(transformacion_placa(p, t));
        setData(0, p.id);
        setToolTip(QStringLiteral("<b>%1</b> — %2<br><small>%3</small>")
                       .arg(p.id, t.nombre.toHtmlEscaped(), (p.dentro ? QStringLiteral("escrita dentro del sistema") : p.ruta).toHtmlEscaped()));
    }
    const QString& id() const { return id_; }
    QRectF boundingRect() const override { return caja_.adjusted(-1, -1, 1, 1); }
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override
    {
        if (r_->isValid()) r_->render(p, caja_);
        if (isSelected()) {
            p->setPen(QPen(COLOR_ELEGIDO, 0.5, Qt::DashLine));
            p->setBrush(Qt::NoBrush);
            p->drawRect(caja_.adjusted(-0.5, -0.5, 0.5, 0.5));
        }
    }
protected:
    QVariant itemChange(GraphicsItemChange c, const QVariant& v) override
    {
        if (c == ItemPositionHasChanged) l_->placa_movida(this);
        return QGraphicsItem::itemChange(c, v);
    }
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* e) override
    {
        QGraphicsItem::mouseReleaseEvent(e);
        l_->suelta_placas();
    }
private:
    LienzoSistema* l_;
    QString id_;
    QRectF caja_;
    std::unique_ptr<QSvgRenderer> r_;
};

class ItemPinSis : public QGraphicsRectItem {
public:
    ItemPinSis(LienzoSistema* l, ItemTarjeta* padre, const QString& ref, const QRectF& r)
        : QGraphicsRectItem(r, padre), l_(l), ref_(ref)
    {
        setAcceptHoverEvents(true);
        setData(1, ref);
        setPen(Qt::NoPen);
        setToolTip(ref);
    }
    const QString& ref() const { return ref_; }
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override
    {
        const int orden = l_->orden_de(ref_);
        if (orden >= 0) {
            p->setPen(QPen(COLOR_ELEGIDO.darker(), 0.15));
            p->setBrush(COLOR_ELEGIDO);
            p->drawRect(rect());
            p->save();
            p->translate(rect().center() + QPointF(0, -rect().height() - 0.8));
            p->scale(0.2, 0.2);
            QFont f = p->font();
            f.setPixelSize(10);
            f.setBold(true);
            p->setFont(f);
            p->setPen(COLOR_ELEGIDO.darker());
            p->drawText(QRectF(-30, -6, 60, 12), Qt::AlignCenter, QString::number(orden + 1));
            p->restore();
        } else if (encima_) {
            p->setPen(QPen(COLOR_ELEGIDO, 0.15));
            p->setBrush(QColor(230, 120, 0, 90));
            p->drawRect(rect());
        }
    }
protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent*) override { encima_ = true; update(); }
    void hoverLeaveEvent(QGraphicsSceneHoverEvent*) override { encima_ = false; update(); }
private:
    LienzoSistema* l_;
    QString ref_;
    bool encima_ = false;
};

class ItemLineaSis : public QGraphicsPathItem {
public:
    ItemLineaSis(const QString& linea, bool acople, bool visible) : linea_(linea), acople_(acople), visible_(visible)
    {
        setFlags(ItemIsSelectable);
        setZValue(5);
        setData(2, linea);
        setToolTip(linea);
    }
    const QString& linea() const { return linea_; }
    bool acople() const { return acople_; }
    QVector<QPointF> puntos;
    RutaSis ruta;            // la de tramos, mientras se arrastra
    bool tramos = false;
    QPainterPath shape() const override
    {
        QPainterPathStroker s;
        s.setWidth(2.0);
        return s.createStroke(path());
    }
    QRectF boundingRect() const override { return shape().boundingRect(); }
    void paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*) override
    {
        QPen pen(isSelected() ? COLOR_ELEGIDO : (acople_ ? COLOR_ACOPLE : COLOR_HILO), acople_ ? 0.9 : 0.5);
        pen.setCapStyle(Qt::RoundCap);
        if (acople_) pen.setStyle(Qt::DashLine);
        if (!visible_) {
            pen.setStyle(Qt::DotLine);
            if (!isSelected()) pen.setColor(QColor(150, 150, 150));
        }
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawPath(path());
    }
private:
    QString linea_;
    bool acople_, visible_;
};

// --- El lienzo ---------------------------------------------------------------

LienzoSistema::LienzoSistema(const Biblioteca* b, QWidget* padre) : QGraphicsView(padre), bib_(b)
{
    escena_ = new QGraphicsScene(this);
    escena_->setSceneRect(-1000, -1000, 3000, 3000);
    setScene(escena_);
    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    setDragMode(RubberBandDrag);
    setAcceptDrops(true);
    setTransformationAnchor(AnchorUnderMouse);
    setViewportUpdateMode(FullViewportUpdate);
    pon_zoom(3);
    connect(escena_, &QGraphicsScene::selectionChanged, this, [this] {
        if (!reconstruyendo_) emit seleccion_cambiada();
    });
}

LienzoSistema::~LienzoSistema()
{
    escena_->disconnect(this);
    disconnect();
}

const Tarjeta& LienzoSistema::tarjeta(const PlacaSis& p) const
{
    const QString k = clave_tarjeta(p);
    auto it = tarjetas_.find(k);
    if (it == tarjetas_.end()) it = tarjetas_.insert(k, lee_tarjeta(p.ruta, p.texto_dentro, p.ilustracion, s_.carpeta));
    return *it;
}

void LienzoSistema::pon_zoom(double px) { setTransform(QTransform::fromScale(std::clamp(px, 0.3, 60.0), std::clamp(px, 0.3, 60.0))); }
double LienzoSistema::zoom() const { return transform().m11(); }

void LienzoSistema::ajusta_vista()
{
    QRectF r;
    for (const PlacaSis& p : s_.placas) r = r.isNull() ? caja_placa(p, tarjeta(p)) : r.united(caja_placa(p, tarjeta(p)));
    fitInView(r.isNull() ? QRectF(0, 0, 200, 150) : r.adjusted(-10, -10, 10, 10), Qt::KeepAspectRatio);
}

void LienzoSistema::coloca_sin_sitio(Sistema& s) const
{
    // Como la ventana: en fila, a la derecha de lo que haya
    double x = 0;
    for (const PlacaSis& p : s.placas)
        if (p.con_sitio) x = std::max(x, caja_placa(p, tarjeta(p)).right() + 10);
    for (PlacaSis& p : s.placas)
        if (!p.con_sitio) {
            PlacaSis q = p;
            q.pos = QPointF(x, 0);
            p.pos = q.pos;
            x = caja_placa(q, tarjeta(q)).right() + 10;
        }
}

void LienzoSistema::pon_sistema(const Sistema& s)
{
    const QStringList antes = placas_elegidas();
    const QStringList antes_l = lineas_elegidas();
    s_ = s;
    coloca_sin_sitio(s_);
    pines_.erase(std::remove_if(pines_.begin(), pines_.end(), [&](const QString& r) { return !s_.placa(placa_de(r)); }),
                 pines_.end());
    reconstruye();
    reconstruyendo_ = true;
    for (const QString& id : antes)
        if (items_.contains(id)) items_.value(id)->setSelected(true);
    for (ItemLineaSis* l : std::as_const(lineas_))
        if (antes_l.contains(l->linea())) l->setSelected(true);
    reconstruyendo_ = false;
    emit seleccion_cambiada();
}

void LienzoSistema::reconstruye()
{
    reconstruyendo_ = true;
    escena_->clear();
    items_.clear();
    pins_.clear();
    lineas_.clear();
    for (const PlacaSis& p : std::as_const(s_.placas)) {
        const Tarjeta& t = tarjeta(p);
        auto* it = new ItemTarjeta(this, p, t);
        escena_->addItem(it);
        items_.insert(p.id, it);
        for (const PinTarjeta& pn : t.pines) {
            const QString ref = p.id + QLatin1Char('/') + pn.nombre;
            QRectF c = pn.caja;
            if (c.width() < 1.0) c.adjust(-(1.0 - c.width()) / 2, 0, (1.0 - c.width()) / 2, 0);
            if (c.height() < 1.0) c.adjust(0, -(1.0 - c.height()) / 2, 0, (1.0 - c.height()) / 2);
            pins_.insert(ref, new ItemPinSis(this, it, ref, c));
        }
    }
    for (const AcopleSis& a : std::as_const(s_.acoples)) {
        auto* l = new ItemLineaSis(a.linea(), true, !s_.ocultas.contains(a.linea()));
        escena_->addItem(l);
        lineas_.push_back(l);
    }
    for (const HiloSis& h : std::as_const(s_.hilos)) {
        auto* l = new ItemLineaSis(h.linea(), false, !s_.ocultas.contains(h.linea()));
        escena_->addItem(l);
        lineas_.push_back(l);
    }
    if (s_.lienzo) {
        auto* r = escena_->addRect(*s_.lienzo, QPen(QColor(0, 120, 0, 120), 0.4, Qt::DotLine));
        r->setZValue(-5);
        r->setToolTip(QStringLiteral("El lienzo del sistema (lienzo=)"));
    }
    actualiza_lineas();
    reconstruyendo_ = false;
}

const GeomCon* LienzoSistema::forma(const QString& ref) const
{
    const PlacaSis* p = s_.placa(placa_de(ref));
    if (!p) return nullptr;
    const Tarjeta& t = tarjeta(*p);
    const auto it = t.formas.constFind(ref.section(QLatin1Char('/'), 1));
    return it == t.formas.constEnd() ? nullptr : &*it;
}

QString LienzoSistema::ocupados(const AcopleSis& a, QString& grande, QStringList& pines) const
{
    grande.clear();
    pines.clear();
    if (a.conectores.size() != 2) return QString();
    const GeomCon* g0 = forma(a.conectores[0]);
    const GeomCon* g1 = forma(a.conectores[1]);
    if (!g0 || !g1 || (g0->n() == g1->n() && a.primer_pin.isEmpty())) return QString();
    const int ig = g1->n() > g0->n() ? 1 : 0;
    const GeomCon& g = ig ? *g1 : *g0, & p = ig ? *g0 : *g1;
    QVector<int> m;
    const QString e = coloca_acople(g, p, a.espejo, a.primer_pin, m, a.giro);
    if (!e.isEmpty()) return e;
    grande = a.conectores[ig];
    std::sort(m.begin(), m.end());
    for (int q : m) pines << g.nombres.value(q - 1, QString::number(q));
    return QString();
}

QRectF LienzoSistema::caja_conector(const QString& ref, const QStringList& solo) const
{
    QRectF r;
    const QString pre = ref + QLatin1Char('.');
    for (auto it = pins_.cbegin(); it != pins_.cend(); ++it)
        if (it.key().startsWith(pre) && (solo.isEmpty() || solo.contains(it.key().mid(pre.size())))) {
            const QRectF c = it.value()->sceneBoundingRect();
            r = r.isNull() ? c : r.united(c);
        }
    if (r.isNull())
        if (ItemTarjeta* t = items_.value(placa_de(ref))) return t->sceneBoundingRect();
    return r;
}

QPointF LienzoSistema::punto_de(const QString& ref, QPointF* dir, QRectF* caja) const
{
    QRectF r;
    if (ItemPinSis* p = pins_.value(ref)) r = p->sceneBoundingRect();
    else if (ItemTarjeta* t = items_.value(placa_de(ref))) {
        // Un nodo, no un pin: el centro de la placa
        const QPointF c = t->sceneBoundingRect().center();
        r = QRectF(c - QPointF(0.5, 0.5), QSizeF(1, 1));
    }
    if (caja) *caja = r;
    if (dir) {
        // Hacia fuera de su placa, por el lado más cercano
        QPointF d(0, 1);
        if (ItemTarjeta* t = items_.value(placa_de(ref))) {
            const QRectF b = t->sceneBoundingRect();
            const QPointF c = r.center();
            const double dl = c.x() - b.left(), dr = b.right() - c.x(), du = c.y() - b.top(), dd = b.bottom() - c.y();
            const double m = std::min({dl, dr, du, dd});
            d = m == dl ? QPointF(-1, 0) : m == dr ? QPointF(1, 0) : m == du ? QPointF(0, -1) : QPointF(0, 1);
        }
        *dir = d;
    }
    return r.center();
}

void LienzoSistema::actualiza_lineas(const QString& id)
{
    for (ItemLineaSis* l : std::as_const(lineas_)) {
        // Los extremos: los de un hilo, o los conectores de un acople
        const QStringList partes = l->linea().split(QLatin1Char(' '), Qt::SkipEmptyParts).mid(1);
        if (!id.isEmpty()) {
            bool suyo = false;
            for (const QString& x : partes) suyo = suyo || placa_de(x) == id;
            if (!suyo) continue;
        }
        l->setVisible(!s_.ocultas.contains(l->linea()) || ocultas_);
        QVector<QPointF> ps;
        QVector<QPointF> ds;
        QVector<QRectF> cs;
        // De dos de distinto tamaño, el grande engancha por los pines que toca
        QString grande;
        QStringList toca;
        if (l->acople())
            for (const AcopleSis& a : std::as_const(s_.acoples))
                if (a.linea() == l->linea()) ocupados(a, grande, toca);
        for (const QString& x : partes) {
            QPointF d;
            QRectF c;
            QPointF p;
            if (l->acople()) {
                c = caja_conector(x, x == grande ? toca : QStringList());
                p = c.center();
                const ItemTarjeta* t = items_.value(placa_de(x));
                const QRectF b = t ? t->sceneBoundingRect() : c;
                d = std::abs(p.x() - b.center().x()) > std::abs(p.y() - b.center().y())
                        ? QPointF(p.x() > b.center().x() ? 1 : -1, 0)
                        : QPointF(0, p.y() > b.center().y() ? 1 : -1);
                c = QRectF(p - QPointF(0.5, 0.5), QSizeF(1, 1));
            } else {
                p = punto_de(x, &d, &c);
            }
            ps << p;
            ds << d;
            cs << c;
        }
        if (ps.size() < 2) continue;
        const RutaSis* r = s_.ruta(l->linea());
        l->tramos = r != nullptr;
        QPainterPath camino;
        if (r && ps.size() == 2) {
            l->ruta = *r;
            l->puntos = trazado::puntos_ruta(cs[0], cs[1], r->horizontal, r->codos);
            camino = trazado::redondeada(l->puntos, 1.5);
        } else {
            l->puntos.clear();
            for (int k = 1; k < ps.size(); ++k)
                camino.addPath(trazado::curva({ps[k - 1], ds[k - 1]}, {ps[k], ds[k]}, 6.0));
        }
        l->setPath(camino);
    }
}

// --- Lo elegido --------------------------------------------------------------

QStringList LienzoSistema::placas_elegidas() const
{
    QStringList r;
    for (const PlacaSis& p : s_.placas)
        if (items_.contains(p.id) && items_.value(p.id)->isSelected()) r << p.id;
    return r;
}

QStringList LienzoSistema::lineas_elegidas() const
{
    QStringList r;
    for (ItemLineaSis* l : lineas_)
        if (l->isSelected()) r << l->linea();
    return r;
}

QString LienzoSistema::linea_elegida() const
{
    const QStringList r = lineas_elegidas();
    return r.size() == 1 && placas_elegidas().isEmpty() ? r.front() : QString();
}

void LienzoSistema::elige_placa(const QString& id)
{
    escena_->clearSelection();
    if (ItemTarjeta* t = items_.value(id)) t->setSelected(true);
}

void LienzoSistema::elige_linea(const QString& linea)
{
    escena_->clearSelection();
    for (ItemLineaSis* l : std::as_const(lineas_))
        if (l->linea() == linea) l->setSelected(true);
}

void LienzoSistema::elige_pin(const QString& ref)
{
    if (pines_.contains(ref)) pines_.removeAll(ref);
    else pines_ << ref;
    for (ItemPinSis* p : std::as_const(pins_)) p->update();
    emit seleccion_cambiada();
}

void LienzoSistema::olvida_pines()
{
    pines_.clear();
    for (ItemPinSis* p : std::as_const(pins_)) p->update();
    emit seleccion_cambiada();
}

// --- Las acciones ------------------------------------------------------------

QString LienzoSistema::coloca(const Entrada& e, const QPointF& esquina, QString id)
{
    if (e.clase != Entrada::Tarjeta) {
        emit mensaje(e.clase == Entrada::Sistema
                         ? QStringLiteral("%1 es un sistema: un sistema no va dentro de otro").arg(e.nombre)
                         : QStringLiteral("%1 es una pieza: en un sistema van placas (la pestaña Tarjetas)").arg(e.nombre));
        return {};
    }
    if (id.isEmpty()) {
        QString propuesto = id_placa_libre(s_, e.nombre), aviso;
        for (;;) {
            bool ok = false;
            const QString t = QInputDialog::getText(this, QStringLiteral("Nueva placa"),
                                                    aviso + QStringLiteral("El id de %1 en el sistema:").arg(e.nombre),
                                                    QLineEdit::Normal, propuesto, &ok).trimmed();
            if (!ok) return {};
            aviso = motivo_id_placa(s_, t);
            if (aviso.isEmpty()) { id = t; break; }
            aviso = QStringLiteral("<b>%1</b>: %2<br>").arg(t.toHtmlEscaped(), aviso.toHtmlEscaped());
            propuesto = t;
        }
    } else if (!motivo_id_placa(s_, id).isEmpty()) {
        emit mensaje(QStringLiteral("%1: %2").arg(id, motivo_id_placa(s_, id)));
        return {};
    }
    Sistema s = s_;
    PlacaSis p;
    p.id = id;
    p.ruta = e.ruta;
    p.con_sitio = true;
    p.pos = QPointF(redondea(esquina.x()), redondea(esquina.y()));
    s.placas.push_back(p);
    emit cambiado(s, QStringLiteral("colocar %1").arg(id));
    elige_placa(id);
    return id;
}

bool LienzoSistema::une(bool tramos)
{
    if (pines_.size() < 2) {
        emit mensaje(QStringLiteral("para unir, elige dos pines o más con Ctrl+clic"));
        return false;
    }
    Sistema s = s_;
    const QString a = pines_.front();
    int nuevos = 0;
    for (int k = 1; k < pines_.size(); ++k) {
        const QString b = pines_[k];
        bool esta = false;
        for (const HiloSis& h : s.hilos) esta = esta || (h.a == a && h.b == b) || (h.a == b && h.b == a);
        if (esta || placa_de(a) == placa_de(b) && a == b) continue;
        HiloSis h{a, b};
        s.hilos.push_back(h);
        if (tramos) {
            QPointF da, db;
            const QPointF pa = punto_de(a, &da), pb = punto_de(b, &db);
            RutaSis r;
            r.linea = h.linea();
            r.horizontal = std::abs(da.x()) >= std::abs(da.y());
            r.codos = {redondea(trazado::codo_medio(pa, pb, r.horizontal))};
            s.rutas.push_back(r);
        }
        ++nuevos;
    }
    pines_.clear();
    if (!nuevos) {
        emit mensaje(QStringLiteral("ya estaban unidos"));
        for (ItemPinSis* p : std::as_const(pins_)) p->update();
        return false;
    }
    emit cambiado(s, nuevos == 1 ? QStringLiteral("hilo") : QStringLiteral("%1 hilos").arg(nuevos));
    return true;
}

bool LienzoSistema::acopla(bool espejo)
{
    // Un conector de cada pin elegido: los conectores enteros, enchufados
    QStringList cs;
    for (const QString& p : pines_) {
        const QString c = placa_de(p) + QLatin1Char('/') + p.section(QLatin1Char('/'), 1).section(QLatin1Char('.'), 0, 0);
        if (!cs.contains(c)) cs << c;
    }
    if (cs.size() < 2) {
        emit mensaje(QStringLiteral("para acoplar, elige con Ctrl+clic un pin de cada conector (dos, o más para una pila)"));
        return false;
    }
    Sistema s = s_;
    for (const AcopleSis& a : s.acoples)
        for (const QString& c : cs)
            if (a.conectores.contains(c)) {
                emit mensaje(QStringLiteral("%1 ya está en un acople: un conector va en uno solo").arg(c));
                return false;
            }
    // B14: dos conectores con perfil distinto no se enchufan (mcu-sim lo
    // comprobaría al validar; aquí se dice antes)
    QString p0, c0;
    for (const QString& c : cs) {
        const PlacaSis* pl = s.placa(placa_de(c));
        const QString p = pl ? tarjeta(*pl).perfiles.value(c.section(QLatin1Char('/'), 1)) : QString();
        if (p.isEmpty()) continue;
        if (!p0.isEmpty() && p != p0) {
            emit mensaje(QStringLiteral("%1 (%2) y %3 (%4) no son compatibles: sus pines no tienen el mismo uso")
                             .arg(c0, p0, c, p));
            return false;
        }
        p0 = p;
        c0 = c;
    }
    AcopleSis a;
    a.conectores = cs;
    a.espejo = espejo && cs.size() == 2;
    a.pila = cs.size() > 2;
    // EL GIRO: el de los otros acoples entre las mismas dos placas (todos
    // iguales); una pila no gira, así que no entra entre dos que ya lo están
    if (cs.size() == 2) {
        const auto pq = placas_del_acople(a);
        a.giro = !pq.first.isEmpty() && giro_entre(s_, pq.first, pq.second) == 180;
    } else {
        for (int i = 0; i < cs.size(); ++i)
            for (int j = i + 1; j < cs.size(); ++j)
                if (giro_entre(s_, placa_de(cs[i]), placa_de(cs[j])) == 180) {
                    emit mensaje(QStringLiteral("%1 y %2 ya van girados 180°: una pila no gira")
                                     .arg(placa_de(cs[i]), placa_de(cs[j])));
                    return false;
                }
    }
    // Dos de distinto tamaño: los pines elegidos dicen dónde va el pequeño
    // en el grande -su pin sobre el del grande-, y de ahí primer_pin
    if (cs.size() == 2) {
        const GeomCon* g0 = forma(cs[0]);
        const GeomCon* g1 = forma(cs[1]);
        if (g0 && g1 && g0->n() != g1->n()) {
            const int ig = g1->n() > g0->n() ? 1 : 0;
            const GeomCon& g = ig ? *g1 : *g0, & p = ig ? *g0 : *g1;
            auto elegido = [&](const QString& con, const GeomCon& f) {
                for (const QString& r : pines_)
                    if (r.startsWith(con + QLatin1Char('.'))) return f.busca(r.mid(con.size() + 1));
                return 0;
            };
            const int q = primer_pin_de(g, p, a.espejo, elegido(cs[ig], g), elegido(cs[1 - ig], p), a.giro);
            if (!q) {
                QVector<int> m;
                emit mensaje(QStringLiteral("%1 no cabe en %2 con esos pines: %3")
                                 .arg(cs[1 - ig], cs[ig], coloca_acople(g, p, a.espejo, QString(), m, a.giro)));
                return false;
            }
            a.primer_pin = g.nombres.value(q - 1, QString::number(q));
        }
    }
    s.acoples.push_back(a);
    pines_.clear();
    emit cambiado(s, QStringLiteral("acoplar"));
    return true;
}

bool LienzoSistema::gira(int grados)
{
    const QStringList ids = placas_elegidas();
    if (ids.isEmpty()) return false;
    Sistema s = s_;
    for (const QString& id : ids) {
        PlacaSis* p = s.placa(id);
        const int g = p->giro.value_or(tarjeta(*p).giro);
        // Girar sobre su centro: la esquina se mueve
        const QPointF c = caja_placa(*p, tarjeta(*p)).center();
        p->giro = ((g + grados) % 360 + 360) % 360;
        const QRectF nueva = caja_placa(*p, tarjeta(*p));
        p->pos = QPointF(redondea(p->pos.x() + c.x() - nueva.center().x()), redondea(p->pos.y() + c.y() - nueva.center().y()));
        p->con_sitio = true;
    }
    emit cambiado(s, QStringLiteral("girar"));
    return true;
}

bool LienzoSistema::borra()
{
    const QStringList ids = placas_elegidas();
    const QStringList ls = lineas_elegidas();
    if (ids.isEmpty() && ls.isEmpty()) return false;
    Sistema s = s_;
    for (const QString& l : ls) {
        for (int k = int(s.hilos.size()) - 1; k >= 0; --k)
            if (s.hilos[k].linea() == l) s.hilos.removeAt(k);
        for (int k = int(s.acoples.size()) - 1; k >= 0; --k)
            if (s.acoples[k].linea() == l) s.acoples.removeAt(k);
        s.quita_linea(l);
    }
    for (const QString& id : ids) s.quita_placa(id);
    escena_->clearSelection();
    emit cambiado(s, QStringLiteral("borrar"));
    return true;
}

bool LienzoSistema::alterna_trazado()
{
    const QStringList ls = lineas_elegidas();
    if (ls.isEmpty()) return false;
    Sistema s = s_;
    for (const QString& l : ls) {
        if (s.ruta(l)) {
            for (int k = int(s.rutas.size()) - 1; k >= 0; --k)
                if (s.rutas[k].linea == l) s.rutas.removeAt(k);
            continue;
        }
        const QStringList partes = l.split(QLatin1Char(' '), Qt::SkipEmptyParts).mid(1);
        if (partes.size() != 2) continue;      // una pila no va en tramos
        QPointF da;
        QPointF pa, pb;
        for (ItemLineaSis* it : std::as_const(lineas_))
            if (it->linea() == l) {
                const QPainterPath& c = it->path();
                pa = c.pointAtPercent(0);
                pb = c.pointAtPercent(1);
                RutaSis r;
                r.linea = l;
                r.horizontal = trazado::eje_de_curva(c, pa);
                r.codos = {redondea(trazado::codo_medio(pa, pb, r.horizontal))};
                s.rutas.push_back(r);
            }
    }
    emit cambiado(s, QStringLiteral("curva / tramos"));
    return true;
}

bool LienzoSistema::alterna_visible()
{
    const QStringList ls = lineas_elegidas();
    if (ls.isEmpty()) return false;
    Sistema s = s_;
    bool alguna = false;
    for (const QString& l : ls) alguna = alguna || !s.ocultas.contains(l);
    for (const QString& l : ls) {
        if (alguna) s.ocultas.insert(l);
        else s.ocultas.remove(l);
    }
    emit cambiado(s, alguna ? QStringLiteral("ocultar") : QStringLiteral("mostrar"));
    return true;
}

void LienzoSistema::mostrar_ocultas(bool si)
{
    ocultas_ = si;
    actualiza_lineas();
}

void LienzoSistema::placa_movida(ItemTarjeta* t)
{
    if (!reconstruyendo_) actualiza_lineas(t->id());
}

void LienzoSistema::suelta_placas()
{
    Sistema s = s_;
    bool cambia = false;
    for (PlacaSis& p : s.placas) {
        ItemTarjeta* t = items_.value(p.id);
        if (!t || t->pos().isNull()) continue;
        p.pos = QPointF(redondea(p.pos.x() + t->pos().x()), redondea(p.pos.y() + t->pos().y()));
        p.con_sitio = true;
        cambia = true;
    }
    if (cambia) emit cambiado(s, QStringLiteral("mover"));
}

// --- El ratón ----------------------------------------------------------------

ItemLineaSis* LienzoSistema::linea_en(const QPointF& s) const
{
    for (QGraphicsItem* it : escena_->items(s))
        if (auto* l = dynamic_cast<ItemLineaSis*>(it)) return l;
    return nullptr;
}

void LienzoSistema::mousePressEvent(QMouseEvent* e)
{
    const QPointF s = mapToScene(e->position().toPoint());
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) {
        for (QGraphicsItem* it : items(e->position().toPoint()))
            if (auto* p = dynamic_cast<ItemPinSis*>(it)) {
                elige_pin(p->ref());
                e->accept();
                return;
            }
    }
    if (e->button() == Qt::MiddleButton) {
        setDragMode(ScrollHandDrag);
        QMouseEvent falso(e->type(), e->position(), e->globalPosition(), Qt::LeftButton, Qt::LeftButton, e->modifiers());
        QGraphicsView::mousePressEvent(&falso);
        return;
    }
    if (e->button() == Qt::LeftButton)
        if (ItemLineaSis* l = linea_en(s); l && l->isSelected() && l->tramos) {
            const int k = trazado::tramo_en(l->puntos, s, 1.5);
            if (k >= 1 && k - 1 < l->ruta.codos.size()) {
                tramo_linea_ = l->linea();
                tramo_k_ = k;
                e->accept();
                return;
            }
        }
    QGraphicsView::mousePressEvent(e);
}

void LienzoSistema::mouseMoveEvent(QMouseEvent* e)
{
    if (!tramo_linea_.isEmpty()) {
        const QPointF s = mapToScene(e->position().toPoint());
        for (RutaSis& r : s_.rutas)
            if (r.linea == tramo_linea_) {
                const bool h = (tramo_k_ % 2 == 0) == r.horizontal;
                r.codos[tramo_k_ - 1] = redondea(h ? s.y() : s.x());
            }
        actualiza_lineas();
        return;
    }
    QGraphicsView::mouseMoveEvent(e);
}

void LienzoSistema::mouseReleaseEvent(QMouseEvent* e)
{
    if (!tramo_linea_.isEmpty()) {
        tramo_linea_.clear();
        emit cambiado(s_, QStringLiteral("mover un tramo"));
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
    if (dragMode() == ScrollHandDrag) setDragMode(RubberBandDrag);
}

void LienzoSistema::mouseDoubleClickEvent(QMouseEvent* e)
{
    const QPointF s = mapToScene(e->position().toPoint());
    if (ItemLineaSis* l = linea_en(s); l && l->tramos) {
        Sistema n = s_;
        for (RutaSis& r : n.rutas)
            if (r.linea == l->linea()) {
                QVector<double> cs = trazado::con_codo(l->puntos, s, r.horizontal);
                for (double& v : cs) v = redondea(v);
                r.codos = cs;
            }
        emit cambiado(n, QStringLiteral("un codo más"));
        return;
    }
    QGraphicsView::mouseDoubleClickEvent(e);
}

void LienzoSistema::wheelEvent(QWheelEvent* e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        pon_zoom(zoom() * std::pow(1.0015, e->angleDelta().y()));
        e->accept();
        return;
    }
    QGraphicsView::wheelEvent(e);
}

void LienzoSistema::keyPressEvent(QKeyEvent* e)
{
    const QStringList ids = placas_elegidas();
    QPointF paso;
    const double p = e->modifiers() & Qt::ShiftModifier ? 5.0 : 0.5;
    switch (e->key()) {
    case Qt::Key_Left: paso = {-p, 0}; break;
    case Qt::Key_Right: paso = {p, 0}; break;
    case Qt::Key_Up: paso = {0, -p}; break;
    case Qt::Key_Down: paso = {0, p}; break;
    case Qt::Key_Escape: olvida_pines(); return;
    default: QGraphicsView::keyPressEvent(e); return;
    }
    if (ids.isEmpty()) return;
    Sistema s = s_;
    for (const QString& id : ids) {
        PlacaSis* q = s.placa(id);
        q->pos = QPointF(redondea(q->pos.x() + paso.x()), redondea(q->pos.y() + paso.y()));
        q->con_sitio = true;
    }
    emit cambiado(s, QStringLiteral("mover"));
}

void LienzoSistema::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat(mime_entrada())) e->acceptProposedAction();
}
void LienzoSistema::dragMoveEvent(QDragMoveEvent* e)
{
    if (e->mimeData()->hasFormat(mime_entrada())) e->acceptProposedAction();
}
void LienzoSistema::dropEvent(QDropEvent* e)
{
    const QString clave = QString::fromUtf8(e->mimeData()->data(mime_entrada()));
    if (!bib_) return;
    for (const Entrada& en : bib_->entradas())
        if (en.clave() == clave && !en.desaparecida) {
            e->acceptProposedAction();
            coloca(en, mapToScene(e->position().toPoint()));
            return;
        }
}

void LienzoSistema::drawBackground(QPainter* p, const QRectF& r)
{
    p->fillRect(r, QColor(244, 244, 240));
    if (zoom() < 1.5) return;
    const double g = 10;
    p->setPen(QPen(QColor(222, 222, 216), 0));
    for (double x = std::floor(r.left() / g) * g; x < r.right(); x += g) p->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (double y = std::floor(r.top() / g) * g; y < r.bottom(); y += g) p->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
}

} // namespace mcusim::build
