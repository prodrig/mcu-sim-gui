#include "ilustracion.h"

#include <QFrame>
#include <QGraphicsEllipseItem>
#include <QGraphicsPixmapItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsSvgItem>
#include <QHBoxLayout>
#include <QContextMenuEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSlider>
#include <QSpinBox>
#include <QWheelEvent>
#include <QWidgetAction>
#include <QPushButton>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QClipboard>
#include <QGuiApplication>
#include <QToolButton>
#include <QComboBox>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSvgRenderer>
#include <QVBoxLayout>

#include <cmath>
#include <optional>

#include "generado.h"
#include "panel.h"
#include "trazado.h"

namespace mcusim {

namespace {

// Un 0/1 sin unidad que no es una alarma: un sí o un no, como en el panel
bool es_01(const ObservableGui& o)
{
    return o.min == 0 && o.max == 1 && o.unidad.isEmpty() && !o.alarma;
}

// El color de un elemento: se pinta en una imagen pequeña y se promedian sus
// píxeles, pesados por lo opacos que son. Qt SVG no dice de qué color pinta
// algo, y en un dibujo con hoja de estilo el color va por clase.
QColor color_de(QSvgRenderer* r, const QString& id)
{
    QImage img(24, 24, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        r->render(&p, id, QRectF(0, 0, 24, 24));
    }
    double R = 0, G = 0, B = 0, A = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = img.pixel(x, y);
            const double a = qAlpha(c) / 255.0;
            R += qRed(c) * a;
            G += qGreen(c) * a;
            B += qBlue(c) * a;
            A += a;
        }
    if (A < 1) return QColor(255, 220, 120);     // invisible: un ámbar cualquiera
    return QColor(int(R / A + 0.5), int(G / A + 0.5), int(B / A + 0.5));
}

// Plan §37 y G8 de doc/analisis_build.md: la geometría de las líneas -los
// tramos rectos, las esquinas redondeadas, la curva y el enganche- es de la
// biblioteca `trazado`, que comparte con mcu-sim-build
using trazado::puntos_ruta;
using trazado::redondeada;

QColor mezcla(const QColor& a, const QColor& b, double t, int alfa);
// El degradado del halo de algo que brilla de color `col`
QRadialGradient degradado(const QPointF& c, double r, const QColor& col)
{
    QRadialGradient g(c, r);
    g.setColorAt(0.0, mezcla(col, Qt::white, 0.55, 235));
    g.setColorAt(0.35, mezcla(col, Qt::white, 0.2, 170));
    g.setColorAt(1.0, mezcla(col, Qt::white, 0.0, 0));
    return g;
}
QColor mezcla(const QColor& a, const QColor& b, double t, int alfa)
{
    return QColor(int(a.red() + (b.red() - a.red()) * t),
                  int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue() + (b.blue() - a.blue()) * t), alfa);
}

} // namespace

// =============================================================================
// VistaPlaca
// =============================================================================
VistaPlaca::VistaPlaca(const PlacaGui& placa, QWidget* padre)
    : QGraphicsView(padre), placa_(placa)
{
    setScene(new QGraphicsScene(this));
    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    setMinimumHeight(260);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    viewport()->setMouseTracking(true);
    parpadeo_.setInterval(PARPADEO_MS);
    connect(&parpadeo_, &QTimer::timeout, this, &VistaPlaca::parpadea);
}

VistaPlaca::~VistaPlaca()
{
    // La escena -y con ella los elementos, que usan los renderers- primero
    delete scene();
}

VistaPlaca* VistaPlaca::crea(const PlacaGui& placa, const QString& placa_id,
                             const QByteArray& svg, const QVector<EnlaceTabla>& tabla,
                             QString& error, QWidget* padre)
{
    auto* v = new VistaPlaca(placa, padre);
    if (!v->pon_capa(placa_id, false, svg, tabla, QStringLiteral("svg"), error)) {
        delete v;
        return nullptr;
    }
    return v;
}

VistaPlaca::Capa* VistaPlaca::capa(const QString& placa_id, bool bandeja) const
{
    for (const auto& c : capas_)
        if (c->placa_id == placa_id && c->bandeja == bandeja) return c.get();
    return nullptr;
}

bool VistaPlaca::tiene(const QString& placa_id, bool bandeja) const
{
    return capa(placa_id, bandeja) != nullptr;
}

QString VistaPlaca::origen(const QString& placa_id) const
{
    const Capa* c = capa(placa_id, false);
    return c ? c->origen : QString();
}

QRectF VistaPlaca::en_escena(const QString& placa_id, bool bandeja) const
{
    const Capa* c = capa(placa_id, bandeja);
    return c ? c->raiz->mapRectToScene(c->lienzo) : QRectF();
}

const InformeDibujo& VistaPlaca::informe(const QString& placa_id) const
{
    static const InformeDibujo vacio;
    const Capa* c = capa(placa_id, false);
    return c ? c->informe : vacio;
}

const InformeDibujo& VistaPlaca::informe() const
{
    static const InformeDibujo vacio;
    for (const auto& c : capas_)
        if (!c->bandeja) return c->informe;
    return vacio;
}

const DibujoPlaca& VistaPlaca::dibujo() const
{
    return *capas_.front()->dibujo;
}

QGraphicsSvgItem* VistaPlaca::fondo() const
{
    return capas_.empty() ? nullptr : capas_.front()->fondo;
}

bool VistaPlaca::pon_capa(const QString& placa_id, bool bandeja, const QByteArray& svg,
                          const QVector<EnlaceTabla>& tabla, const QString& origen,
                          QString& error)
{
    auto d = std::make_unique<DibujoPlaca>();
    if (!d->carga(svg, error)) return false;
    // Una bandeja solo lleva sus piezas; la tabla es del dibujo de la placa
    InformeDibujo inf = d->enlaza(placa_, placa_id, bandeja ? QVector<EnlaceTabla>() : tabla);

    // El fondo, sin los elementos vivos
    QSet<QString> vivos;
    for (const EnlaceDibujo& e : inf.enlaces) vivos.insert(e.elemento);
    auto rf = std::make_unique<QSvgRenderer>();
    if (!rf->load(d->sin(vivos)) || !rf->isValid()) {
        error = QObject::tr("Qt SVG no puede pintar el dibujo sin sus piezas");
        return false;
    }
    // Sirve: fuera el que hubiera
    quita_capa(placa_id, bandeja);

    auto cp = std::make_unique<Capa>();
    cp->placa_id = placa_id;
    cp->bandeja = bandeja;
    cp->origen = origen;
    cp->informe = inf;
    cp->lienzo = d->lienzo();
    cp->mm = d->mm_por_unidad();
    // §10: varias placas van a la misma escala si sus dibujos dicen cuánto
    // miden; el que no lo dice se iguala en altura, y se avisa
    if (!bandeja && placa_.es_sistema() && origen == QLatin1String("svg") && cp->mm <= 0)
        cp->informe.avisos << QObject::tr("el dibujo no dice su tamano en milimetros (width y "
                                          "height en mm): se le pone el alto de la placa mas "
                                          "alta que si lo dice, o 80 mm");
    cp->raiz = new QGraphicsRectItem;
    cp->raiz->setPen(Qt::NoPen);
    cp->raiz->setBrush(Qt::NoBrush);
    cp->raiz->setData(1, placa_id);
    scene()->addItem(cp->raiz);

    // El fondo pinta el documento entero en (0,0)-(tamaño por omisión), que
    // está en píxeles -o en lo que digan width y height-; la capa está en las
    // unidades del viewBox, que son las de los elementos. Se lleva de lo uno a
    // lo otro.
    const QRectF lienzo = cp->lienzo;
    cp->fondo = new QGraphicsSvgItem(cp->raiz);
    cp->fondo->setSharedRenderer(rf.get());
    cp->fondo->setObjectName(bandeja ? QStringLiteral("bandeja") : QStringLiteral("fondo"));
    const QSizeF ds = rf->defaultSize();
    if (ds.width() > 0 && ds.height() > 0)
        cp->fondo->setTransform(QTransform::fromScale(lienzo.width() / ds.width(),
                                                      lienzo.height() / ds.height()) *
                                QTransform::fromTranslate(lienzo.x(), lienzo.y()));
    cp->fondo->setCacheMode(QGraphicsItem::DeviceCoordinateCache);
    cp->fondo->setZValue(0);

    // Cada elemento vivo, donde estaba: el item pinta el elemento en
    // (0,0)-(su caja sin las transformaciones de sus grupos); se le pone en el
    // origen de esa caja y, después, las transformaciones de sus grupos, que
    // `boundsOnElement` no aplica.
    //
    // Unos encima de otros, EN EL ORDEN DEL DIBUJO, como el fondo: lo que el
    // SVG pinta después va encima. Sin esto irían en el orden de las piezas,
    // y la pieza mecanizada de una fresadora -que se declara después de sus
    // carros- taparía el carro X que la recorre.
    QHash<QString, int> orden_svg;
    {
        static const QRegularExpression re(QStringLiteral("\\bid\\s*=\\s*\"([^\"]+)\""));
        auto it = re.globalMatch(QString::fromUtf8(svg));
        for (int k = 0; it.hasNext(); ++k) {
            const QString id = it.next().captured(1);
            if (!orden_svg.contains(id)) orden_svg.insert(id, k);
        }
    }
    QSvgRenderer* r = d->renderer();
    for (const EnlaceDibujo& e : inf.enlaces) {
        auto* it = new QGraphicsSvgItem(cp->raiz);
        it->setSharedRenderer(r);
        it->setElementId(e.elemento);
        const QRectF b = r->boundsOnElement(e.elemento);
        it->setTransform(QTransform::fromTranslate(b.x(), b.y()) *
                         r->transformForElement(e.elemento));
        it->setObjectName(QStringLiteral("vivo:%1").arg(e.pieza));
        it->setData(0, e.pieza);
        it->setZValue(1.0 + 1e-6 * orden_svg.value(e.elemento, 0));
        const PiezaGui& pz = placa_.piezas[e.pieza];
        QString ayuda = QStringLiteral("%1 · %2").arg(pz.id_local, pz.tipo);
        if (e.por == QLatin1String("tabla"))
            ayuda += QObject::tr("\n(el elemento «%1», por la tabla de enlaces)").arg(e.elemento);
        it->setToolTip(ayuda);
        vivos_.insert(e.pieza, it);
    }
    cp->dibujo = std::move(d);
    cp->rend_fondo = std::move(rf);
    Capa& ref = *cp;
    capas_.push_back(std::move(cp));
    prepara(ref);
    coloca();
    return true;
}

void VistaPlaca::quita_capa(const QString& placa_id, bool bandeja)
{
    Capa* c = capa(placa_id, bandeja);
    if (!c) return;
    // Lo que estuviera a medias con sus piezas se olvida
    if (menu_) menu_->close();
    pulsada_ = mando_pulsado_ = -1;
    QVector<Viva> quedan;
    for (const Viva& w : std::as_const(vivas_)) {
        if (w.capa != c) {
            quedan.push_back(w);
            continue;
        }
        vivos_.remove(w.pieza);
        for (quint16 id : w.obs) {
            etiquetas_.remove(id);
            decl_.remove(id);
        }
    }
    vivas_ = quedan;
    reindexa();
    delete c->raiz;                      // y con ella todo lo suyo
    capas_.erase(std::find_if(capas_.begin(), capas_.end(),
                              [c](const auto& x) { return x.get() == c; }));
    bool alguna = false;
    for (const Viva& w : std::as_const(vivas_)) alguna = alguna || w.alarma;
    if (!alguna) parpadeo_.stop();
    coloca();
}

// §10: si el dibujo dice su tamaño en milímetros, ese; si no, se le supone el
// alto de la placa más alta que sí lo diga -o 80 mm, lo de una placa de
// tamaño corriente-, que es «igualar la altura». La escena va en las unidades
// de la primera placa.
double VistaPlaca::mm_de(const Capa& x) const
{
    if (x.mm > 0) return x.mm;
    double alto_ref = 0;
    for (const auto& o : capas_)
        if (!o->bandeja && o->mm > 0) alto_ref = std::max(alto_ref, o->lienzo.height() * o->mm);
    if (alto_ref <= 0) alto_ref = 80.0;
    return x.lienzo.height() > 0 ? alto_ref / x.lienzo.height() : 1.0;
}

const VistaPlaca::Capa* VistaPlaca::primera() const
{
    // La primera placa del sistema, que es la que se pone a la izquierda; si
    // no es un sistema, la primera que llegó
    for (const SubPlacaGui& sp : placa_.placas)
        if (const Capa* c = capa(sp.id, false)) return c;
    for (const auto& x : capas_)
        if (!x->bandeja) return x.get();
    return capas_.empty() ? nullptr : capas_.front().get();
}

double VistaPlaca::escala(const Capa& c) const
{
    return mm_de(c) / mm_de(*primera());
}

void VistaPlaca::coloca(bool ajusta_vista)
{
    if (capas_.empty()) return;
    // Las placas en el orden del sistema -o en el que llegaron, si no lo
    // es-, centradas en vertical; la bandeja de cada una a su derecha,
    // arriba. La primera, donde está: la escena son sus coordenadas.
    QVector<Capa*> orden;
    for (const SubPlacaGui& sp : placa_.placas)
        if (Capa* c = capa(sp.id, false)) orden.push_back(c);
    for (const auto& c : capas_)
        if (!c->bandeja && !orden.contains(c.get())) orden.push_back(c.get());
    const Capa* p1 = orden.isEmpty() ? capas_.front().get() : orden.front();
    const double mm = mm_de(*p1);
    const double hueco = 8.0 / mm;                     // 8 mm de la placa a su bandeja
    const double entre = 30.0 / mm;                    // 30 mm de placa a placa: las líneas
    // Plan §34: cada placa, girada sobre su centro y a su escala, todavía sin
    // sitio; y después, con su esquina donde toca
    auto transforma = [&](Capa& c, int giro, double k) {
        c.raiz->setPos(0, 0);
        c.raiz->setTransformOriginPoint(c.lienzo.center());
        c.raiz->setRotation(giro);
        c.raiz->setScale(escala(c) * k);
        c.raiz->setData(2, k);                 // la de la persona: las etiquetas no crecen
        return c.raiz->mapRectToScene(c.lienzo);
    };
    auto pon_en = [](Capa& c, const QRectF& caja0, const QPointF& esquina) {
        c.raiz->setPos(esquina - caja0.topLeft());
        return caja0.translated(esquina - caja0.topLeft());
    };
    QHash<const Capa*, QRectF> caja0;
    double alto = 0;
    bool movida = false;
    for (Capa* c : orden) {
        const Ajuste a = ajustes_.value(c->placa_id);
        caja0[c] = transforma(*c, a.giro, a.escala);
        movida = movida || a.fija || a.giro || a.escala != 1.0;
        if (!a.fija) alto = std::max(alto, caja0[c].height());
    }
    QRectF todo;
    auto con_bandeja = [&](Capa& c, const QRectF& r) {
        todo = todo.isNull() ? r : todo.united(r);
        Capa* b = capa(c.placa_id, true);
        if (!b) return r;
        const QRectF rb = pon_en(*b, transforma(*b, 0, ajustes_.value(c.placa_id).escala),
                                 QPointF(r.right() + hueco, r.top()));
        todo = todo.united(rb);
        return rb;
    };
    // Primero las que tienen sitio; las demás, una al lado de otra a su
    // derecha -o donde siempre, si no hay ninguna-
    for (Capa* c : orden) {
        const Ajuste a = ajustes_.value(c->placa_id);
        if (a.fija) con_bandeja(*c, pon_en(*c, caja0[c], a.pos_mm / mm));
    }
    double x = todo.isNull() ? p1->lienzo.left() : todo.right() + entre;
    const double y0 = todo.isNull() ? p1->lienzo.top() - (alto - caja0[p1].height()) / 2
                                    : todo.center().y() - alto / 2;
    for (Capa* c : orden) {
        if (ajustes_.value(c->placa_id).fija) continue;
        const QRectF& b = caja0[c];
        const QRectF r = con_bandeja(*c, pon_en(*c, b, QPointF(x, y0 + (alto - b.height()) / 2)));
        x = r.right() + entre;
    }
    for (QGraphicsSimpleTextItem* t : std::as_const(etiquetas_)) coloca_etiqueta(t);
    // El marco de la placa elegida, en la edición
    if (marco_sel_) {
        const Capa* c = hay_sel_ ? capa(sel_, false) : nullptr;
        marco_sel_->setVisible(edicion_ && c);
        if (c) marco_sel_->setRect(c->raiz->mapRectToScene(c->lienzo));
    }
    traza_lineas();
    // Plan §35: el lienzo fijo, una hoja blanca debajo de todo
    if (lienzo_fijo_) {
        if (!hoja_) {
            hoja_ = new QGraphicsRectItem;
            QPen borde(QColor(0x9a, 0x9a, 0x9a), 1);
            borde.setCosmetic(true);
            hoja_->setPen(borde);
            hoja_->setBrush(Qt::white);
            hoja_->setZValue(-10);
            hoja_->setAcceptedMouseButtons(Qt::NoButton);
            scene()->addItem(hoja_);
        }
        hoja_->setRect(QRectF(lienzo_mm_.topLeft() / mm, lienzo_mm_.size() / mm));
        hoja_->setVisible(true);
    } else if (hoja_) {
        hoja_->setVisible(false);
    }
    setBackgroundBrush(lienzo_fijo_ ? QColor(0xe4, 0xe4, 0xe4) : QColor(Qt::white));
    if (!ajusta_vista) return;
    // Una sola capa que nadie ha tocado: la escena es su dibujo, justo. Con
    // un lienzo fijo, el lienzo y lo que se salga de él
    QRectF escena = capas_.size() == 1 && !movida
                        ? p1->lienzo
                        : todo.adjusted(-hueco / 2, -hueco / 2, hueco / 2, hueco / 2);
    if (lienzo_fijo_) {
        const QRectF h(lienzo_mm_.topLeft() / mm, lienzo_mm_.size() / mm);
        escena = todo.isNull() ? h : h.united(todo);
    }
    scene()->setSceneRect(escena);
    encaja();
}

QRectF VistaPlaca::caja_de(const QString& ref) const
{
    const int b = ref.indexOf(QLatin1Char('/'));
    const QString pl = b > 0 ? ref.left(b) : QString();
    QString el = b > 0 ? ref.mid(b + 1) : ref;
    const Capa* c = capa(pl, false);
    if (!c) return QRectF();
    for (int vuelta = 0; vuelta < 2; ++vuelta) {
        if (c->dibujo->existe(el)) return c->raiz->mapRectToScene(c->dibujo->caja(el));
        const int p = el.lastIndexOf(QLatin1Char('.'));
        if (p <= 0) break;
        el = el.left(p);
    }
    return QRectF();
}

// Fase 6: una línea por cada par de conectores enchufados y por cada hilo
// entre placas, de lo que las une en una a lo que las une en la otra. Si el
// dibujo no tiene el conector, sale del borde de la placa que mira a la otra.
void VistaPlaca::traza_lineas()
{
    for (const Linea& l : std::as_const(lineas_)) delete l.item;
    lineas_.clear();
    if (!placa_.es_sistema()) return;
    const double mm = mm_de(*primera());
    auto placa_de = [](const QString& r) {
        const int b = r.indexOf(QLatin1Char('/'));
        return b > 0 ? r.left(b) : QString();
    };
    // Dónde engancha `ref` cuando la línea va hacia `hacia`, y hacia dónde
    // sale: por el lado que mira a la otra -izquierda o derecha si está más
    // de lado que encima o debajo; arriba o abajo si no, que es lo que pasa
    // con placas giradas o puestas una sobre otra (plan §34)-
    using trazado::Enganche;
    // ¿Es un PIN dibujado -`F/P1.TX`, y el dibujo tiene un `P1.TX`-? Ahí la
    // línea llega al borde del pin y no lleva punto: un punto de 2,6 mm tapa
    // un pin de 1 mm, y ese pin se vería distinto de sus vecinos
    auto pin_dibujado = [&](const QString& ref) {
        const int b = ref.indexOf(QLatin1Char('/'));
        const QString el = b > 0 ? ref.mid(b + 1) : ref;
        const Capa* c = capa(placa_de(ref), false);
        return c && el.contains(QLatin1Char('.')) && c->dibujo->existe(el);
    };
    // Plan §44: ¿es el pin dibujado de un conector? Ahí acaba la línea, en un
    // punto con un círculo alrededor. En uno DERECHO -no acodado-, los pines
    // salen hacia arriba y el cable se ve llegar a su centro. En uno ACODADO,
    // el pin sale por el borde de la placa y se dobla hacia arriba donde
    // entra en ella, en su pad: ahí llega el cable, y ahí acaba la línea
    auto acodado = [&](const QString& ref) -> std::optional<bool> {
        if (!pin_dibujado(ref)) return std::nullopt;
        const SubPlacaGui* s = placa_.subplaca(placa_de(ref));
        if (!s) return std::nullopt;
        for (const ConectorGui& c : s->conectores)
            if (ref.startsWith(c.ref + QLatin1Char('.'))) return c.acodado;
        return std::nullopt;
    };
    auto al_centro = [&](const QString& ref) { return acodado(ref).has_value(); };
    // El punto donde acaba la línea en un pin con círculo. El pin acodado es
    // largo -la patilla con su pad, `P1.TX` del FT232RL-: el extremo de la
    // patilla es el que queda más cerca del borde de la placa por su lado, y
    // el codo, el otro extremo, a media anchura del pin hacia dentro
    auto punto_pin = [&](const QString& ref) {
        const QRectF r = caja_de(ref);
        if (!acodado(ref).value_or(false)) return r.center();
        const QRectF p = en_escena(placa_de(ref));
        if (r.width() >= 1.5 * r.height()) {
            const double m = r.height() / 2;
            const bool sale_izq = r.left() - p.left() < p.right() - r.right();
            return QPointF(sale_izq ? r.right() - m : r.left() + m, r.center().y());
        }
        if (r.height() >= 1.5 * r.width()) {
            const double m = r.width() / 2;
            const bool sale_arriba = r.top() - p.top() < p.bottom() - r.bottom();
            return QPointF(r.center().x(), sale_arriba ? r.bottom() - m : r.top() + m);
        }
        return r.center();
    };
    // De un acople de distinto tamaño, el conector grande es la caja de los
    // pines que toca (`ocupados`): la línea sale de la mitad que se usa
    QHash<QString, QRectF> cajas_acople;
    for (const AcopleGui& ac : placa_.acoples) {
        if (ac.grande.isEmpty() || ac.ocupados.isEmpty()) continue;
        QRectF u;
        for (const QString& q : ac.ocupados) {
            const QRectF r = caja_de(ac.grande + QLatin1Char('.') + q);
            if (!r.isNull()) u = u.isNull() ? r : u.united(r);
        }
        if (!u.isNull()) cajas_acople.insert(ac.grande, u);
    }
    auto caja_con = [&](const QString& ref) {
        const auto it = cajas_acople.constFind(ref);
        return it != cajas_acople.constEnd() ? *it : caja_de(ref);
    };
    // La caja a la que llega la línea: la del pin, o su punto
    auto caja_linea = [&](const QString& ref) {
        QRectF r = caja_con(ref);
        if (r.isNull()) return en_escena(placa_de(ref));
        if (al_centro(ref)) return QRectF(punto_pin(ref), QSizeF(0, 0));
        return r;
    };
    auto punto = [&](const QString& ref, const QPointF& hacia) {
        const QRectF r = caja_linea(ref);
        if (r.isNull() && r.topLeft().isNull()) return Enganche{};
        // Un conector de un dibujo -una tira- engancha por su lado; el borde
        // de una placa entera, por el centro de ese lado
        return trazado::enganche(r, hacia);
    };
    auto centro = [&](const QString& ref) {
        QRectF r = caja_con(ref);
        if (r.isNull()) r = en_escena(placa_de(ref));
        return r.center();
    };
    static const QColor colores[] = {QColor(0xd9, 0x48, 0x1c), QColor(0x1f, 0x77, 0xb4),
                                     QColor(0x8e, 0x44, 0xad), QColor(0x16, 0xa0, 0x85),
                                     QColor(0xc0, 0x39, 0x2b), QColor(0x2c, 0x3e, 0x50)};
    auto traza = [&](const QString& a, const QString& b, bool hilo, const QColor& col,
                     const QString& ayuda) {
        if (placa_de(a) == placa_de(b) || !capa(placa_de(a), false) || !capa(placa_de(b), false))
            return;
        const Enganche ea = punto(a, centro(b)), eb = punto(b, centro(a));
        QPointF pa = ea.p, pb = eb.p;
        if (ea.dir.isNull() || eb.dir.isNull()) return;
        const QString clave = (hilo ? QStringLiteral("hilo %1 %2") : QStringLiteral("acople %1 %2"))
                                  .arg(a, b);
        QPainterPath camino(pa);
        QVector<QPointF> puntos;
        const auto ruta = rutas_.constFind(clave);
        if (ruta != rutas_.constEnd()) {
            // Plan §37: en tramos rectos, con las esquinas redondeadas
            QVector<double> c;
            for (const double v : ruta->codos) c.push_back(v / mm);
            puntos = puntos_ruta(caja_linea(a), caja_linea(b), ruta->horizontal, c);
            pa = puntos.front();
            pb = puntos.back();
            camino = redondeada(puntos, 2.5 / mm);
        } else {
            // Una curva que sale y entra por su lado -en horizontal de una
            // tira puesta de pie, en vertical de una tumbada-: se ve de dónde
            // a dónde va aunque cruce por encima de una placa
            camino = trazado::curva(ea, eb, 10.0 / mm);
        }
        auto* it = new QGraphicsPathItem(camino);
        // Un hilo es un cable, de su color; un acople, del de su acople
        QPen lapiz(col, (hilo ? 0.9 : 0.8) / mm);
        lapiz.setJoinStyle(Qt::RoundJoin);
        lapiz.setCapStyle(Qt::RoundCap);
        it->setPen(lapiz);
        it->setOpacity(0.85);
        it->setZValue(10);
        it->setAcceptedMouseButtons(Qt::NoButton);
        it->setToolTip(ayuda);
        // Y un punto en cada extremo que no sea un pin dibujado; en el de un
        // conector, derecho o acodado, un círculo alrededor del punto donde
        // llega el cable, que se sigue viendo
        for (const auto& [p, ref] : {std::make_pair(pa, a), std::make_pair(pb, b)}) {
            if (al_centro(ref)) {
                // Del mismo tamaño en todos los pines: 1,2 mm de radio, que
                // abarca un pin de 1,6 mm y cabe en el paso de 2,54. No sale
                // de la caja del pin, que en un dibujo puede ser el pin con su
                // patilla -un grupo de 5 mm- y daba círculos enormes
                const double r = 1.2 / mm;
                auto* o = new QGraphicsEllipseItem(QRectF(p.x() - r, p.y() - r, 2 * r, 2 * r), it);
                o->setPen(QPen(col, (hilo ? 0.5 : 0.45) / mm));
                o->setBrush(Qt::NoBrush);
                o->setData(0, QStringLiteral("circulo"));
                o->setAcceptedMouseButtons(Qt::NoButton);
                continue;
            }
            if (pin_dibujado(ref)) continue;
            const double r = 1.3 / mm;
            auto* d = new QGraphicsEllipseItem(QRectF(p.x() - r, p.y() - r, 2 * r, 2 * r), it);
            d->setBrush(col);
            d->setPen(Qt::NoPen);
            d->setAcceptedMouseButtons(Qt::NoButton);
        }
        scene()->addItem(it);
        Linea l{a, b, hilo, pa, pb, it};
        l.clave = clave;
        l.color = col;
        l.recta = !puntos.isEmpty();
        l.puntos = puntos;
        lineas_.push_back(l);
    };
    for (int k = 0; k < placa_.acoples.size(); ++k) {
        const AcopleGui& ac = placa_.acoples[k];
        const QColor col = colores[k % 6];
        QString como = ac.espejo ? tr(" (en espejo)")
                     : ac.conectores.size() > 2 ? tr(" (en pila)") : QString();
        if (ac.giro) como += tr(", girado 180°");
        if (!ac.primer_pin.isEmpty()) como += tr(", desde el pin %1 de %2").arg(ac.primer_pin, ac.grande);
        for (int i = 0; i + 1 < ac.conectores.size(); ++i)
            traza(ac.conectores[i], ac.conectores[i + 1], false, col,
                  QStringLiteral("%1 ⇄ %2").arg(ac.conectores[i], ac.conectores[i + 1]) + como);
    }
    for (int k = 0; k < placa_.hilos.size(); ++k) {
        const HiloGui& h = placa_.hilos[k];
        traza(h.a, h.b, true, color_de_hilo(h.a, h.b, k), tr("hilo %1 - %2").arg(h.a, h.b));
    }
    aplica_lineas();
}

// -----------------------------------------------------------------------------
// Plan §37: los colores de los hilos y el enrutado
// -----------------------------------------------------------------------------
QColor VistaPlaca::color_de_hilo(const QString& a, const QString& b, int k)
{
    // Lo que hay detrás de la placa y del conector: «S/P1.GND» -> «GND»
    auto nombre = [](const QString& r) {
        QString n = r.mid(r.indexOf(QLatin1Char('/')) + 1).toUpper();
        const int p = n.lastIndexOf(QLatin1Char('.'));
        return p >= 0 ? n.mid(p + 1) : n;
    };
    auto es = [&](const QStringList& l) {
        for (const QString& n : {nombre(a), nombre(b)})
            for (const QString& x : l)
                if (n == x || n.startsWith(x)) return true;
        return false;
    };
    if (es({QStringLiteral("GND"), QStringLiteral("VSS"), QStringLiteral("MASA"),
            QStringLiteral("AGND")}))
        return QColor(0x26, 0x26, 0x26);
    if (es({QStringLiteral("VCC"), QStringLiteral("VDD"), QStringLiteral("+"),
            QStringLiteral("5V"), QStringLiteral("3V3"), QStringLiteral("U5V"),
            QStringLiteral("E5V"), QStringLiteral("VIN"), QStringLiteral("IOREF")}))
        return QColor(0xd3, 0x2f, 0x2f);
    // Ni rojo ni negro: que no se confundan con las de arriba
    static const QColor paleta[] = {
        QColor(0x1f, 0x77, 0xb4), QColor(0xf5, 0x7c, 0x00), QColor(0x2c, 0xa0, 0x2c),
        QColor(0x8e, 0x44, 0xad), QColor(0x17, 0xbe, 0xcf), QColor(0x8c, 0x56, 0x4b),
        QColor(0xe3, 0x77, 0xc2), QColor(0xb5, 0xa3, 0x00), QColor(0x16, 0xa0, 0x85),
        QColor(0x34, 0x49, 0x5e)};
    return paleta[k % 10];
}

QStringList VistaPlaca::claves_lineas() const
{
    QStringList l;
    for (const AcopleGui& ac : placa_.acoples)
        for (int i = 0; i + 1 < ac.conectores.size(); ++i)
            l << QStringLiteral("acople %1 %2").arg(ac.conectores[i], ac.conectores[i + 1]);
    for (const HiloGui& h : placa_.hilos) l << QStringLiteral("hilo %1 %2").arg(h.a, h.b);
    return l;
}

void VistaPlaca::pon_ruta(const QString& clave, const Ruta& r)
{
    rutas_.insert(clave, r);
    traza_lineas();
    emit disposicion_cambiada();
}

void VistaPlaca::enruta(const QString& clave)
{
    for (const Linea& l : std::as_const(lineas_)) {
        if (l.clave != clave) continue;
        // Desde la curva: sale por donde salía, y el codo a mitad de camino
        Ruta r;
        const double mm = mm_escena();
        if (l.recta) {
            r.horizontal = rutas_.value(clave).horizontal;
        } else {
            r.horizontal = trazado::eje_de_curva(l.item->path(), l.pa);
        }
        r.codos = {std::round(trazado::codo_medio(l.pa, l.pb, r.horizontal) * mm)};
        pon_ruta(clave, r);
        return;
    }
}

void VistaPlaca::desenruta(const QString& clave)
{
    if (!rutas_.remove(clave)) return;
    traza_lineas();
    emit disposicion_cambiada();
}

void VistaPlaca::anade_codo(const QString& clave, const QPointF& s)
{
    for (const Linea& l : std::as_const(lineas_)) {
        if (l.clave != clave || !l.recta || l.puntos.size() < 2) continue;
        // En el tramo más cercano, en su punto más cercano: dos puntos
        // iguales, un tramo de largo cero entre las dos mitades
        Ruta r = rutas_.value(clave);
        const double mm = mm_escena();
        r.codos.clear();
        for (const double v : trazado::con_codo(l.puntos, s, r.horizontal))
            r.codos.push_back(std::round(v * mm * 10) / 10);
        pon_ruta(clave, r);
        return;
    }
}

void VistaPlaca::mueve_tramo(const QString& clave, int tramo, double mm)
{
    auto it = rutas_.find(clave);
    if (it == rutas_.end() || tramo < 1 || tramo > it->codos.size()) return;
    it->codos[tramo - 1] = mm;
    traza_lineas();
    emit disposicion_cambiada();
}

void VistaPlaca::restablece_lineas()
{
    if (rutas_.isEmpty()) return;
    rutas_.clear();
    traza_lineas();
    emit disposicion_cambiada();
}

int VistaPlaca::linea_en(const QPoint& p, int* tramo) const
{
    const QPointF s = mapToScene(p);
    const double tol = 5.0 / std::max(transform().m11(), 1e-9);     // 5 píxeles
    for (int i = lineas_.size() - 1; i >= 0; --i) {
        const Linea& l = lineas_[i];
        if (!l.item->isVisible()) continue;
        if (l.recta) {
            const int k = trazado::tramo_en(l.puntos, s, tol);
            if (k >= 0) {
                if (tramo) *tramo = k;
                return i;
            }
            continue;
        }
        if (trazado::toca(l.item->path(), s, tol)) {
            if (tramo) *tramo = -1;
            return i;
        }
    }
    return -1;
}

void VistaPlaca::menu_linea(int i, const QPointF& s, const QPoint& donde)
{
    const Linea l = lineas_[i];
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("linea:%1").arg(l.clave));
    menu->addSection(l.item->toolTip());
    const QString clave = l.clave;
    if (!l.recta) {
        QAction* a = menu->addAction(tr("En tramos rectos"));
        a->setObjectName(QStringLiteral("enruta"));
        connect(a, &QAction::triggered, this, [this, clave] { enruta(clave); });
    } else {
        QAction* c = menu->addAction(tr("Un codo aqui"));
        c->setObjectName(QStringLiteral("codo"));
        connect(c, &QAction::triggered, this, [this, clave, s] { anade_codo(clave, s); });
        QAction* r = menu->addAction(tr("Solo un codo, a mitad de camino"));
        r->setObjectName(QStringLiteral("enruta"));
        connect(r, &QAction::triggered, this, [this, clave] { enruta(clave); });
        QAction* d = menu->addAction(tr("Otra vez en curva"));
        d->setObjectName(QStringLiteral("desenruta"));
        connect(d, &QAction::triggered, this, [this, clave] { desenruta(clave); });
    }
    abre_menu(menu, donde);
}

// Plan §33: cada línea, visible si se ven las de alguna de sus dos placas
void VistaPlaca::aplica_lineas()
{
    auto placa_de = [](const QString& r) {
        const int b = r.indexOf(QLatin1Char('/'));
        return b > 0 ? r.left(b) : QString();
    };
    for (const Linea& l : std::as_const(lineas_))
        l.item->setVisible(con_lineas_.contains(placa_de(l.a)) ||
                           con_lineas_.contains(placa_de(l.b)));
}

void VistaPlaca::muestra_lineas(const QString& placa_id, bool si)
{
    if (si) con_lineas_.insert(placa_id);
    else con_lineas_.remove(placa_id);
    aplica_lineas();
}

// -----------------------------------------------------------------------------
// Fase 2: qué efecto lleva cada pieza dibujada, sin conocer su tipo, y lo que
// se le pone encima. Todo nace apagado: lo enciende la primera muestra.
void VistaPlaca::prepara(Capa& cp)
{
    const QRectF lienzo = cp.lienzo;
    const double grosor = std::max(lienzo.width(), lienzo.height()) / 300.0;
    for (const EnlaceDibujo& e : cp.informe.enlaces) {
        const PiezaGui& pz = placa_.piezas[e.pieza];
        Viva w;
        w.capa = &cp;
        w.pieza = e.pieza;
        w.item = vivos_.value(e.pieza);
        w.caja = e.caja;
        w.ayuda = w.item->toolTip();
        bool boton = false;
        for (const MandoGui& m : pz.mandos) {
            if (m.tipo == QLatin1String("boton")) boton = true;
            w.mandos.push_back(m);
            w.valor.push_back(float(m.valor));
            w.dedo.push_back(0);
            w.fijo.push_back(0);
            w.enviado.push_back(0);
        }
        // La ayuda dice qué hace el ratón
        if (!w.mandos.isEmpty()) {
            const MandoGui& m = w.mandos[0];
            const QString como =
                m.tipo == QLatin1String("interruptor") ? QObject::tr("clic: cambia %1")
              : m.tipo == QLatin1String("continuo") || m.tipo == QLatin1String("discreto")
                    ? QObject::tr("clic o rueda: %1")
                    : QObject::tr("clic: %1 · Ctrl+clic: lo deja hundido");
            w.ayuda += QLatin1Char('\n') + como.arg(m.nombre) +
                       QObject::tr(" · boton derecho: todos sus mandos");
            w.item->setToolTip(w.ayuda);
        }
        bool alarmas = false;
        QVector<const ObservableGui*> rotulos;
        // Los canales de color: un 0/1 con color, y su intensidad, el primero
        // con unidad del mismo color
        for (const ObservableGui& o : pz.observables) {
            if (o.alarma || !es_01(o) || !QColor(o.color).isValid()) continue;
            Viva::Canal k;
            k.o01 = o.id_obs;
            k.color = QColor(o.color);
            for (const ObservableGui& x : pz.observables)
                if (!x.alarma && !es_01(x) && !x.unidad.isEmpty() && x.max != x.min &&
                    QColor(x.color).isValid() && QColor(x.color) == k.color) {
                    k.intensidad = x.id_obs;
                    k.i_max = std::max(std::abs(x.min), std::abs(x.max));
                    break;
                }
            w.canales.push_back(k);
        }
        for (const ObservableGui& o : pz.observables) {
            decl_.insert(quint16(o.id_obs), o);
            w.obs.push_back(quint16(o.id_obs));
            if (o.alarma) alarmas = true;
            else if (es_01(o)) { if (w.o01 < 0) w.o01 = o.id_obs; }
            else if (!o.unidad.isEmpty() && w.intensidad < 0 && o.max != o.min &&
                     (w.canales.isEmpty() || o.color.isEmpty())) {
                w.intensidad = o.id_obs;
                w.i_max = std::max(std::abs(o.min), std::abs(o.max));
            }
            if (o.interesante && !o.alarma && !es_01(o) && o.unidad != QLatin1String("nivel"))
                rotulos.push_back(&o);
        }
        // Los niveles: su elemento, <pieza>.<observable>, del de la tabla o
        // del nombre de la pieza
        for (const ObservableGui& o : pz.observables) {
            if (o.unidad != QLatin1String("nivel")) continue;
            QString el = id_de_nivel(e.elemento, o.nombre);
            if (!cp.dibujo->existe(el)) el = id_de_nivel(pz.id_local, o.nombre);
            if (!cp.dibujo->existe(el)) continue;
            Viva::Nivel n;
            n.id = quint16(o.id_obs);
            n.elemento = el;
            n.caja = cp.dibujo->caja(el);
            // Un hilo es largo y fino; lo demás, una casilla
            n.hilo = std::max(n.caja.width(), n.caja.height()) >= 4 * std::min(n.caja.width(), n.caja.height());
            n.marca = new QGraphicsRectItem(n.caja, cp.raiz);
            n.marca->setPen(Qt::NoPen);
            n.marca->setZValue(5);
            n.marca->setVisible(false);
            n.marca->setAcceptedMouseButtons(Qt::NoButton);
            n.marca->setToolTip(QStringLiteral("%1.%2").arg(pz.id_local, o.nombre));
            n.texto = new QGraphicsSimpleTextItem(QStringLiteral("X"), cp.raiz);
            QFont f = n.texto->font();
            f.setPixelSize(20);
            f.setBold(true);
            n.texto->setFont(f);
            n.texto->setZValue(6);
            n.texto->setVisible(false);
            n.texto->setAcceptedMouseButtons(Qt::NoButton);
            // El alto: el de la letra de los rótulos del dibujo en un hilo, y
            // el 70 % de la casilla
            const double alto = n.hilo ? std::max(lienzo.height() / 30.0, 4.0 * std::min(n.caja.width(), n.caja.height()))
                                       : 0.7 * n.caja.height();
            n.texto->setScale(alto / n.texto->boundingRect().height());
            w.niveles.push_back(n);
        }
        // El efecto: el de la tabla, si lo dice; si no, el de la declaración
        w.efecto = e.efecto;
        if (w.efecto == QLatin1String("giro")) {
            // El primer numérico que sugiere: posiciones enteras de min a max
            for (const ObservableGui& o : pz.observables)
                if (!o.alarma && !es_01(o) && o.max > o.min &&
                    (e.observable.isEmpty() ? o.interesante : o.nombre == e.observable)) {
                    w.giro = o.id_obs;
                    w.g_min = o.min;
                    w.g_max = o.max;
                    break;
                }
            if (w.giro < 0) {
                cp.informe.avisos << QObject::tr("%1: el efecto «giro» necesita un numérico "
                                               "que la pieza sugiera; se queda sin efecto")
                                         .arg(pz.id_local);
                w.efecto = QStringLiteral("ninguno");
            }
            // Lo que lo hace girar ya se ve -es el giro-: sin etiqueta
            rotulos.removeIf([&](const ObservableGui* o) { return o->id_obs == w.giro; });
        }
        // Una pieza con un ÁNGULO -un numérico que sugiere, en grados- gira con
        // él, si la tabla no dice otra cosa: el aspa de un servo (plan §32)
        // La tabla puede decir CUÁL (`observable=`): el rumbo de una Postura,
        // que no es el primero de sus ángulos y se mide en «grados» (S8)
        if (w.efecto == QLatin1String("angulo") && !e.observable.isEmpty()) {
            int ang = -1;
            for (const ObservableGui& o : pz.observables)
                if (o.nombre == e.observable && !o.alarma && !es_01(o)) { ang = o.id_obs; break; }
            if (ang >= 0) {
                w.giro = ang;
                rotulos.removeIf([&](const ObservableGui* o) { return o->id_obs == ang; });
            } else {
                cp.informe.avisos << QObject::tr("%1: el efecto «angulo» pide el observable «%2», "
                                               "que la pieza no tiene (o no es un numérico); se "
                                               "queda sin efecto").arg(pz.id_local, e.observable);
                w.efecto = QStringLiteral("ninguno");
            }
        } else if (w.efecto.isEmpty() || w.efecto == QLatin1String("angulo")) {
            int ang = -1;
            for (const ObservableGui& o : pz.observables)
                if (o.interesante && !o.alarma && !es_01(o) && o.unidad == QStringLiteral("°")) {
                    ang = o.id_obs;
                    break;
                }
            if (ang >= 0) {
                w.efecto = QStringLiteral("angulo");
                w.giro = ang;
                rotulos.removeIf([&](const ObservableGui* o) { return o->id_obs == ang; });
            } else if (!w.efecto.isEmpty()) {
                cp.informe.avisos << QObject::tr("%1: el efecto «angulo» necesita un numérico "
                                               "en grados que la pieza sugiera; se queda sin "
                                               "efecto").arg(pz.id_local);
                w.efecto = QStringLiteral("ninguno");
            }
        }
        // El display: los numéricos, uno por fila, escritos dentro del elemento
        if (w.efecto == QLatin1String("display")) {
            const QStringList pedidos =
                e.observable.split(QRegularExpression(QStringLiteral("\\s+")),
                                   Qt::SkipEmptyParts);
            QStringList faltan;
            if (pedidos.isEmpty()) {
                for (const ObservableGui& o : pz.observables)
                    if (o.interesante && !o.alarma && !es_01(o)) w.display.push_back(o.id_obs);
            } else {
                for (const QString& n : pedidos) {
                    int id = -1;
                    for (const ObservableGui& o : pz.observables)
                        if (o.nombre == n && !o.alarma && !es_01(o)) { id = o.id_obs; break; }
                    if (id >= 0) w.display.push_back(id);
                    else faltan << n;
                }
            }
            if (!faltan.isEmpty())
                cp.informe.avisos << QObject::tr("%1: el display pide «%2», que la pieza no "
                                               "tiene (o no son numéricos)")
                                         .arg(pz.id_local, faltan.join(QStringLiteral(", ")));
            if (w.display.isEmpty()) {
                cp.informe.avisos << QObject::tr("%1: el efecto «display» necesita numéricos "
                                               "que enseñar; se queda sin efecto")
                                         .arg(pz.id_local);
                w.efecto = QStringLiteral("ninguno");
            } else {
                for (int k = 0; k < w.display.size(); ++k) {
                    const int id = w.display[k];
                    rotulos.removeIf([&](const ObservableGui* o) { return o->id_obs == id; });
                    // Hija del elemento, como la imagen de una pantalla
                    auto* t = new QGraphicsSimpleTextItem(QStringLiteral("----"), w.item);
                    QFont f(QStringLiteral("DejaVu Sans Mono"));
                    f.setStyleHint(QFont::Monospace);
                    f.setPixelSize(20);
                    f.setBold(true);
                    t->setFont(f);
                    t->setBrush(QColor(0xff, 0x45, 0x2a));
                    t->setAcceptedMouseButtons(Qt::NoButton);
                    w.cifras.push_back(t);
                }
            }
        }
        // El desplazamiento: cada numérico, con su vector. También una pantalla
        // que lo pide -observable= y vector=-: la imagen de la pieza
        // mecanizada de una fresadora va con la mesa, que se mueve en Y
        const bool pantalla_que_va = w.efecto == QLatin1String("pantalla") &&
                                     !e.observable.trimmed().isEmpty();
        if (w.efecto == QLatin1String("desplaza") || pantalla_que_va) {
            const QStringList pedidos =
                e.observable.split(QRegularExpression(QStringLiteral("\\s+")),
                                   Qt::SkipEmptyParts);
            const QStringList nums =
                e.vector.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            QVector<double> v;
            bool ok = true;
            for (const QString& n : nums) {
                bool b = false;
                v.push_back(n.toDouble(&b));
                ok = ok && b && std::isfinite(v.back());
            }
            QStringList faltan;
            for (const QString& n : pedidos) {
                int id = -1;
                for (const ObservableGui& o : pz.observables)
                    if (o.nombre == n && !o.alarma && !es_01(o)) { id = o.id_obs; break; }
                if (id >= 0) w.desplaza.push_back(id);
                else faltan << n;
            }
            if (!faltan.isEmpty())
                cp.informe.avisos << QObject::tr("%1: «desplaza» pide «%2», que la pieza no "
                                               "tiene (o no son numéricos)")
                                         .arg(pz.id_local, faltan.join(QStringLiteral(", ")));
            if (pedidos.isEmpty() || !faltan.isEmpty() || !ok ||
                v.size() != 2 * pedidos.size()) {
                if (faltan.isEmpty())
                    cp.informe.avisos << QObject::tr("%1: el efecto «desplaza» necesita "
                                                   "observable= y vector=, dos números por "
                                                   "observable; se queda sin efecto")
                                             .arg(pz.id_local);
                w.desplaza.clear();
                if (!pantalla_que_va) w.efecto = QStringLiteral("ninguno");
            } else {
                for (int k = 0; k < w.desplaza.size(); ++k) {
                    w.vectores.push_back(QPointF(v[2 * k], v[2 * k + 1]));
                    const int id = w.desplaza[k];
                    rotulos.removeIf([&](const ObservableGui* o) { return o->id_obs == id; });
                }
            }
        }
        // Una pieza que enseña una imagen la enseña, si la tabla no dice otra cosa
        if (w.efecto.isEmpty() && !pz.imagenes.isEmpty()) w.efecto = QStringLiteral("pantalla");
        if (w.efecto == QLatin1String("pantalla") && pz.imagenes.isEmpty()) {
            cp.informe.avisos << QObject::tr("%1: el efecto «pantalla» necesita una imagen, y "
                                           "la pieza no enseña ninguna; se queda sin efecto")
                                     .arg(pz.id_local);
            w.efecto = QStringLiteral("ninguno");
        }
        if (w.efecto.isEmpty() || (w.efecto != QLatin1String("brillo") &&
                                   w.efecto != QLatin1String("hundido") &&
                                   w.efecto != QLatin1String("giro") &&
                                   w.efecto != QLatin1String("pantalla") &&
                                   w.efecto != QLatin1String("angulo") &&
                                   w.efecto != QLatin1String("display") &&
                                   w.efecto != QLatin1String("desplaza") &&
                                   w.efecto != QLatin1String("ninguno"))) {
            if (!e.efecto.isEmpty())
                cp.informe.avisos << QObject::tr("%1: el efecto «%2» no existe; se usa el que "
                                               "toca").arg(pz.id_local, e.efecto);
            w.efecto = w.o01 < 0 ? QStringLiteral("ninguno")
                     : boton     ? QStringLiteral("hundido")
                                 : QStringLiteral("brillo");
        }
        if (w.efecto == QLatin1String("brillo")) {
            w.color = color_de(cp.dibujo->renderer(), e.elemento);
            // Un halo redondo, tres veces más ancho que el elemento, del color
            // de este -o de la mezcla de sus canales- y más claro en el centro
            const double r = std::max(w.caja.width(), w.caja.height()) * 1.5;
            const QPointF c = w.caja.center();
            w.halo = new QGraphicsEllipseItem(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r),
                                              cp.raiz);
            w.color_halo = w.color;
            w.halo->setBrush(degradado(c, r, w.color));
            w.halo->setPen(Qt::NoPen);
            w.halo->setOpacity(0);
            w.halo->setZValue(2);
            w.halo->setAcceptedMouseButtons(Qt::NoButton);
        } else if (w.efecto == QLatin1String("hundido") || w.efecto == QLatin1String("giro") ||
                   w.efecto == QLatin1String("angulo")) {
            w.item->setTransformOriginPoint(w.item->boundingRect().center());
        } else if (w.efecto == QLatin1String("pantalla")) {
            // Hija del elemento: va con él, con las transformaciones de sus
            // grupos, y se pinta encima. Escondida hasta la primera imagen.
            const ImagenGui& im = pz.imagenes[0];
            w.imagen = im.id_obs;
            w.pixmap = new QGraphicsPixmapItem(w.item);
            w.pixmap->setTransformationMode(Qt::FastTransformation);
            w.pixmap->setVisible(false);
            w.pixmap->setAcceptedMouseButtons(Qt::NoButton);
            w.ayuda += QObject::tr("\n%1: %2x%3 pixeles").arg(im.nombre).arg(im.ancho).arg(im.alto);
            w.item->setToolTip(w.ayuda);
        }
        if (alarmas) {
            const double m = grosor * 2;
            w.contorno = new QGraphicsRectItem(w.caja.adjusted(-m, -m, m, m), cp.raiz);
            w.contorno->setPen(QPen(QColor(0xc6, 0x28, 0x28), grosor * 1.5));
            w.contorno->setBrush(Qt::NoBrush);
            w.contorno->setZValue(3);
            w.contorno->setVisible(false);
            w.contorno->setAcceptedMouseButtons(Qt::NoButton);
        }
        // Las etiquetas, una debajo de otra, bajo el elemento; de un alto que
        // se lea al tamaño de la placa entera
        double y = grosor;
        const double alto = std::max(lienzo.height() / 40.0, w.caja.height() * 0.3);
        for (const ObservableGui* o : rotulos) {
            auto* t = new QGraphicsSimpleTextItem(QStringLiteral("—"), cp.raiz);
            QFont f = t->font();
            f.setPixelSize(20);
            f.setBold(true);
            t->setFont(f);
            t->setBrush(QColor(0x20, 0x20, 0x20));
            const double k = alto / t->boundingRect().height();
            t->setScale(k);
            t->setZValue(4);
            // Dónde va: centrada bajo su pieza, a `y` de ella (plan §34)
            t->setData(1, w.caja);
            t->setData(2, y);
            t->setAcceptedMouseButtons(Qt::NoButton);
            coloca_etiqueta(t);
            etiquetas_.insert(quint16(o->id_obs), t);
            y += alto;
        }
        for (int k = 0; k < w.cifras.size(); ++k) coloca_cifras(w, k);
        vivas_.push_back(w);
    }
    reindexa();
}

// El texto de una fila de un display: cuatro cifras, con su unidad; los mA
// que pasan de 1000, en A. Las cifras salen de la escala que declara el
// observable, como en un aparato, que no cambia de decimales a cada lectura.
// Una COTA -en mm, la posicion de un carro de una fresadora- lleva su signo
// siempre y una cifra mas: +123.45 mm, como el display de un control numerico
QString VistaPlaca::texto_display(const ObservableGui& o, float valor)
{
    if (o.unidad == QLatin1String("mm")) {
        const double m = std::max(std::abs(o.min), std::abs(o.max));
        int dec = 4;
        if (m >= 1.0) dec = std::clamp(4 - int(std::floor(std::log10(m))), 0, 4);
        QString t = QString::number(double(valor), 'f', dec);
        if (!t.startsWith(QLatin1Char('-'))) t.prepend(QLatin1Char('+'));
        return t + QStringLiteral(" mm");
    }
    double v = double(valor), m = std::max(std::abs(o.min), std::abs(o.max));
    QString u = o.unidad;
    if (u == QLatin1String("mA") && m >= 1000.0) {
        v /= 1000.0;
        m /= 1000.0;
        u = QStringLiteral("A");
    }
    int dec = 3;
    if (m >= 1.0) dec = std::clamp(3 - int(std::floor(std::log10(m))), 0, 3);
    QString t = QString::number(v, 'f', dec);
    if (!u.isEmpty()) t += QLatin1Char(' ') + u;
    return t;
}

// Una fila del display: su texto, de un alto del 70 % de la fila -o lo que
// quepa de ancho-, pegado a la derecha, en la caja del elemento
void VistaPlaca::coloca_cifras(Viva& w, int fila)
{
    QGraphicsSimpleTextItem* t = w.cifras.value(fila, nullptr);
    if (!t || w.display.isEmpty()) return;
    const QRectF caja = w.item->boundingRect();
    const double alto = caja.height() / w.display.size();
    const QRectF b = t->boundingRect();
    if (b.isEmpty()) return;
    const double k = std::min(0.7 * alto / b.height(), 0.9 * caja.width() / b.width());
    t->setScale(k);
    t->setPos(caja.right() - 0.05 * caja.width() - b.width() * k,
              caja.top() + fila * alto + (alto - b.height() * k) / 2);
}

// Plan §34: una etiqueta, DERECHA y centrada bajo su pieza en la escena,
// aunque la placa esté girada. Va colgada de la placa -se mueve y se escala
// con ella- y se le quita el giro de la placa: gira sobre el centro de su lado
// de arriba, que es el punto que se pone en su sitio.
void VistaPlaca::coloca_etiqueta(QGraphicsSimpleTextItem* t) const
{
    QGraphicsItem* raiz = t->parentItem();
    if (!raiz) return;
    // La escala que ha puesto la persona se le quita: una placa al doble no
    // lleva las etiquetas al doble (plan §35)
    const double k = raiz->data(2).isValid() ? raiz->data(2).toDouble() : 1.0;
    if (!t->data(3).isValid()) t->setData(3, t->scale());
    t->setScale(t->data(3).toDouble() / k);
    const QRectF caja = raiz->mapRectToScene(t->data(1).toRectF());
    const QPointF bajo(caja.center().x(),
                       caja.bottom() + t->data(2).toDouble() * raiz->scale() / k);
    const QPointF o(t->boundingRect().width() / 2, 0);
    t->setTransformOriginPoint(o);
    t->setRotation(-raiz->rotation());
    t->setPos(raiz->mapFromScene(bajo) - o);
}

// Los índices de pieza y de observable a su viva, después de poner o quitar
// una capa
void VistaPlaca::reindexa()
{
    viva_de_.clear();
    obs_de_.clear();
    img_de_.clear();
    for (int i = 0; i < vivas_.size(); ++i) {
        viva_de_.insert(vivas_[i].pieza, i);
        if (vivas_[i].imagen >= 0) img_de_.insert(quint16(vivas_[i].imagen), i);
        for (quint16 id : vivas_[i].obs) obs_de_.insert(id, i);
    }
}

void VistaPlaca::pon_valor(quint16 id_obs, float valor)
{
    const auto it = obs_de_.constFind(id_obs);
    if (it == obs_de_.constEnd()) return;
    Viva& w = vivas_[*it];
    const auto ant = w.valores.constFind(id_obs);
    if (ant != w.valores.constEnd() && *ant == valor) return;   // nada que hacer
    w.valores.insert(id_obs, valor);
    if (QGraphicsSimpleTextItem* t = etiquetas_.value(id_obs, nullptr)) {
        const QString s = Panel::texto_de(decl_.value(id_obs), valor);
        if (t->text() != s) {
            t->setText(s);
            coloca_etiqueta(t);
        }
    }
    for (Viva::Nivel& n : w.niveles)
        if (n.id == id_obs) pinta_nivel(n, valor);
    const int fila = w.display.indexOf(int(id_obs));
    if (fila >= 0) {
        QGraphicsSimpleTextItem* t = w.cifras[fila];
        const QString s = texto_display(decl_.value(id_obs), valor);
        if (t->text() != s) {
            t->setText(s);
            coloca_cifras(w, fila);
        }
    }
    repinta(w);
}

// Plan §43: el ojo ve el brillo de un LED en escala logarítmica -cada vez
// que la corriente se multiplica por diez, un escalón parecido-, y un LED
// moderno a 1 mA se ve bien. Con una escala lineal o de raíz hasta los 25 mA
// de un pin, la barra azul a 3,3 V -0,15 mA- parecía apagada
double VistaPlaca::opacidad_brillo(double i, double i_max)
{
    if (!(i_max > 0) || !std::isfinite(i)) return 1.0;
    const double lo = i_max / 2500.0, hi = i_max / 12.5;
    if (i <= lo) return 0.3;
    if (i >= hi) return 1.0;
    return 0.3 + 0.7 * std::log(i / lo) / std::log(hi / lo);
}

void VistaPlaca::repinta(Viva& w)
{
    const float sin_valor = 0.f;
    // El brillo: apagado, nada; encendido, según la intensidad
    if (w.halo && !w.canales.isEmpty()) {
        // Los canales se suman, cada uno con su brillo, y el resultado se
        // lleva al tope: rojo y verde, amarillo; los tres, blanco. El halo
        // brilla como el más brillante
        double op = 0, rr = 0, gg = 0, bb = 0;
        for (const Viva::Canal& k : std::as_const(w.canales)) {
            if (w.valores.value(quint16(k.o01), sin_valor) < 0.5f) continue;
            double o = 1;
            if (k.intensidad >= 0 && w.valores.contains(quint16(k.intensidad)))
                o = opacidad_brillo(std::abs(double(w.valores.value(quint16(k.intensidad)))),
                                    k.i_max);
            op = std::max(op, o);
            rr += k.color.redF() * o;
            gg += k.color.greenF() * o;
            bb += k.color.blueF() * o;
        }
        const double m = std::max({rr, gg, bb});
        if (m > 0) {
            const QColor c = QColor::fromRgbF(float(rr / m), float(gg / m), float(bb / m));
            w.color = c;
            if (c != w.color_halo) {
                w.color_halo = c;
                const QRectF e = w.halo->rect();
                w.halo->setBrush(degradado(e.center(), e.width() / 2, c));
            }
        }
        if (w.halo->opacity() != op) w.halo->setOpacity(op);
    } else if (w.halo) {
        double op = 0;
        if (w.o01 >= 0 && w.valores.value(quint16(w.o01), sin_valor) >= 0.5f) {
            op = 1;
            if (w.intensidad >= 0 && w.valores.contains(quint16(w.intensidad))) {
                const double i = std::abs(double(w.valores.value(quint16(w.intensidad))));
                op = opacidad_brillo(i, w.i_max);
            }
        }
        if (w.halo->opacity() != op) w.halo->setOpacity(op);
    }
    // La tapa hundida: lo dice la muestra o, sin esperarla, el ratón
    if (w.efecto == QLatin1String("hundido")) {
        w.hundido_obs = w.o01 >= 0 && w.valores.value(quint16(w.o01), sin_valor) >= 0.5f;
        bool mano = false;
        if (!w.mandos.isEmpty() && w.mandos[0].tipo == QLatin1String("boton"))
            mano = w.dedo[0] || w.fijo[0];
        const bool h = w.hundido_obs || mano;
        if (h != w.hundido) {
            w.hundido = h;
            w.item->setScale(h ? 0.88 : 1.0);
            w.item->setOpacity(h ? 0.8 : 1.0);
        }
    }
    // El ángulo: los grados, tal cual, a la derecha los positivos
    if (w.efecto == QLatin1String("angulo")) {
        if (w.giro >= 0 && w.valores.contains(quint16(w.giro))) {
            const double ang = double(w.valores.value(quint16(w.giro)));
            if (std::isfinite(ang) && w.item->rotation() != ang) w.item->setRotation(ang);
        }
    }
    // El giro: la posición, en vueltas de max - min + 1
    else if (w.giro >= 0 && w.valores.contains(quint16(w.giro))) {
        const double v = std::clamp(double(w.valores.value(quint16(w.giro))), w.g_min, w.g_max);
        const double ang = 360.0 * (v - w.g_min) / (w.g_max - w.g_min + 1.0);
        if (w.item->rotation() != ang) w.item->setRotation(ang);
    }
    // El desplazamiento: la suma de cada numérico por su vector. Con el
    // elemento van su halo y su contorno
    if (!w.desplaza.isEmpty()) {
        QPointF d(0, 0);
        bool todos = true;
        for (int k = 0; k < w.desplaza.size(); ++k) {
            const quint16 id = quint16(w.desplaza[k]);
            if (!w.valores.contains(id)) { todos = false; continue; }
            const double x = double(w.valores.value(id));
            if (std::isfinite(x)) d += w.vectores[k] * x;
        }
        if (todos && w.item->pos() != d) {
            w.item->setPos(d);
            if (w.halo) w.halo->setPos(d);
            if (w.contorno) w.contorno->setPos(d);
        }
    }
    // La alarma
    bool alarma = false;
    for (auto it = w.valores.constBegin(); it != w.valores.constEnd(); ++it)
        if (Panel::en_alarma(decl_.value(it.key()), it.value())) alarma = true;
    if (w.contorno && alarma != w.alarma) {
        w.alarma = alarma;
        bool alguna = false;
        for (const Viva& x : std::as_const(vivas_)) alguna = alguna || x.alarma;
        if (alarma) {
            // Se ve al momento, y desde ahí parpadea
            w.contorno->setVisible(true);
            if (!parpadeo_.isActive()) {
                fase_ = true;
                parpadeo_.start();
            }
        } else {
            w.contorno->setVisible(false);
        }
        if (!alguna) parpadeo_.stop();
    }
    // La ayuda: todos sus valores
    QStringList l{w.ayuda};
    for (const quint16 id : w.obs) {
        const ObservableGui o = decl_.value(id);
        const auto v = w.valores.constFind(id);
        l << QStringLiteral("%1: %2").arg(o.nombre, v == w.valores.constEnd()
                                                        ? QStringLiteral("—")
                                                        : Panel::texto_de(o, *v));
    }
    const QString a = l.join(QLatin1Char('\n'));
    if (w.item->toolTip() != a) w.item->setToolTip(a);
}

QString VistaPlaca::texto_de_nivel(float v)
{
    switch (int(std::lround(v))) {
    case 0: return QStringLiteral("0");
    case 1: return QStringLiteral("1");
    case 3: return QStringLiteral("Z");
    case 4: return QString(QChar(0x2248));     // ≈, conmutando
    default: return QStringLiteral("X");
    }
}

QColor VistaPlaca::color_de_nivel(float v)
{
    switch (int(std::lround(v))) {
    case 0: return QColor(0x15, 0x65, 0xc0);   // azul
    case 1: return QColor(0x2e, 0x7d, 0x32);   // verde
    case 3: return QColor(0x9e, 0x9e, 0x9e);   // gris: suelto
    case 4: return QColor(0xef, 0x8f, 0x00);   // ámbar: conmutando
    default: return QColor(0xc6, 0x28, 0x28);  // rojo: X
    }
}

QString VistaPlaca::id_de_nivel(const QString& elemento, const QString& observable)
{
    QString o;
    for (const QChar c : observable) {
        if (c == QLatin1Char('\'')) o += QLatin1Char('p');
        else if (c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-')) o += c;
        else o += QLatin1Char('_');
    }
    return elemento + QLatin1Char('.') + o;
}

void VistaPlaca::pinta_nivel(Viva::Nivel& n, float v)
{
    const QColor c = color_de_nivel(v);
    n.marca->setBrush(c);
    n.marca->setVisible(true);
    n.texto->setText(texto_de_nivel(v));
    n.texto->setBrush(n.hilo ? c : QColor(Qt::white));
    const QRectF b = n.texto->boundingRect();
    const double k = n.texto->scale();
    // Un hilo: el valor ENCIMA, centrado; una casilla: DENTRO
    const double x = n.caja.center().x() - b.width() * k / 2;
    const double y = n.hilo ? n.caja.top() - b.height() * k
                            : n.caja.center().y() - b.height() * k / 2;
    n.texto->setPos(x, y);
    n.texto->setVisible(true);
}

int VistaPlaca::niveles(const QString& placa_id, bool todas) const
{
    int k = 0;
    for (const Viva& w : vivas_)
        if (todas || w.capa->placa_id == placa_id) k += int(w.niveles.size());
    return k;
}

QGraphicsRectItem* VistaPlaca::marca_nivel(quint16 id_obs) const
{
    for (const Viva& w : vivas_)
        for (const Viva::Nivel& n : w.niveles)
            if (n.id == id_obs) return n.marca;
    return nullptr;
}

QGraphicsSimpleTextItem* VistaPlaca::texto_nivel(quint16 id_obs) const
{
    for (const Viva& w : vivas_)
        for (const Viva::Nivel& n : w.niveles)
            if (n.id == id_obs) return n.texto;
    return nullptr;
}

void VistaPlaca::parpadea()
{
    fase_ = !fase_;
    for (const Viva& w : std::as_const(vivas_))
        if (w.contorno && w.alarma) w.contorno->setVisible(fase_);
}

QVector<quint16> VistaPlaca::observados() const
{
    QVector<quint16> l;
    for (const Viva& w : vivas_) {
        l += w.obs;
        if (w.imagen >= 0) l.push_back(quint16(w.imagen));
    }
    return l;
}

// La imagen, encima del elemento y llenando su caja. Girada un cuarto de vuelta
// a la izquierda si el elemento y la imagen no van en la misma postura.
void VistaPlaca::pon_imagen(quint16 id_obs, int ancho, int alto, const QByteArray& rgb,
                            float brillo)
{
    const auto it = img_de_.constFind(id_obs);
    if (it == img_de_.constEnd()) return;
    Viva& w = vivas_[*it];
    if (!w.pixmap) return;
    QImage im = Panel::imagen_de(ancho, alto, rgb, brillo);
    if (im.isNull()) return;
    const QRectF r = w.item->boundingRect();
    if ((r.width() > r.height()) != (im.width() > im.height()) && r.width() != r.height())
        im = im.transformed(QTransform().rotate(-90));
    w.pixmap->setPixmap(QPixmap::fromImage(im));
    w.pixmap->setTransform(QTransform::fromScale(r.width() / im.width(), r.height() / im.height()) *
                           QTransform::fromTranslate(r.x(), r.y()));
    w.pixmap->setVisible(true);
}

QGraphicsPixmapItem* VistaPlaca::pantalla(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? nullptr : vivas_[i].pixmap;
}

QString VistaPlaca::efecto(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? QString() : vivas_[i].efecto;
}

QGraphicsEllipseItem* VistaPlaca::halo(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? nullptr : vivas_[i].halo;
}

QGraphicsRectItem* VistaPlaca::contorno(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? nullptr : vivas_[i].contorno;
}

QColor VistaPlaca::color(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? QColor() : vivas_[i].color;
}

void VistaPlaca::encaja()
{
    if (!scene() || !ajustada_) return;
    // Plan §35: con un lienzo fijo, se ve el lienzo; si no, todo
    QRectF r = scene()->sceneRect();
    if (lienzo_fijo_ && hoja_) r = hoja_->rect();
    fitInView(r, Qt::KeepAspectRatio);
}

// -----------------------------------------------------------------------------
// Plan §35: la escala, el lienzo y el zoom
// -----------------------------------------------------------------------------
const QVector<double>& VistaPlaca::escalas()
{
    static const QVector<double> l = {0.25, 0.33, 0.5, 0.67, 0.75, 1.0,
                                      1.25, 1.5, 2.0, 3.0, 4.0};
    return l;
}

void VistaPlaca::escala_placa(const QString& placa_id, double k)
{
    const Capa* c = capa(placa_id, false);
    if (!c || !(k > 0)) return;
    k = std::clamp(k, escalas().front(), escalas().back());
    congela();
    Ajuste& a = ajustes_[placa_id];
    if (a.escala == k) return;
    // Sobre su centro
    const QRectF r = c->raiz->mapRectToScene(c->lienzo);
    const QSizeF t = r.size() * (k / a.escala);
    a.escala = k;
    a.pos_mm = (r.center() - QPointF(t.width(), t.height()) / 2) * mm_escena();
    hay_sel_ = true;
    sel_ = placa_id;
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::escala_pasos(const QString& placa_id, int pasos)
{
    const QVector<double>& l = escalas();
    const double k = ajustes_.value(placa_id).escala;
    // La de la lista más cercana a la de ahora, y desde ella
    int i = 0;
    for (int j = 1; j < l.size(); ++j)
        if (std::abs(l[j] - k) < std::abs(l[i] - k)) i = j;
    escala_placa(placa_id, l[std::clamp(i + pasos, 0, int(l.size()) - 1)]);
}

QRectF VistaPlaca::caja_placas() const
{
    QRectF todo;
    for (const auto& c : capas_) {
        const QRectF r = c->raiz->mapRectToScene(c->lienzo);
        todo = todo.isNull() ? r : todo.united(r);
    }
    const double mm = mm_escena();
    return QRectF(todo.topLeft() * mm, todo.size() * mm);
}

QRectF VistaPlaca::lienzo() const
{
    if (lienzo_fijo_) return lienzo_mm_;
    const QRectF r = scene() ? scene()->sceneRect() : QRectF();
    const double mm = mm_escena();
    return QRectF(r.topLeft() * mm, r.size() * mm);
}

void VistaPlaca::pon_lienzo(const QRectF& mm)
{
    if (mm.width() <= 0 || mm.height() <= 0) return;
    if (lienzo_fijo_ && lienzo_mm_ == mm) return;
    lienzo_fijo_ = true;
    lienzo_mm_ = mm;
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::lienzo_automatico()
{
    if (!lienzo_fijo_) return;
    lienzo_fijo_ = false;
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::zoom(double factor, const QPoint& centro)
{
    if (!(factor > 0)) return;
    // Alrededor del punto: lo que hay bajo el ratón se queda bajo el ratón
    const QPointF antes = mapToScene(centro);
    if (ajustada_) {
        ajustada_ = false;
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        emit ajuste_vista(false);
    }
    scale(factor, factor);
    const QPointF despues = mapToScene(centro);
    const QPointF d = despues - antes;
    centerOn(mapToScene(viewport()->rect().center()) - d);
}

// -----------------------------------------------------------------------------
// Plan §36: lo colocado, en JSON
// -----------------------------------------------------------------------------
QJsonObject VistaPlaca::disposicion() const
{
    QJsonObject d;
    if (lienzo_fijo_)
        d.insert(QStringLiteral("lienzo"), QJsonArray{lienzo_mm_.x(), lienzo_mm_.y(),
                                                      lienzo_mm_.width(), lienzo_mm_.height()});
    QJsonObject placas;
    for (auto it = ajustes_.constBegin(); it != ajustes_.constEnd(); ++it) {
        const Ajuste& a = it.value();
        QJsonObject o;
        if (a.fija) {
            o.insert(QStringLiteral("x"), a.pos_mm.x());
            o.insert(QStringLiteral("y"), a.pos_mm.y());
        }
        if (a.giro) o.insert(QStringLiteral("giro"), a.giro);
        if (a.escala != 1.0) o.insert(QStringLiteral("escala"), a.escala);
        if (!o.isEmpty()) placas.insert(it.key(), o);
    }
    if (!placas.isEmpty()) d.insert(QStringLiteral("placas"), placas);
    // Plan §37: las líneas en tramos rectos
    QJsonObject lineas;
    for (auto it = rutas_.constBegin(); it != rutas_.constEnd(); ++it) {
        QJsonArray c;
        for (const double v : it->codos) c.append(v);
        lineas.insert(it.key(), QJsonObject{{QStringLiteral("eje"), it->horizontal
                                                                        ? QStringLiteral("h")
                                                                        : QStringLiteral("v")},
                                            {QStringLiteral("codos"), c}});
    }
    if (!lineas.isEmpty()) d.insert(QStringLiteral("lineas"), lineas);
    return d;
}

void VistaPlaca::pon_disposicion(const QJsonObject& d)
{
    ajustes_.clear();
    const QJsonObject placas = d.value(QStringLiteral("placas")).toObject();
    for (auto it = placas.constBegin(); it != placas.constEnd(); ++it) {
        // Solo las placas que hay
        const bool hay = placa_.es_sistema() ? placa_.subplaca(it.key()) != nullptr
                                             : it.key().isEmpty();
        if (!hay) continue;
        const QJsonObject o = it.value().toObject();
        Ajuste a;
        const QJsonValue x = o.value(QStringLiteral("x")), y = o.value(QStringLiteral("y"));
        if (x.isDouble() && y.isDouble()) {
            a.fija = true;
            a.pos_mm = QPointF(x.toDouble(), y.toDouble());
        }
        const int g = o.value(QStringLiteral("giro")).toInt(0);
        if (g % 90 == 0) a.giro = ((g % 360) + 360) % 360;
        const double k = o.value(QStringLiteral("escala")).toDouble(1.0);
        if (k > 0) a.escala = std::clamp(k, escalas().front(), escalas().back());
        ajustes_.insert(it.key(), a);
    }
    // Plan §37: las rutas de las líneas que hay; un eje que no es h ni v, o un
    // codo que no es un número, y esa línea se queda en curva
    rutas_.clear();
    const QStringList hay = claves_lineas();
    const QJsonObject lineas = d.value(QStringLiteral("lineas")).toObject();
    for (auto it = lineas.constBegin(); it != lineas.constEnd(); ++it) {
        if (!hay.contains(it.key())) continue;
        const QJsonObject o = it.value().toObject();
        const QString eje = o.value(QStringLiteral("eje")).toString();
        if (eje != QLatin1String("h") && eje != QLatin1String("v")) continue;
        Ruta r;
        r.horizontal = eje == QLatin1String("h");
        bool bien = true;
        for (const QJsonValue& v : o.value(QStringLiteral("codos")).toArray()) {
            if (!v.isDouble()) bien = false;
            r.codos.push_back(v.toDouble());
        }
        if (bien) rutas_.insert(it.key(), r);
    }
    const QJsonArray l = d.value(QStringLiteral("lienzo")).toArray();
    lienzo_fijo_ = l.size() == 4 && l[2].toDouble() > 0 && l[3].toDouble() > 0;
    if (lienzo_fijo_)
        lienzo_mm_ = QRectF(l[0].toDouble(), l[1].toDouble(), l[2].toDouble(), l[3].toDouble());
    hay_sel_ = false;
    coloca();
}

void VistaPlaca::ajusta()
{
    const bool cambia = !ajustada_;
    ajustada_ = true;
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    encaja();
    if (cambia) emit ajuste_vista(true);
}

void VistaPlaca::resizeEvent(QResizeEvent* e)
{
    QGraphicsView::resizeEvent(e);
    encaja();
}

void VistaPlaca::showEvent(QShowEvent* e)
{
    QGraphicsView::showEvent(e);
    encaja();
}

QImage VistaPlaca::imagen(int ancho) const
{
    const QRectF l = scene()->sceneRect();
    const int alto = l.width() > 0 ? qMax(1, int(ancho * l.height() / l.width() + 0.5)) : ancho;
    QImage img(ancho, alto, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    scene()->render(&p, QRectF(0, 0, ancho, alto), l);
    return img;
}

QPointF VistaPlaca::en_imagen(const QPointF& p, int ancho) const
{
    const QRectF l = scene()->sceneRect();
    const double k = l.width() > 0 ? ancho / l.width() : 1.0;
    return (p - l.topLeft()) * k;
}

// -----------------------------------------------------------------------------
// Fase 3: los mandos
// -----------------------------------------------------------------------------
int VistaPlaca::viva_en(const QPoint& p) const
{
    // Lo de encima -halos, contornos, etiquetas- no cuenta: solo un vivo
    for (QGraphicsItem* it : items(p)) {
        const QVariant d = it->data(0);
        if (d.isValid()) return viva_de_.value(d.toInt(), -1);
    }
    return -1;
}

QVector<int> VistaPlaca::vivas_en(const QPoint& p) const
{
    QVector<int> l;
    for (QGraphicsItem* it : items(p)) {
        const QVariant d = it->data(0);
        if (!d.isValid()) continue;
        const int i = viva_de_.value(d.toInt(), -1);
        if (i >= 0 && !l.contains(i)) l.push_back(i);
    }
    return l;
}

QPoint VistaPlaca::donde(int pieza) const
{
    const int i = viva_de_.value(pieza, -1);
    return i < 0 ? QPoint(-1, -1)
                 : mapFromScene(vivas_[i].capa->raiz->mapToScene(vivas_[i].caja.center()));
}

void VistaPlaca::manda(Viva& w, int m, float v)
{
    w.valor[m] = v;
    emit orden(quint16(w.pieza), quint16(w.mandos[m].idx), v);
}

// Como en el panel: hundido si lo está el dedo O el «switch», y solo se
// ordena cuando eso cambia
void VistaPlaca::ordena_boton(Viva& w, int m)
{
    const bool ahora = w.dedo[m] || w.fijo[m];
    if (ahora != bool(w.enviado[m])) {
        w.enviado[m] = ahora;
        manda(w, m, float(ahora ? w.mandos[m].max : w.mandos[m].min));
    }
    repinta(w);
}

void VistaPlaca::mueve(Viva& w, int m, float v)
{
    const MandoGui& md = w.mandos[m];
    v = std::clamp(v, float(md.min), float(md.max));
    if (md.tipo == QLatin1String("discreto")) v = float(std::lround(v));
    if (v != w.valor[m]) manda(w, m, v);
}

// El control de un mando continuo o discreto, para un menú: su nombre, un
// deslizador o una caja numérica, y su valor
QWidget* VistaPlaca::control(Viva& w, int m, QWidget* padre)
{
    const int i = viva_de_.value(w.pieza);
    const MandoGui md = w.mandos[m];
    auto* fila = new QWidget(padre);
    auto* h = new QHBoxLayout(fila);
    h->setContentsMargins(8, 4, 8, 4);
    h->addWidget(new QLabel(md.nombre, fila));
    const QString nombre = QStringLiteral("mando:%1:%2").arg(w.pieza).arg(md.idx);
    if (md.tipo == QLatin1String("discreto")) {
        auto* sb = new QSpinBox(fila);
        sb->setObjectName(nombre);
        sb->setRange(int(std::ceil(md.min)), int(std::floor(md.max)));
        sb->setValue(int(std::lround(w.valor[m])));
        connect(sb, &QSpinBox::valueChanged, this,
                [this, i, m](int v) { mueve(vivas_[i], m, float(v)); });
        sb->setEnabled(mandos_activos());
        h->addWidget(sb);
    } else {
        auto* s = new QSlider(Qt::Horizontal, fila);
        s->setObjectName(nombre);
        s->setRange(0, 1000);
        s->setMinimumWidth(160);
        auto* num = new QLabel(fila);
        num->setObjectName(QStringLiteral("valor:%1:%2").arg(w.pieza).arg(md.idx));
        num->setMinimumWidth(num->fontMetrics().horizontalAdvance(QStringLiteral("00000.0")));
        const float lo = float(md.min), hi = float(md.max);
        const double f = hi > lo ? (w.valor[m] - lo) / (hi - lo) : 0.0;
        s->setValue(qBound(0, int(f * 1000.0 + 0.5), 1000));
        num->setText(QString::number(double(w.valor[m]), 'g', 4));
        connect(s, &QSlider::valueChanged, this, [this, i, m, lo, hi, num](int v) {
            const float x = lo + (hi - lo) * float(v) / 1000.f;
            num->setText(QString::number(double(x), 'g', 4));
            mueve(vivas_[i], m, x);
        });
        s->setEnabled(mandos_activos());
        h->addWidget(s, 1);
        h->addWidget(num);
    }
    return fila;
}

void VistaPlaca::abre_menu(QMenu* m, const QPoint& donde)
{
    if (menu_) menu_->close();
    m->setAttribute(Qt::WA_DeleteOnClose);
    menu_ = m;
    m->popup(donde);
}

void VistaPlaca::mousePressEvent(QMouseEvent* e)
{
    // Plan §34: en la edición, el botón izquierdo coge una placa
    if (edicion_) {
        QString id;
        // Plan §37: un tramo de una línea en tramos rectos se arrastra; las
        // líneas van por encima de las placas
        int tramo = -1;
        const int li = e->button() == Qt::LeftButton ? linea_en(e->pos(), &tramo) : -1;
        if (li >= 0 && lineas_[li].recta && tramo >= 1 &&
            tramo <= rutas_.value(lineas_[li].clave).codos.size()) {
            arr_linea_ = true;
            arr_clave_ = lineas_[li].clave;
            arr_tramo_ = tramo;
            e->accept();
            return;
        }
        if (li >= 0) {                  // una curva, o un tramo pegado a su extremo
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton && placa_en(e->pos(), id)) {
            congela();
            hay_sel_ = true;
            sel_ = id;
            arrastre_ = true;
            arr_ini_ = mapToScene(e->pos());
            arr_mm_ = ajustes_.value(id).pos_mm;
            for (const auto& c : capas_)
                c->raiz->setZValue(c->placa_id == id ? 1 : 0);
            viewport()->setCursor(Qt::ClosedHandCursor);
            coloca(false);
        }
        e->accept();
        return;
    }
    const int i = e->button() == Qt::LeftButton && activos_ ? viva_en(e->pos()) : -1;
    if (i < 0 || vivas_[i].mandos.isEmpty()) {
        QGraphicsView::mousePressEvent(e);
        return;
    }
    Viva& w = vivas_[i];
    const MandoGui& m = w.mandos[0];
    if (m.tipo == QLatin1String("interruptor")) {
        manda(w, 0, float(w.valor[0] >= (m.min + m.max) / 2 ? m.min : m.max));
    } else if (m.tipo == QLatin1String("continuo") || m.tipo == QLatin1String("discreto")) {
        auto* menu = new QMenu(this);
        menu->setObjectName(QStringLiteral("emergente:%1").arg(w.pieza));
        auto* a = new QWidgetAction(menu);
        a->setDefaultWidget(control(w, 0, menu));
        menu->addAction(a);
        abre_menu(menu, e->globalPosition().toPoint());
    } else {                                    // "boton", y lo que no se conozca
        if (e->modifiers() & Qt::ControlModifier) {
            w.fijo[0] = !w.fijo[0];
        } else {
            w.dedo[0] = 1;
            pulsada_ = i;
            mando_pulsado_ = 0;
        }
        ordena_boton(w, 0);
    }
    e->accept();
}

void VistaPlaca::mouseReleaseEvent(QMouseEvent* e)
{
    if (edicion_) {
        if (e->button() == Qt::LeftButton && arr_linea_) {
            arr_linea_ = false;
            // A milímetros enteros, como las placas
            auto it = rutas_.find(arr_clave_);
            if (it != rutas_.end() && arr_tramo_ >= 1 && arr_tramo_ <= it->codos.size()) {
                double& v = it->codos[arr_tramo_ - 1];
                v = std::round(v);
            }
            traza_lineas();
            emit disposicion_cambiada();
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton && arrastre_) {
            arrastre_ = false;
            // A milímetros enteros: lo que se guarda se lee
            Ajuste& a = ajustes_[sel_];
            const QPointF antes = a.pos_mm;
            a.pos_mm = QPointF(std::round(a.pos_mm.x()), std::round(a.pos_mm.y()));
            viewport()->setCursor(Qt::OpenHandCursor);
            coloca();
            if (antes != arr_mm_ || a.pos_mm != arr_mm_) emit disposicion_cambiada();
        }
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton && pulsada_ >= 0) {
        Viva& w = vivas_[pulsada_];
        const int m = mando_pulsado_;
        w.dedo[m] = 0;
        pulsada_ = mando_pulsado_ = -1;
        ordena_boton(w, m);
        e->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
}

// Un doble clic es, para Qt, una pulsación que no viene como tal: sin esto,
// dos clics rápidos a un interruptor lo cambiarían una sola vez
void VistaPlaca::mouseDoubleClickEvent(QMouseEvent* e)
{
    // Plan §34: en la edición, un doble clic gira la placa un cuarto de vuelta
    if (edicion_) {
        QString id;
        // Plan §37: en una línea, a tramos rectos; en uno de sus tramos, un codo
        const int li = e->button() == Qt::LeftButton ? linea_en(e->pos()) : -1;
        if (li >= 0) {
            const QString clave = lineas_[li].clave;
            if (lineas_[li].recta) anade_codo(clave, mapToScene(e->pos()));
            else enruta(clave);
        } else if (e->button() == Qt::LeftButton && placa_en(e->pos(), id)) {
            gira_placa(id, 90);
        }
        e->accept();
        return;
    }
    mousePressEvent(e);
}

void VistaPlaca::mouseMoveEvent(QMouseEvent* e)
{
    if (edicion_) {
        if (arr_linea_) {
            // El tramo sigue al ratón: la y si es horizontal, la x si es vertical
            const Ruta r = rutas_.value(arr_clave_);
            const bool h = (arr_tramo_ % 2 == 0) == r.horizontal;
            const QPointF s = mapToScene(e->pos()) * mm_escena();
            auto it = rutas_.find(arr_clave_);
            if (it != rutas_.end() && arr_tramo_ <= it->codos.size()) {
                it->codos[arr_tramo_ - 1] = h ? s.y() : s.x();
                traza_lineas();
            }
        } else if (arrastre_) {
            const QPointF d = (mapToScene(e->pos()) - arr_ini_) * mm_escena();
            ajustes_[sel_].pos_mm = arr_mm_ + d;
            coloca(false);              // sin reencajar la vista: no da saltos
        } else {
            QString id;
            int tramo = -1;
            const int li = linea_en(e->pos(), &tramo);
            Qt::CursorShape c = Qt::ArrowCursor;
            if (li >= 0) {
                const Linea& l = lineas_[li];
                const bool movible = l.recta && tramo >= 1 &&
                                     tramo <= rutas_.value(l.clave).codos.size();
                const bool h = movible && (tramo % 2 == 0) == rutas_.value(l.clave).horizontal;
                c = !movible ? Qt::CrossCursor : h ? Qt::SizeVerCursor : Qt::SizeHorCursor;
            } else if (placa_en(e->pos(), id)) {
                c = Qt::OpenHandCursor;
            }
            viewport()->setCursor(c);
        }
        e->accept();
        return;
    }
    const int i = activos_ ? viva_en(e->pos()) : -1;
    const bool mano = i >= 0 && !vivas_[i].mandos.isEmpty();
    viewport()->setCursor(mano ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QGraphicsView::mouseMoveEvent(e);
}

// La rueda atraviesa: es para la primera pieza de debajo del ratón cuyo
// primer mando es continuo o discreto, aunque haya otra encima -la tapa de un
// pulsador sobre el anillo de un encoder-
void VistaPlaca::wheelEvent(QWheelEvent* e)
{
    const QPoint d = e->angleDelta();
    const int v = d.y() != 0 ? d.y() : d.x();
    // Plan §35: Ctrl+rueda acerca o aleja, en la edición y fuera de ella
    if (e->modifiers() & Qt::ControlModifier) {
        if (v != 0) zoom(std::pow(1.25, v / 120.0), e->position().toPoint());
        e->accept();
        return;
    }
    // Plan §34: en la edición, Mayús+rueda gira la placa de debajo -algunos
    // sistemas mandan la rueda con Mayús como horizontal- y la rueda sola la
    // escala (§35)
    if (edicion_) {
        QString id;
        if (v != 0 && placa_en(e->position().toPoint(), id)) {
            if (e->modifiers() & Qt::ShiftModifier) gira_placa(id, v > 0 ? -90 : 90);
            else escala_pasos(id, v / 120 != 0 ? v / 120 : (v > 0 ? 1 : -1));
        }
        e->accept();
        return;
    }
    const QVector<int> l = activos_ ? vivas_en(e->position().toPoint()) : QVector<int>();
    for (const int i : l) {
        if (vivas_[i].mandos.isEmpty()) continue;
        Viva& w = vivas_[i];
        const MandoGui& m = w.mandos[0];
        const bool discreto = m.tipo == QLatin1String("discreto");
        if (discreto || m.tipo == QLatin1String("continuo")) {
            const int pasos = e->angleDelta().y() / 120;
            const double paso = discreto ? 1.0 : (m.max - m.min) / 20.0;
            if (pasos != 0) mueve(w, 0, float(w.valor[0] + pasos * paso));
            e->accept();
            return;
        }
    }
    QGraphicsView::wheelEvent(e);
}

namespace {
// Un menú que no se cierra al elegir una sonda: el tick se ve ponerse y
// quitarse. Lo demás -los mandos- se cierra como siempre
class MenuSondas : public QMenu {
public:
    using QMenu::QMenu;
protected:
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        QAction* a = actionAt(e->pos());
        if (a && a->isEnabled() && a->property("sonda").isValid()) {
            a->trigger();
            e->accept();
            return;
        }
        QMenu::mouseReleaseEvent(e);
    }
    void keyPressEvent(QKeyEvent* e) override
    {
        QAction* a = activeAction();
        if (a && a->isEnabled() && a->property("sonda").isValid() &&
            (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space)) {
            a->trigger();
            e->accept();
            return;
        }
        QMenu::keyPressEvent(e);
    }
};
}

// Las sondas que hay en ese punto: lo que dejan ver las piezas de debajo y
// los nodos de las patillas dibujadas de debajo. Una patilla dibujada es el
// elemento `<pieza>.<patilla>` del dibujo de su placa -el pin `P1.TX` de un
// conector-; su nodo, el de T_PLACA, con su placa delante en un sistema
QStringList VistaPlaca::sondas_en(const QPoint& p) const
{
    QStringList l;
    for (const int i : vivas_en(p)) {
        const PiezaGui* pz = nullptr;
        for (const PiezaGui& x : placa_.piezas)
            if (x.idx == vivas_[i].pieza) pz = &x;
        if (!pz) continue;
        for (const ObservableGui& o : pz->observables) {
            const QString t = pz->id + QLatin1Char('.') + o.nombre;
            if (!l.contains(t)) l << t;
        }
    }
    const QPointF sp = mapToScene(p);
    for (const PiezaGui& pz : placa_.piezas) {
        const Capa* c = capa(pz.placa, false);
        if (!c || !pz.visible) continue;
        for (const PatillaGui& pt : pz.patillas) {
            if (pt.nodo.isEmpty()) continue;
            const QString el = pz.id_local + QLatin1Char('.') + pt.nombre;
            if (!c->dibujo->existe(el)) continue;
            // Medio milímetro de holgura: un pin de 1 mm se acierta
            const QRectF r = c->raiz->mapRectToScene(c->dibujo->caja(el));
            const double h = 0.5 / std::max(mm_de(*c), 1e-9) * escala(*c);
            if (!r.adjusted(-h, -h, h, h).contains(sp)) continue;
            const QString n = pz.placa.isEmpty() || pt.nodo.contains(QLatin1Char('/'))
                                  ? pt.nodo : pz.placa + QLatin1Char('/') + pt.nodo;
            if (!l.contains(n)) l << n;
        }
    }
    return l;
}

// Todos los mandos de la pieza, con el botón derecho. Apagados si el modelo
// no espera ni corre, pero se ven: así se sabe qué tiene. Y detrás, las
// sondas del analizador lógico que hay en ese punto, con un tick las elegidas
void VistaPlaca::contextMenuEvent(QContextMenuEvent* e)
{
    if (edicion_) {
        QString id;
        const int li = linea_en(e->pos());
        if (li >= 0) menu_linea(li, mapToScene(e->pos()), e->globalPos());
        else if (placa_en(e->pos(), id)) menu_placa(id, e->globalPos());
        e->accept();
        return;
    }
    const int i = viva_en(e->pos());
    const QStringList sondas = sondas_en(e->pos());
    const bool hay_mandos = i >= 0 && !vivas_[i].mandos.isEmpty();
    if (!hay_mandos && sondas.isEmpty()) {
        QGraphicsView::contextMenuEvent(e);
        return;
    }
    auto* menu = new MenuSondas(this);
    menu->setObjectName(hay_mandos ? QStringLiteral("menu:%1").arg(vivas_[i].pieza)
                                   : QStringLiteral("menu:sondas"));
    for (int m = 0; hay_mandos && m < vivas_[i].mandos.size(); ++m) {
        Viva& w = vivas_[i];
        if (m == 0) menu->addSection(w.ayuda.section(QLatin1Char('\n'), 0, 0));
        const MandoGui& md = w.mandos[m];
        if (md.tipo == QLatin1String("continuo") || md.tipo == QLatin1String("discreto")) {
            auto* a = new QWidgetAction(menu);
            a->setDefaultWidget(control(w, m, menu));
            menu->addAction(a);
            continue;
        }
        const bool interruptor = md.tipo == QLatin1String("interruptor");
        QAction* a = menu->addAction(interruptor ? md.nombre
                                                 : tr("%1: dejarlo hundido").arg(md.nombre));
        a->setObjectName(QStringLiteral("mando:%1:%2").arg(w.pieza).arg(md.idx));
        a->setCheckable(true);
        a->setChecked(interruptor ? w.valor[m] >= (md.min + md.max) / 2 : bool(w.fijo[m]));
        a->setEnabled(activos_);
        connect(a, &QAction::toggled, this, [this, i, m, interruptor](bool si) {
            Viva& x = vivas_[i];
            if (interruptor) {
                manda(x, m, float(si ? x.mandos[m].max : x.mandos[m].min));
            } else {
                x.fijo[m] = si;
                ordena_boton(x, m);
            }
        });
    }
    if (!sondas.isEmpty()) {
        menu->addSection(tr("Sondas del analizador"));
        for (const QString& t : sondas) {
            QAction* a = menu->addAction(t);
            a->setObjectName(QStringLiteral("sonda:%1").arg(t));
            a->setProperty("sonda", t);
            a->setCheckable(true);
            a->setChecked(sondas_.contains(t));
            a->setToolTip(tr("Un clic la elige para el analizador logico, o la quita"));
            connect(a, &QAction::toggled, this, [this, t](bool si) {
                if (si && !sondas_.contains(t)) sondas_ << t;
                if (!si) sondas_.removeAll(t);
                emit alterna_sonda(t, si);
            });
        }
    }
    abre_menu(menu, e->globalPos());
    e->accept();
}

void VistaIlustracion::pon_sondas(const QStringList& elegidas)
{
    if (vista_) vista_->pon_sondas(elegidas);
}

void VistaPlaca::activa_mandos(bool si)
{
    activos_ = si;
    if (!si) suelta_mandos();
}

// Lo que estaba a medias con un mando se olvida, y el menú se cierra
void VistaPlaca::suelta_mandos()
{
    if (pulsada_ >= 0) {
        vivas_[pulsada_].dedo[mando_pulsado_] = 0;
        repinta(vivas_[pulsada_]);
    }
    pulsada_ = mando_pulsado_ = -1;
    if (menu_) menu_->close();
    viewport()->setCursor(Qt::ArrowCursor);
}

// -----------------------------------------------------------------------------
// Plan §34: el modo de edición
// -----------------------------------------------------------------------------
void VistaPlaca::pon_edicion(bool si)
{
    if (si == edicion_) return;
    suelta_mandos();
    edicion_ = si;
    arrastre_ = false;
    arr_linea_ = false;
    if (!marco_sel_) {
        marco_sel_ = new QGraphicsRectItem;
        QPen lapiz(QColor(0x1f, 0x77, 0xb4), 2);
        lapiz.setCosmetic(true);                 // dos píxeles a cualquier zoom
        lapiz.setStyle(Qt::DashLine);
        marco_sel_->setPen(lapiz);
        marco_sel_->setBrush(Qt::NoBrush);
        marco_sel_->setZValue(20);
        marco_sel_->setAcceptedMouseButtons(Qt::NoButton);
        marco_sel_->setVisible(false);
        scene()->addItem(marco_sel_);
    }
    if (!si) hay_sel_ = false;
    coloca();
}

double VistaPlaca::mm_escena() const
{
    const Capa* p1 = primera();
    return p1 ? mm_de(*p1) : 1.0;
}

// La primera vez que se toca una placa, todas se quedan donde están: mover una
// no puede recolocar las demás
void VistaPlaca::congela()
{
    const double mm = mm_escena();
    for (const auto& c : capas_) {
        if (c->bandeja) continue;
        Ajuste& a = ajustes_[c->placa_id];
        if (a.fija) continue;
        a.fija = true;
        a.pos_mm = c->raiz->mapRectToScene(c->lienzo).topLeft() * mm;
    }
}

void VistaPlaca::gira_placa(const QString& placa_id, int grados)
{
    const Capa* c = capa(placa_id, false);
    if (!c || grados % 90 != 0) return;
    congela();
    Ajuste& a = ajustes_[placa_id];
    // Sobre su centro: la caja nueva es la de antes con el ancho y el alto
    // cambiados si el giro es de un cuarto
    const QRectF r = c->raiz->mapRectToScene(c->lienzo);
    QSizeF t = r.size();
    if (grados % 180 != 0) t.transpose();
    a.giro = ((a.giro + grados) % 360 + 360) % 360;
    a.pos_mm = (r.center() - QPointF(t.width(), t.height()) / 2) * mm_escena();
    hay_sel_ = true;
    sel_ = placa_id;
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::mueve_placa(const QString& placa_id, const QPointF& pos_mm)
{
    if (!capa(placa_id, false)) return;
    congela();
    ajustes_[placa_id].pos_mm = pos_mm;
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::restablece(const QString& placa_id)
{
    if (!ajustes_.contains(placa_id)) return;
    ajustes_.remove(placa_id);
    coloca();
    emit disposicion_cambiada();
}

void VistaPlaca::restablece_todas()
{
    if (ajustes_.isEmpty()) return;
    ajustes_.clear();
    coloca();
    emit disposicion_cambiada();
}

bool VistaPlaca::placa_en(const QPoint& p, QString& placa_id) const
{
    const QPointF s = mapToScene(p);
    const Capa* mejor = nullptr;
    for (const auto& c : capas_) {
        const QPolygonF caja = c->raiz->mapToScene(QPolygonF(c->lienzo));
        if (!caja.containsPoint(s, Qt::OddEvenFill)) continue;
        // La de encima; una bandeja es de su placa
        if (!mejor || c->raiz->zValue() > mejor->raiz->zValue()) mejor = c.get();
    }
    if (!mejor) return false;
    placa_id = mejor->placa_id;
    return true;
}

void VistaPlaca::menu_placa(const QString& placa_id, const QPoint& donde)
{
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("placa:%1").arg(placa_id));
    const SubPlacaGui* sp = placa_.subplaca(placa_id);
    menu->addSection(sp ? QStringLiteral("%1 · %2").arg(placa_id, sp->nombre) : placa_.nombre);
    QAction* der = menu->addAction(tr("Girar 90 grados a la derecha"));
    der->setObjectName(QStringLiteral("gira_derecha"));
    connect(der, &QAction::triggered, this, [this, placa_id] { gira_placa(placa_id, 90); });
    QAction* izq = menu->addAction(tr("Girar 90 grados a la izquierda"));
    izq->setObjectName(QStringLiteral("gira_izquierda"));
    connect(izq, &QAction::triggered, this, [this, placa_id] { gira_placa(placa_id, -90); });
    menu->addSeparator();
    const double k = ajustes_.value(placa_id).escala;
    QAction* mas = menu->addAction(tr("Mas grande"));
    mas->setObjectName(QStringLiteral("mas_grande"));
    mas->setEnabled(k < escalas().back());
    connect(mas, &QAction::triggered, this, [this, placa_id] { escala_pasos(placa_id, 1); });
    QAction* menos = menu->addAction(tr("Mas pequena"));
    menos->setObjectName(QStringLiteral("mas_pequena"));
    menos->setEnabled(k > escalas().front());
    connect(menos, &QAction::triggered, this, [this, placa_id] { escala_pasos(placa_id, -1); });
    QAction* real = menu->addAction(tr("Tamano real (ahora, %1 %)").arg(std::lround(k * 100)));
    real->setObjectName(QStringLiteral("tamano_real"));
    real->setEnabled(k != 1.0);
    connect(real, &QAction::triggered, this, [this, placa_id] { escala_placa(placa_id, 1.0); });
    menu->addSeparator();
    QAction* una = menu->addAction(tr("Dejar que esta placa se coloque sola"));
    una->setObjectName(QStringLiteral("restablece"));
    una->setEnabled(ajustes_.contains(placa_id));
    connect(una, &QAction::triggered, this, [this, placa_id] { restablece(placa_id); });
    QAction* todas = menu->addAction(tr("Colocar todas como al principio"));
    todas->setObjectName(QStringLiteral("restablece_todas"));
    todas->setEnabled(!ajustes_.isEmpty());
    connect(todas, &QAction::triggered, this, [this] { restablece_todas(); });
    abre_menu(menu, donde);
}

// =============================================================================
// VistaIlustracion
// =============================================================================
namespace {
// El icono del botón de las líneas (plan §33): dos placas y el cable que las
// une. Encendido, el cable del color del primer acople; apagado, gris y de
// trazos. Se dibuja aquí: la ventana no lleva ficheros de iconos
QIcon icono_conexiones()
{
    auto pinta = [](bool on) {
        const qreal k = 2;                         // nítido en pantallas densas
        QPixmap px(QSize(28, 18) * k);
        px.setDevicePixelRatio(k);
        px.fill(Qt::transparent);
        QPainter p(&px);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor placa = on ? QColor(0x1e, 0x56, 0x31) : QColor(0x9a, 0x9a, 0x9a);
        p.setPen(QPen(placa.darker(140), 1));
        p.setBrush(placa);
        p.drawRoundedRect(QRectF(1.5, 3.5, 7, 11), 1.5, 1.5);
        p.drawRoundedRect(QRectF(19.5, 3.5, 7, 11), 1.5, 1.5);
        QPainterPath cable(QPointF(8.5, 7));
        cable.cubicTo(QPointF(14, 7), QPointF(14, 11), QPointF(19.5, 11));
        QPen lapiz(on ? QColor(0xd9, 0x48, 0x1c) : QColor(0x80, 0x80, 0x80), 2);
        lapiz.setCapStyle(Qt::RoundCap);
        if (!on) lapiz.setDashPattern({1.2, 1.6});
        p.setPen(lapiz);
        p.setBrush(Qt::NoBrush);
        p.drawPath(cable);
        return px;
    };
    QIcon i;
    i.addPixmap(pinta(false), QIcon::Normal, QIcon::Off);
    i.addPixmap(pinta(true), QIcon::Normal, QIcon::On);
    return i;
}
} // namespace

VistaIlustracion::VistaIlustracion(const PlacaGui& placa, QWidget* padre)
    : QWidget(padre), placa_(placa)
{
    setObjectName(QStringLiteral("ilustracion"));
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);

    struct Cual { QString id, titulo, ayuda; bool unida = false; };
    QVector<Cual> cuales;
    if (!placa.es_sistema()) {
        cuales.push_back({QString(), placa.nombre, QString()});
    } else {
        const QVector<EnlaceGui> enlaces = placa.enlaces();
        for (const SubPlacaGui& s : placa.placas) {
            QStringList ayuda;
            if (!s.fichero.isEmpty()) ayuda << s.fichero;
            bool unida = false;
            for (const EnlaceGui& e : enlaces) {
                if (e.placa_a == s.id) ayuda << tr("unida a %1 por %2").arg(e.placa_b, e.por);
                else if (e.placa_b == s.id) ayuda << tr("unida a %1 por %2").arg(e.placa_a, e.por);
                else continue;
                unida = true;
            }
            cuales.push_back({s.id, QStringLiteral("%1 · %2").arg(s.id, s.nombre),
                              ayuda.join(QLatin1Char('\n')), unida});
        }
    }
    // Fase 6: UN dibujo para todas las placas, una al lado de otra con las
    // líneas de lo que las une; y encima, una fila por placa
    vista_ = new VistaPlaca(placa_, this);
    vista_->setObjectName(QStringLiteral("vista:"));
    connect(vista_, &VistaPlaca::orden, this, &VistaIlustracion::orden);
    connect(vista_, &VistaPlaca::alterna_sonda, this, &VistaIlustracion::alterna_sonda);
    // Plan §34: arriba, el botón «Edición», que se queda pulsado, y lo que se
    // puede hacer con él
    {
        auto* barra = new QHBoxLayout;
        barra->setContentsMargins(6, 4, 6, 0);
        edicion_ = new QToolButton(this);
        edicion_->setObjectName(QStringLiteral("edicion"));
        edicion_->setText(tr("Edición"));
        edicion_->setCheckable(true);
        edicion_->setToolButtonStyle(Qt::ToolButtonTextOnly);
        edicion_->setToolTip(tr("Colocar las placas con el raton: moverlas, girarlas y "
                                "cambiarles el tamano. Mientras esta pulsado, los mandos del "
                                "dibujo no hacen nada."));
        ayuda_edicion_ = new QLabel(tr("Arrastra una placa para moverla · rueda: tamaño · doble "
                                       "clic o Mayús+rueda: girarla · doble clic en una linea "
                                       "-se ven con «Conexiones»-: tramos rectos y codos · "
                                       "arrastrar un tramo: moverlo · boton derecho: mas"),
                                    this);
        ayuda_edicion_->setWordWrap(true);
        ayuda_edicion_->setObjectName(QStringLiteral("ayuda_edicion"));
        ayuda_edicion_->setEnabled(false);
        ayuda_edicion_->setVisible(false);
        // Plan §35: el lienzo, en la edición, y volver a verlo todo
        boton_lienzo_ = new QToolButton(this);
        boton_lienzo_->setObjectName(QStringLiteral("lienzo"));
        boton_lienzo_->setText(tr("Lienzo..."));
        boton_lienzo_->setToolTip(tr("El tamano del lienzo, en milimetros, o a la medida de "
                                     "las placas"));
        boton_lienzo_->setEnabled(false);
        connect(boton_lienzo_, &QToolButton::clicked, this, &VistaIlustracion::abre_lienzo);
        ajustar_ = new QToolButton(this);
        ajustar_->setObjectName(QStringLiteral("ajustar"));
        ajustar_->setText(tr("Ajustar"));
        ajustar_->setToolTip(tr("Ver todo el lienzo. Ctrl+rueda acerca o aleja."));
        ajustar_->setEnabled(false);
        connect(ajustar_, &QToolButton::clicked, vista_, &VistaPlaca::ajusta);
        connect(vista_, &VistaPlaca::ajuste_vista, ajustar_,
                [this](bool ajustada) { ajustar_->setEnabled(!ajustada); });
        // Plan §36: volver al principio, y olvidarlo
        restablecer_ = new QToolButton(this);
        restablecer_->setObjectName(QStringLiteral("restablecer"));
        restablecer_->setText(tr("Restablecer"));
        restablecer_->setToolTip(tr("Todas las placas como al principio, las lineas en curva, el "
                                    "lienzo a su medida, y olvidar lo que se habia guardado"));
        restablecer_->setEnabled(false);
        connect(restablecer_, &QToolButton::clicked, this, [this] {
            // Como al principio: lo que diga el XML, o lo automático
            vista_->pon_disposicion(disposicion_xml());
            vista_->ajusta();
            cambiada_ = true;
        });
        // Plan §38: llevarlo al XML
        copiar_xml_ = new QToolButton(this);
        copiar_xml_->setObjectName(QStringLiteral("copiar_xml"));
        copiar_xml_->setText(tr("Copiar como XML"));
        copiar_xml_->setToolTip(tr("Las lineas del XML con lo colocado, al portapapeles, para "
                                   "pegarlas en el fichero del sistema o de la placa"));
        copiar_xml_->setEnabled(false);
        connect(copiar_xml_, &QToolButton::clicked, this, [this] { copia_xml(); });
        guardar_xml_ = new QToolButton(this);
        guardar_xml_->setObjectName(QStringLiteral("guardar_xml"));
        guardar_xml_->setText(tr("Guardar en el XML"));
        guardar_xml_->setEnabled(false);
        guardar_xml_->setToolTip(tr("Solo si esta ventana lanzo mcu-sim: entonces sabe donde "
                                    "esta el XML"));
        connect(guardar_xml_, &QToolButton::clicked, this, &VistaIlustracion::pide_guardar_xml);
        // Plan §39: todas las líneas a la vez, y a la vista en la edición
        if (placa.es_sistema()) {
            todas_ = new QToolButton(this);
            todas_->setObjectName(QStringLiteral("conexiones_todas"));
            todas_->setCheckable(true);
            todas_->setText(tr("Todas las conexiones"));
            todas_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            todas_->setIcon(icono_conexiones());
            todas_->setIconSize(QSize(28, 18));
            todas_->setToolTip(tr("Ver u ocultar las lineas de todas las placas. En la "
                                  "edicion, una linea que se ve se puede llevar en tramos "
                                  "rectos: doble clic en ella"));
            connect(todas_, &QToolButton::clicked, this,
                    [this](bool si) {
                        muestra_conexiones(si);
                        // A mano: al salir de la edición se queda como esté
                        conexiones_de_edicion_ = false;
                    });
        }
        connect(vista_, &VistaPlaca::disposicion_cambiada, this, [this] { cambiada_ = true; });
        connect(edicion_, &QToolButton::toggled, this, [this](bool si) {
            vista_->pon_edicion(si);
            // Plan §39: las líneas solo se editan si se ven. Al entrar sin
            // ninguna a la vista, se enseñan todas; al salir, si nadie las
            // ha tocado, se vuelven a esconder
            if (si && !hay_conexiones_a_la_vista()) {
                muestra_conexiones(true);
                conexiones_de_edicion_ = true;
            } else if (!si && conexiones_de_edicion_) {
                muestra_conexiones(false);
                conexiones_de_edicion_ = false;
            }
            ayuda_edicion_->setVisible(si);
            boton_lienzo_->setEnabled(si);
            restablecer_->setEnabled(si);
            copiar_xml_->setEnabled(si);
            guardar_xml_->setEnabled(si && !ruta_xml_.isEmpty());
            // Al salir, lo nuevo se guarda; si es lo que dice el XML, no hay
            // nada que recordar. Después de escribirlo en el XML, nada: ver
            // xml_guardado()
            if (!si && cambiada_ && !xml_escrito_) {
                const QJsonObject d = disposicion();
                emit guarda_disposicion(clave_disposicion(),
                                        d == disposicion_xml() ? QJsonObject() : d);
            }
            cambiada_ = false;
        });
        barra->addWidget(edicion_);
        if (todas_) barra->addWidget(todas_);
        barra->addWidget(boton_lienzo_);
        barra->addWidget(restablecer_);
        barra->addWidget(copiar_xml_);
        barra->addWidget(guardar_xml_);
        barra->addStretch(1);
        // Fase L3: la leyenda de los niveles, solo con hilos de nivel a la vista
        leyenda_ = new QLabel(this);
        leyenda_->setObjectName(QStringLiteral("leyenda_niveles"));
        {
            QStringList t;
            for (float v : {1.f, 0.f, 2.f, 3.f, 4.f})
                t << QStringLiteral("<b style=\"color:%1\">%2</b>")
                         .arg(VistaPlaca::color_de_nivel(v).name(), VistaPlaca::texto_de_nivel(v).toHtmlEscaped());
            leyenda_->setText(tr("Niveles: %1").arg(t.join(QStringLiteral(" &nbsp;"))));
        }
        leyenda_->setToolTip(tr("Sobre cada hilo de un chip lógico, el nivel que ve el chip: 1, 0, X "
                                "(indeterminado: entre VIL y VIH, o al aire), Z (suelto: alta "
                                "impedancia o sin alimentación) y ≈ (ha cambiado más de una vez en "
                                "el último 1/60 s: conmutando)"));
        leyenda_->setVisible(false);
        barra->addWidget(leyenda_);
        barra->addWidget(ajustar_);
        // Plan §40: UN «Abrir dibujo...», con las placas en un desplegable a su
        // izquierda, en vez de uno en la fila de cada placa
        if (placa.es_sistema()) {
            dibujo_de_ = new QComboBox(this);
            dibujo_de_->setObjectName(QStringLiteral("dibujo_de"));
            dibujo_de_->setToolTip(tr("La placa a la que se le abre otro dibujo"));
            dibujo_de_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
            for (const Cual& c : cuales) dibujo_de_->addItem(c.titulo, c.id);
            barra->addWidget(dibujo_de_);
        }
        abrir_ = new QPushButton(tr("Abrir dibujo..."), this);
        abrir_->setObjectName(QStringLiteral("abrir"));
        abrir_->setToolTip(placa.es_sistema()
                               ? tr("Elegir otro SVG para la placa del desplegable. El suyo, "
                                    "si lo tiene, lo manda mcu-sim.")
                               : tr("Elegir otro SVG para esta placa. El suyo, si lo tiene, "
                                    "lo manda mcu-sim."));
        connect(abrir_, &QPushButton::clicked, this, [this] { emit pide_dibujo(placa_elegida()); });
        barra->addWidget(abrir_);
        v->insertLayout(0, barra);
        // La ayuda de la edición, debajo, a todo lo ancho: en la barra, con
        // tantos botones, no cabía (plan §40)
        ayuda_edicion_->setContentsMargins(8, 0, 8, 0);
        v->insertWidget(1, ayuda_edicion_);
    }
    for (const Cual& c : cuales) {
        // Un QFrame, no un QGroupBox: los recuadros del panel son QGroupBox,
        // y las pruebas los cuentan
        auto* marco = new QFrame(this);
        marco->setObjectName(QStringLiteral("dibujo:%1").arg(c.id));
        marco->setFrameShape(QFrame::StyledPanel);
        auto* fila = new QHBoxLayout(marco);
        fila->setContentsMargins(6, 2, 6, 2);
        auto* titulo = new QLabel(QStringLiteral("<b>%1</b>").arg(c.titulo.toHtmlEscaped()), marco);
        titulo->setToolTip(c.ayuda);
        // Fase 5: nace con el dibujo GENERADO, que siempre se puede hacer;
        // uno de verdad lo sustituye
        auto* inf = new QLabel(tr("Dibujo generado: la placa no trae el suyo."), marco);
        inf->setObjectName(QStringLiteral("informe:%1").arg(c.id));
        inf->setWordWrap(true);
        inf->setEnabled(false);
        const QString id = c.id;
        // Plan §33: el botón de SUS líneas, junto al nombre; nace apagado
        QToolButton* con = nullptr;
        if (placa.es_sistema()) {
            con = new QToolButton(marco);
            con->setObjectName(QStringLiteral("conexiones:%1").arg(c.id));
            con->setCheckable(true);
            con->setChecked(false);
            // Plan §39: con su nombre al lado y con aspecto de botón; solo el
            // icono, gris y a trazos, parecía apagado
            con->setText(tr("Conexiones"));
            con->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            con->setIcon(icono_conexiones());
            con->setIconSize(QSize(28, 18));
            con->setEnabled(c.unida);
            con->setToolTip(c.unida ? tr("Ver u ocultar las conexiones de %1 con las demas "
                                         "placas").arg(c.id)
                                    : tr("%1 no esta unida a ninguna otra placa").arg(c.id));
            connect(con, &QToolButton::toggled, this, [this, id](bool si) {
                vista_->muestra_lineas(id, si);
                // Tocado a mano: al salir de la edición se queda como esté
                if (!cambiando_conexiones_) conexiones_de_edicion_ = false;
                sincroniza_conexiones();
            });
        }
        if (con) fila->addWidget(con);
        fila->addWidget(titulo);
        fila->addWidget(inf, 1);
        v->addWidget(marco);
        recuadros_.insert(c.id, {marco, inf, con});
        QString e;
        vista_->pon_capa(c.id, false, dibujo_generado(placa_, c.id), {},
                         QStringLiteral("generado"), e);
    }
    v->addWidget(vista_, 1);
    sincroniza_conexiones();
    // Plan §38: lo que dice el XML, si dice algo, es lo de partida
    const QJsonObject dx = disposicion_xml();
    if (!dx.isEmpty()) vista_->pon_disposicion(dx);
}

bool VistaIlustracion::hay_dibujo() const
{
    for (const QString& id : placas())
        if (vista_->origen(id) == QLatin1String("svg")) return true;
    return false;
}

QString VistaIlustracion::origen(const QString& placa_id) const
{
    VistaPlaca* v = vista(placa_id);
    return v ? v->origen(placa_id) : QString();
}

QStringList VistaIlustracion::placas() const
{
    QStringList l;
    if (!placa_.es_sistema()) l << QString();
    for (const SubPlacaGui& s : placa_.placas) l << s.id;
    return l;
}

QString VistaIlustracion::nombre_de(const QString& placa_id) const
{
    if (!placa_.es_sistema()) return placa_.nombre;
    const SubPlacaGui* s = placa_.subplaca(placa_id);
    return s ? s->nombre : QString();
}

bool VistaIlustracion::pon_dibujo(const QString& placa_id, const QByteArray& svg,
                                  const QVector<EnlaceTabla>& tabla, QString& error)
{
    const auto it = recuadros_.find(placa_id);
    if (it == recuadros_.end()) {
        error = tr("no hay ninguna placa \"%1\"").arg(placa_id);
        return false;
    }
    Recuadro& r = *it;
    VistaPlaca* v = vista_;
    if (!v->pon_capa(placa_id, false, svg, tabla, QStringLiteral("svg"), error)) {
        // Se queda el que había -el generado, si no había otro-, y se dice
        r.informe->setText(tr("<span style=\"color:#c62828\">El dibujo no sirve: %1</span>")
                               .arg(error.toHtmlEscaped()));
        r.informe->setToolTip(QString());
        r.informe->setEnabled(true);
        return false;
    }
    // La BANDEJA: lo que el dibujo no trae y deja ver o tocar algo, al lado,
    // con sus glifos de siempre. Ninguna pieza se pierde por no estar dibujada
    const InformeDibujo& inf = v->informe(placa_id);
    const QVector<int> sueltas = para_bandeja(placa_, placa_id, inf.sin_elemento);
    QString en_bandeja;
    if (sueltas.isEmpty()) {
        v->quita_capa(placa_id, true);
    } else {
        OpcionesGenerado o;
        o.solo = sueltas;
        o.titulo = tr("sin dibujar");
        QString e;
        v->pon_capa(placa_id, true, dibujo_generado(placa_, placa_id, o), {},
                    QStringLiteral("generado"), e);
        QStringList l;
        for (int i : sueltas) l << placa_.piezas[i].id_local;
        en_bandeja = tr("; en la bandeja: %1").arg(l.join(QStringLiteral(", ")));
    }
    v->activa_mandos(activos_);
    const QStringList det = inf.detalle();
    r.informe->setText((inf.resumen() + en_bandeja).toHtmlEscaped());
    r.informe->setToolTip(det.join(QLatin1Char('\n')));
    r.informe->setEnabled(true);
    actualiza_leyenda();
    return true;
}

void VistaIlustracion::actualiza_leyenda()
{
    if (leyenda_) leyenda_->setVisible(vista_->niveles() > 0);
}

void VistaIlustracion::pon_valor(quint16 id_obs, float valor)
{
    vista_->pon_valor(id_obs, valor);
}

void VistaIlustracion::pon_imagen(quint16 id_obs, int ancho, int alto, const QByteArray& rgb,
                                  float brillo)
{
    vista_->pon_imagen(id_obs, ancho, alto, rgb, brillo);
}

QVector<quint16> VistaIlustracion::observados() const
{
    QVector<quint16> l;
    for (quint16 id : vista_->observados())
        if (!l.contains(id)) l.push_back(id);
    return l;
}

void VistaIlustracion::pon_edicion(bool si)
{
    edicion_->setChecked(si && editable_);
}

void VistaIlustracion::pon_editable(bool si)
{
    if (!si) termina_edicion();
    editable_ = si;
    for (QWidget* w : {static_cast<QWidget*>(edicion_), static_cast<QWidget*>(boton_lienzo_),
                       static_cast<QWidget*>(restablecer_), static_cast<QWidget*>(copiar_xml_),
                       static_cast<QWidget*>(guardar_xml_), static_cast<QWidget*>(abrir_),
                       static_cast<QWidget*>(dibujo_de_)})
        if (w) w->setVisible(si);
}

bool VistaIlustracion::edicion() const
{
    return edicion_->isChecked();
}

// Plan §40: la del desplegable; en una placa suelta, ella
QString VistaIlustracion::placa_elegida() const
{
    return dibujo_de_ ? dibujo_de_->currentData().toString() : QString();
}

bool VistaIlustracion::elige_placa(const QString& placa_id)
{
    if (!dibujo_de_) return placa_id.isEmpty();
    const int i = dibujo_de_->findData(placa_id);
    if (i < 0) return false;
    dibujo_de_->setCurrentIndex(i);
    return true;
}

// Plan §39: las líneas de todas las placas que las tienen
void VistaIlustracion::muestra_conexiones(bool si)
{
    cambiando_conexiones_ = true;
    for (const Recuadro& r : std::as_const(recuadros_))
        if (r.conexiones && r.conexiones->isEnabled()) r.conexiones->setChecked(si);
    cambiando_conexiones_ = false;
    sincroniza_conexiones();
}

bool VistaIlustracion::hay_conexiones_a_la_vista() const
{
    for (const Recuadro& r : recuadros_)
        if (r.conexiones && r.conexiones->isChecked()) return true;
    return false;
}

// El de todas, pulsado si lo están todos los que se pueden pulsar; apagado si
// no hay ninguno
void VistaIlustracion::sincroniza_conexiones()
{
    if (!todas_) return;
    int hay = 0, pulsados = 0;
    for (const Recuadro& r : std::as_const(recuadros_))
        if (r.conexiones && r.conexiones->isEnabled()) {
            ++hay;
            if (r.conexiones->isChecked()) ++pulsados;
        }
    todas_->setEnabled(hay > 0);
    const QSignalBlocker b(todas_);
    todas_->setChecked(hay > 0 && pulsados == hay);
}

// Plan §35: el tamaño del lienzo. Un lienzo nuevo se centra en las placas;
// uno que ya era fijo conserva su esquina
void VistaIlustracion::abre_lienzo()
{
    auto* d = new QDialog(this);
    d->setObjectName(QStringLiteral("dialogo_lienzo"));
    d->setWindowTitle(tr("Lienzo"));
    d->setAttribute(Qt::WA_DeleteOnClose);
    auto* f = new QFormLayout(d);
    auto* aut = new QCheckBox(tr("A la medida de las placas"), d);
    aut->setObjectName(QStringLiteral("automatico"));
    aut->setChecked(!vista_->lienzo_fijo());
    auto num = [d](const QString& nombre, double v) {
        auto* sb = new QDoubleSpinBox(d);
        sb->setObjectName(nombre);
        sb->setRange(10, 5000);
        sb->setDecimals(0);
        sb->setSuffix(QStringLiteral(" mm"));
        sb->setValue(std::round(v));
        return sb;
    };
    const QRectF ahora = vista_->lienzo();
    auto* ancho = num(QStringLiteral("ancho"), ahora.width());
    auto* alto = num(QStringLiteral("alto"), ahora.height());
    auto* placas = new QPushButton(tr("A la medida de las placas, ahora"), d);
    placas->setObjectName(QStringLiteral("a_las_placas"));
    connect(placas, &QPushButton::clicked, d, [this, ancho, alto] {
        const QRectF c = vista_->caja_placas();
        ancho->setValue(std::ceil(c.width()) + 20);       // 10 mm de margen a cada lado
        alto->setValue(std::ceil(c.height()) + 20);
    });
    auto habilita = [ancho, alto, placas](bool automatico) {
        ancho->setEnabled(!automatico);
        alto->setEnabled(!automatico);
        placas->setEnabled(!automatico);
    };
    habilita(aut->isChecked());
    connect(aut, &QCheckBox::toggled, d, habilita);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, d);
    connect(bb, &QDialogButtonBox::accepted, d, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, d, &QDialog::reject);
    f->addRow(aut);
    f->addRow(tr("Ancho"), ancho);
    f->addRow(tr("Alto"), alto);
    f->addRow(placas);
    f->addRow(bb);
    connect(d, &QDialog::accepted, this, [this, aut, ancho, alto] {
        if (aut->isChecked()) {
            vista_->lienzo_automatico();
            return;
        }
        const QSizeF t(ancho->value(), alto->value());
        QPointF esquina;
        if (vista_->lienzo_fijo()) {
            esquina = vista_->lienzo().topLeft();
        } else {
            const QPointF c = vista_->caja_placas().center();
            esquina = QPointF(std::round(c.x() - t.width() / 2), std::round(c.y() - t.height() / 2));
        }
        vista_->pon_lienzo(QRectF(esquina, t));
        vista_->ajusta();
    });
    d->open();
}

QString VistaIlustracion::clave_disposicion(const PlacaGui& p)
{
    if (!p.es_sistema()) return QStringLiteral("placa %1").arg(p.nombre);
    QStringList l;
    for (const SubPlacaGui& s : p.placas) l << QStringLiteral("%1=%2").arg(s.id, s.nombre);
    return QStringLiteral("%1 [%2]").arg(p.nombre, l.join(QLatin1Char(' ')));
}

QJsonObject VistaIlustracion::disposicion() const
{
    return vista_->disposicion();
}

void VistaIlustracion::pon_disposicion(const QJsonObject& d)
{
    vista_->pon_disposicion(d);
}

QJsonObject VistaIlustracion::disposicion_xml() const
{
    QJsonObject d, placas;
    auto una = [&](const QString& id, bool colocada, double x, double y, double escala) {
        QJsonObject o;
        if (colocada) {
            o.insert(QStringLiteral("x"), x);
            o.insert(QStringLiteral("y"), y);
        }
        if (escala != 1.0) o.insert(QStringLiteral("escala"), escala);
        if (!o.isEmpty()) placas.insert(id, o);
    };
    if (placa_.es_sistema())
        for (const SubPlacaGui& s : placa_.placas) una(s.id, s.colocada, s.x, s.y, s.escala);
    else
        una(QString(), false, 0, 0, placa_.escala);
    if (!placas.isEmpty()) d.insert(QStringLiteral("placas"), placas);
    if (placa_.lienzo_fijo)
        d.insert(QStringLiteral("lienzo"), QJsonArray{placa_.lienzo[0], placa_.lienzo[1],
                                                      placa_.lienzo[2], placa_.lienzo[3]});
    QJsonObject lineas;
    for (const RutaGui& r : placa_.rutas) {
        QJsonArray c;
        for (const double v : r.codos) c.append(v);
        lineas.insert(r.linea, QJsonObject{{QStringLiteral("eje"), r.horizontal
                                                                       ? QStringLiteral("h")
                                                                       : QStringLiteral("v")},
                                           {QStringLiteral("codos"), c}});
    }
    if (!lineas.isEmpty()) d.insert(QStringLiteral("lineas"), lineas);
    return d;
}

DisposicionXml VistaIlustracion::para_xml() const
{
    DisposicionXml d;
    d.sistema = placa_.es_sistema();
    d.lienzo_fijo = vista_->lienzo_fijo();
    if (d.lienzo_fijo) {
        const QRectF l = vista_->lienzo();
        d.lienzo[0] = l.x();
        d.lienzo[1] = l.y();
        d.lienzo[2] = l.width();
        d.lienzo[3] = l.height();
    }
    // A la décima de milímetro: lo que se escribe se lee
    auto decima = [](double v) { return std::round(v * 10) / 10; };
    auto una = [&](const QString& id, const QString& fichero, int giro_xml, double escala_xml) {
        const VistaPlaca::Ajuste a = vista_->ajuste(id);
        DisposicionXml::Placa p;
        p.id = id;
        p.fichero = fichero;
        p.colocada = d.sistema && a.fija;
        p.x = decima(a.pos_mm.x());
        p.y = decima(a.pos_mm.y());
        const int giro = (giro_xml + a.giro) % 360;
        if (giro != giro_xml) p.giro = giro;
        if (a.escala != escala_xml) p.escala = a.escala;
        d.placas.push_back(p);
    };
    if (d.sistema)
        for (const SubPlacaGui& s : placa_.placas) una(s.id, s.fichero, s.giro, s.escala);
    else
        una(QString(), QString(), placa_.giro, placa_.escala);
    const QJsonObject lineas = vista_->disposicion().value(QStringLiteral("lineas")).toObject();
    for (auto it = lineas.constBegin(); it != lineas.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        RutaGui r;
        r.linea = it.key();
        r.horizontal = o.value(QStringLiteral("eje")).toString() != QLatin1String("v");
        for (const QJsonValue& v : o.value(QStringLiteral("codos")).toArray())
            r.codos.push_back(decima(v.toDouble()));
        d.rutas.push_back(r);
    }
    return d;
}

void VistaIlustracion::pon_ruta_xml(const QString& ruta)
{
    ruta_xml_ = ruta;
    guardar_xml_->setEnabled(edicion() && !ruta.isEmpty());
    guardar_xml_->setToolTip(ruta.isEmpty()
                                 ? tr("Solo si esta ventana lanzo mcu-sim: entonces sabe donde "
                                      "esta el XML")
                                 : tr("Escribir lo colocado en %1").arg(ruta));
}

void VistaIlustracion::xml_guardado()
{
    xml_escrito_ = true;
    cambiada_ = false;
}

QString VistaIlustracion::copia_xml()
{
    const QString t = texto_disposicion(para_xml(), placa_.nombre);
    if (QClipboard* c = QGuiApplication::clipboard()) c->setText(t);
    emit dice(tr("La disposicion, como XML, en el portapapeles: pegala en el fichero"));
    return t;
}

void VistaIlustracion::termina_edicion()
{
    if (edicion_->isChecked()) edicion_->setChecked(false);
}

void VistaIlustracion::activa_mandos(bool si)
{
    activos_ = si;
    vista_->activa_mandos(si);
}

InformeDibujo VistaIlustracion::informe(const QString& placa_id) const
{
    VistaPlaca* v = vista(placa_id);
    return v ? v->informe(placa_id) : InformeDibujo();
}

} // namespace mcusim
