#include "visor_ondas.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <cmath>

namespace mcusim {

using namespace proto;

VisorOndas::VisorOndas(QWidget* padre) : QWidget(padre)
{
    setMinimumHeight(120);
    setMouseTracking(false);
    setFocusPolicy(Qt::ClickFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

QString VisorOndas::tiempo(double t, int dec)
{
    const double a = std::fabs(t);
    struct U { double f; const char* n; };
    static const U us[] = {{1e12, "s"}, {1e9, "ms"}, {1e6, "µs"}, {1e3, "ns"}, {1, "ps"}};
    for (const U& u : us)
        if (a >= u.f || u.f == 1) {
            QString s = QString::number(t / u.f, 'f', dec);
            if (s.contains(QLatin1Char('.'))) {
                while (s.endsWith(QLatin1Char('0'))) s.chop(1);
                if (s.endsWith(QLatin1Char('.'))) s.chop(1);
            }
            return s + QLatin1Char(' ') + QString::fromUtf8(u.n);
        }
    return QString();
}

double VisorOndas::x_de(double t) const { return ANCHO_NOMBRES + (t - t0_) / ancho_ * ancho_ondas(); }
double VisorOndas::t_de(double x) const { return t0_ + (x - ANCHO_NOMBRES) / ancho_ondas() * ancho_; }

int VisorOndas::n_filas() const
{
    int n = h_ ? h_->n_sondas() : 0;
    for (int i = 0; dec_ && i < dec_->size(); ++i) n += (*dec_)[i].decodificador().filas().size();
    return n;
}

bool VisorOndas::fila_decodificada(int k, int& i, int& f) const
{
    int j = k - (h_ ? h_->n_sondas() : 0);
    if (j < 0 || !dec_) return false;
    for (i = 0; i < dec_->size(); ++i) {
        const int n = (*dec_)[i].decodificador().filas().size();
        if (j < n) {
            f = j;
            return true;
        }
        j -= n;
    }
    return false;
}

const QVector<Trama>* VisorOndas::tramas(int k) const
{
    int i, f;
    if (!fila_decodificada(k, i, f)) return nullptr;
    const auto& filas = (*dec_)[i].filas();
    static const QVector<Trama> nada;
    return f < filas.size() ? &filas[f] : &nada;
}

const QVector<Paquete>* VisorOndas::paquetes(int k) const
{
    int i, f;
    if (!fila_decodificada(k, i, f) || !(*dec_)[i].decodificador().superior()) return nullptr;
    return &(*dec_)[i].mensajes();
}

QRect VisorOndas::fila(int k) const
{
    int y = ALTO_EJE;
    const int ns = h_ ? h_->n_sondas() : 0;
    for (int j = 0; j < n_filas(); ++j) {
        const int a = j >= ns ? ALTO_DECODIFICADA : h_->analogica(j) ? ALTO_ANALOGICA : ALTO_DIGITAL;
        if (j == k) return QRect(0, y, width(), a);
        y += a;
    }
    return QRect();
}

int VisorOndas::fila_en(int y) const
{
    for (int j = 0; j < n_filas(); ++j)
        if (fila(j).contains(QPoint(1, y))) return j;
    return -1;
}

void VisorOndas::pon_vista(double t0, double t1)
{
    if (t1 <= t0) t1 = t0 + 1;
    t0_ = t0;
    ancho_ = std::max(t1 - t0, 10.0);   // 10 ps es lo más cerca
    emit vista_cambiada();
    update();
}

void VisorOndas::ajusta()
{
    if (!h_ || h_->t_hasta() <= h_->t_inicio()) return;
    seguir_ = false;
    const double a = double(h_->t_hasta() - h_->t_inicio());
    pon_vista(double(h_->t_inicio()), double(h_->t_inicio()) + a * 1.02);
}

void VisorOndas::sigue()
{
    if (!h_) return;
    const double fin = double(h_->t_hasta());
    if (fin > t1() || fin < t0_) {
        t0_ = std::max(double(h_->t_inicio()), fin - ancho_ * 0.98);
        emit vista_cambiada();
    }
}

void VisorOndas::actualiza()
{
    if (seguir_) sigue();
    update();
}

void VisorOndas::zoom(double f, double tc)
{
    const double a = std::max(ancho_ * f, 10.0);
    const double r = (tc - t0_) / ancho_;
    pon_vista(tc - r * a, tc - r * a + a);
}

void VisorOndas::resizeEvent(QResizeEvent*) { update(); }

void VisorOndas::wheelEvent(QWheelEvent* e)
{
    const double pasos = e->angleDelta().y() / 120.0;
    if (pasos == 0) return;
    seguir_ = false;
    zoom(std::pow(0.8, pasos), t_de(e->position().x()));
    e->accept();
}

double VisorOndas::pega(int k, double t) const
{
    if (!h_ || k < 0) return t;
    if (const QVector<Paquete>* pq = paquetes(k)) {
        // En una de segundo nivel, al principio o al final de un mensaje o de un campo
        const double px = 6.0 / ancho_ondas() * ancho_;
        double mejor = t, dist = px;
        auto it = std::lower_bound(pq->begin(), pq->end(), t - px,
                                   [](const Paquete& a, double x) { return a.t1 < x; });
        for (; it != pq->end() && it->t0 <= t + px; ++it) {
            for (double b : {it->t0, it->t1})
                if (std::fabs(b - t) <= dist) { mejor = b; dist = std::fabs(b - t); }
            for (const Campo& c : it->campos)
                for (double b : {c.t0, c.t1})
                    if (std::fabs(b - t) <= dist) { mejor = b; dist = std::fabs(b - t); }
        }
        return mejor;
    }
    if (const QVector<Trama>* tr = tramas(k)) {
        // En una fila de un decodificador, al principio o al final de una trama
        const double px = 6.0 / ancho_ondas() * ancho_;
        double mejor = t, dist = px;
        auto it = std::lower_bound(tr->begin(), tr->end(), t - px,
                                   [](const Trama& a, double x) { return a.t1 < x; });
        for (; it != tr->end() && it->t0 <= t + px; ++it)
            for (double b : {it->t0, it->t1})
                if (std::fabs(b - t) <= dist) { mejor = b; dist = std::fabs(b - t); }
        return mejor;
    }
    if (k >= h_->n_sondas() || h_->analogica(k)) return t;
    const double px = 6.0 / ancho_ondas() * ancho_;
    const double d = h_->flanco(k, t, false), a = h_->flanco(k, t, true);
    double mejor = t, dist = px;
    if (d >= 0 && d - t <= dist) { mejor = d; dist = d - t; }
    if (a >= 0 && t - a <= dist) mejor = a;
    return mejor;
}

void VisorOndas::mousePressEvent(QMouseEvent* e)
{
    const int x = int(e->position().x()), y = int(e->position().y());
    if (x < ANCHO_NOMBRES) {
        const int k = fila_en(y);
        if (k >= 0) elige(k);
        return;
    }
    // Un clic pone un cursor; arrastrar, desplaza: se decide al soltar
    pulsado_ = e->button();
    mods_ = e->modifiers();
    arrastra_ = false;
    x_arrastre_ = x;
    y_pulsado_ = y;
    t0_arrastre_ = t0_;
}

void VisorOndas::mouseMoveEvent(QMouseEvent* e)
{
    if (pulsado_ == Qt::NoButton) return;
    const double dx = e->position().x() - x_arrastre_;
    if (!arrastra_ && std::fabs(dx) < 4) return;
    arrastra_ = true;
    seguir_ = false;
    t0_ = t0_arrastre_ - dx / ancho_ondas() * ancho_;
    emit vista_cambiada();
    update();
}

void VisorOndas::mouseReleaseEvent(QMouseEvent*)
{
    const Qt::MouseButton b = pulsado_;
    pulsado_ = Qt::NoButton;
    if (arrastra_ || b == Qt::NoButton) { arrastra_ = false; return; }
    const int k = fila_en(y_pulsado_);
    const double t = pega(k, t_de(x_arrastre_));
    if (b == Qt::RightButton || (b == Qt::LeftButton && (mods_ & Qt::ShiftModifier))) cb_ = t;
    else if (b == Qt::LeftButton) ca_ = t;
    else return;
    if (k >= 0 && k != elegida_) elige(k);
    emit cursores();
    update();
}

// --- Pintar ------------------------------------------------------------------
void VisorOndas::pinta_eje(QPainter& p)
{
    const QColor fondo = palette().color(QPalette::Window);
    p.fillRect(0, 0, width(), ALTO_EJE, fondo.darker(105));
    p.setPen(palette().color(QPalette::WindowText));
    // Una marca cada 1, 2 o 5 por potencia de diez, unos 90 px como poco
    const double minimo = ancho_ * 90.0 / ancho_ondas();
    double paso = std::pow(10.0, std::floor(std::log10(minimo)));
    for (double m : {1.0, 2.0, 5.0, 10.0})
        if (paso * m >= minimo) { paso *= m; break; }
    const double primero = std::ceil(t0_ / paso) * paso;
    for (double t = primero; t <= t1(); t += paso) {
        const double x = x_de(t);
        p.drawLine(QPointF(x, ALTO_EJE - 6), QPointF(x, ALTO_EJE));
        p.drawText(QPointF(x + 3, ALTO_EJE - 8), tiempo(t, 3));
    }
    p.drawLine(0, ALTO_EJE - 1, width(), ALTO_EJE - 1);
}

void VisorOndas::pinta_digital(QPainter& p, int k, const QRect& r)
{
    const double y1 = r.top() + 5, y0 = r.bottom() - 5, ym = (y0 + y1) / 2;
    const int w = ancho_ondas();
    const QColor verde(0, 150, 70), amarillo(200, 150, 0), denso(0, 150, 70, 120);
    QPainterPath linea, z;
    bool hay_ant = false;
    double y_ant = 0;
    for (int c = 0; c < w; ++c) {
        const double x = ANCHO_NOMBRES + c;
        const double ta = t_de(x), tb = t_de(x + 1);
        const int ia = h_->indice(k, ta), ib = h_->indice(k, tb);
        if (ib < 0) { hay_ant = false; continue; }
        if (ib - ia > 1) {
            // Más de un cambio en esta columna: una barra
            p.fillRect(QRectF(x, y1, 1, y0 - y1), denso);
            hay_ant = false;
            continue;
        }
        const HistoriaOndas::Valor v = h_->valor(k, tb);
        const double y = v.z() ? ym : (v.clase == CC_1 ? y1 : y0);
        QPainterPath& camino = v.z() ? z : linea;
        if (hay_ant && y != y_ant) linea.moveTo(x, y_ant), linea.lineTo(x, y);
        camino.moveTo(x, y);
        camino.lineTo(x + 1, y);
        hay_ant = true;
        y_ant = y;
    }
    p.setPen(QPen(verde, 1.5));
    p.drawPath(linea);
    p.setPen(QPen(amarillo, 1.5));
    p.drawPath(z);
}

void VisorOndas::pinta_analogica(QPainter& p, int k, const QRect& r)
{
    double mn = 0, mx = 0;
    if (!h_->extremos(k, t0_, t1(), mn, mx)) return;
    if (mx - mn < 1e-12) { mn -= 0.5; mx += 0.5; }
    const double m = (mx - mn) * 0.08;
    mn -= m;
    mx += m;
    const double ya = r.top() + 4, yb = r.bottom() - 4;
    auto y_de = [&](double v) { return yb - (v - mn) / (mx - mn) * (yb - ya); };
    // Como un osciloscopio: en cada columna de píxeles, del mínimo al máximo
    // de lo que cae en ella -los escalones, los picos y los extremos de cada
    // tramo-. Las columnas vecinas comparten su borde, así que la traza sale
    // seguida; y un millón de puntos cuestan lo que caben en las columnas
    const QColor azul(30, 100, 200);
    const int w = ancho_ondas();
    for (int c = 0; c < w; ++c) {
        const double x = ANCHO_NOMBRES + c;
        double lo = 0, hi = 0;
        if (!h_->extremos(k, t_de(x), t_de(x + 1), lo, hi)) continue;
        const double ylo = y_de(lo), yhi = y_de(hi);
        p.fillRect(QRectF(x, yhi - 0.75, 1.0, std::max(ylo - yhi, 0.0) + 1.5), azul);
    }
    p.setPen(palette().color(QPalette::Mid));
    p.drawText(QPointF(ANCHO_NOMBRES + 3, r.top() + 12), QString::number(mx - m, 'g', 4));
    p.drawText(QPointF(ANCHO_NOMBRES + 3, r.bottom() - 3), QString::number(mn + m, 'g', 4));
    // El nivel del disparo, si es de esta
    if (nivel_sonda_ == k && nivel_ >= mn && nivel_ <= mx) {
        p.setPen(QPen(QColor(230, 120, 0), 1, Qt::DotLine));
        p.drawLine(QPointF(ANCHO_NOMBRES, y_de(nivel_)), QPointF(width(), y_de(nivel_)));
    }
}

// Una fila de un decodificador: cada trama, una caja con su valor; START y
// STOP, marcas verde y roja; con más tramas que píxeles, una barra
void VisorOndas::pinta_decodificada(QPainter& p, int k, const QRect& r)
{
    const QVector<Trama>* tr = tramas(k);
    int i, f;
    if (!tr || !fila_decodificada(k, i, f)) return;
    const Decodificador& d = (*dec_)[i].decodificador();
    const double ta = t0_, tb = t1();
    auto it = std::lower_bound(tr->begin(), tr->end(), ta, [](const Trama& a, double x) { return a.t1 < x; });
    const double ya = r.top() + 4, yb = r.bottom() - 4, ym = 0.5 * (ya + yb);
    const QColor dato(200, 225, 250), direccion(225, 205, 245), roja(245, 180, 180), borde(70, 100, 150);
    double x_lleno = -1;   // hasta dónde se ha pintado una barra densa
    p.setRenderHint(QPainter::Antialiasing, true);
    for (; it != tr->end() && it->t0 <= tb; ++it) {
        const Trama& t = *it;
        const double x0 = x_de(t.t0), x1 = x_de(t.t1);
        if (t.tipo == Trama::INICIO || t.tipo == Trama::INICIO_REP || t.tipo == Trama::PARADA) {
            const bool s = t.tipo != Trama::PARADA;
            const QColor c = s ? QColor(40, 150, 60) : QColor(200, 50, 50);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(x0, ym), 4.5, 4.5);
            p.setBrush(Qt::NoBrush);
            p.setPen(c);
            p.drawText(QPointF(x0 + 6, ym + 4), d.escribe(t));
            continue;
        }
        if (x1 - x0 < 4) {
            // Demasiado estrecha: una barra que junta las vecinas
            if (x0 < x_lleno) continue;
            double xf = x1;
            auto jt = it;
            while (jt + 1 != tr->end() && x_de((jt + 1)->t0) < xf + 2 && x_de((jt + 1)->t1) - x_de((jt + 1)->t0) < 4) {
                ++jt;
                xf = x_de(jt->t1);
            }
            p.fillRect(QRectF(x0, ya, std::max(xf - x0, 1.5), yb - ya), borde.lighter(140));
            x_lleno = xf + 1;
            continue;
        }
        const double pico = std::min(4.0, 0.25 * (x1 - x0));
        QPolygonF caja;
        caja << QPointF(x0, ym) << QPointF(x0 + pico, ya) << QPointF(x1 - pico, ya) << QPointF(x1, ym)
             << QPointF(x1 - pico, yb) << QPointF(x0 + pico, yb);
        p.setPen(QPen(t.error() ? QColor(190, 40, 40) : borde, 1));
        p.setBrush(t.error() ? roja : t.tipo == Trama::DIRECCION ? direccion : dato);
        p.drawPolygon(caja);
        p.setBrush(Qt::NoBrush);
        // El valor, entero si cabe; si no, corto; si no, nada
        const double hueco = x1 - x0 - 2 * pico - 2;
        QString txt = d.escribe(t);
        if (p.fontMetrics().horizontalAdvance(txt) > hueco) txt = d.escribe(t, true);
        if (p.fontMetrics().horizontalAdvance(txt) <= hueco) {
            p.setPen(palette().color(QPalette::Text));
            p.drawText(QRectF(x0, ya, x1 - x0, yb - ya), Qt::AlignCenter, txt);
        }
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

// Una fila de segundo nivel: cada mensaje, una caja con su título; si es
// ancha, sus campos dentro, cada uno en su trozo. Discontinua si aún puede
// cambiar; roja con error
void VisorOndas::pinta_paquetes(QPainter& p, int k, const QRect& r)
{
    const QVector<Paquete>* pq = paquetes(k);
    if (!pq) return;
    const double ta = t0_, tb = t1();
    auto it = std::lower_bound(pq->begin(), pq->end(), ta, [](const Paquete& a, double x) { return a.t1 < x; });
    const double ya = r.top() + 3, yb = r.bottom() - 3;
    const QColor normal(215, 235, 210), peticion(205, 225, 250), respuesta(250, 235, 200), roja(245, 180, 180),
        borde(60, 110, 70);
    double x_lleno = -1;
    for (; it != pq->end() && it->t0 <= tb; ++it) {
        const Paquete& m = *it;
        const double x0 = x_de(m.t0), x1 = std::max(x_de(m.t1), x0 + 1.5);
        if (x1 - x0 < 4) {
            if (x0 < x_lleno) continue;
            double xf = x1;
            auto jt = it;
            while (jt + 1 != pq->end() && x_de((jt + 1)->t0) < xf + 2 && x_de((jt + 1)->t1) - x_de((jt + 1)->t0) < 4) {
                ++jt;
                xf = x_de(jt->t1);
            }
            p.fillRect(QRectF(x0, ya, std::max(xf - x0, 1.5), yb - ya), borde.lighter(150));
            x_lleno = xf + 1;
            continue;
        }
        const QRectF caja(x0, ya, x1 - x0, yb - ya);
        p.setBrush(m.error ? roja : m.clase == 1 ? peticion : m.clase == 2 ? respuesta : normal);
        p.setPen(QPen(m.error ? QColor(190, 40, 40) : borde, 1, m.abierto ? Qt::DashLine : Qt::SolidLine));
        p.drawRect(caja);
        p.setBrush(Qt::NoBrush);
        const QFontMetrics fm = p.fontMetrics();
        // Con sitio, los campos: «nombre valor» en cada uno
        bool campos = !m.campos.isEmpty();
        for (const Campo& c : m.campos) {
            const double w = x_de(c.t1) - x_de(c.t0);
            if (w < fm.horizontalAdvance(c.valor) + 6) campos = false;
        }
        if (campos) {
            for (int j = 0; j < m.campos.size(); ++j) {
                const Campo& c = m.campos[j];
                const double c0 = x_de(c.t0), c1 = x_de(c.t1);
                if (j) {
                    p.setPen(QPen(borde.lighter(130), 1, Qt::DotLine));
                    p.drawLine(QPointF(c0, ya), QPointF(c0, yb));
                }
                const QString txt = fm.horizontalAdvance(c.nombre + QLatin1Char(' ') + c.valor) + 6 <= c1 - c0
                                        ? c.nombre + QLatin1Char(' ') + c.valor : c.valor;
                p.setPen(c.error ? QColor(190, 40, 40) : palette().color(QPalette::Text));
                p.drawText(QRectF(c0, ya, c1 - c0, yb - ya), Qt::AlignCenter, txt);
            }
        } else {
            p.setPen(palette().color(QPalette::Text));
            p.drawText(caja.adjusted(3, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       fm.elidedText(m.titulo, Qt::ElideRight, int(x1 - x0 - 6)));
        }
    }
}

void VisorOndas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Base));
    pinta_eje(p);
    if (!h_) return;
    p.setRenderHint(QPainter::Antialiasing, false);
    // Los huecos, rayados
    for (const HistoriaOndas::Hueco& hu : h_->huecos()) {
        const double xa = std::max(double(ANCHO_NOMBRES), x_de(double(hu.desde)));
        const double xb = std::min(double(width()), x_de(double(hu.hasta)));
        if (xb > xa) p.fillRect(QRectF(xa, ALTO_EJE, xb - xa, height() - ALTO_EJE),
                                QBrush(QColor(200, 60, 60, 90), Qt::BDiagPattern));
    }
    for (int k = 0; k < h_->n_sondas(); ++k) {
        const QRect r = fila(k);
        if (r.top() > height()) break;
        if (k == elegida_) p.fillRect(QRect(0, r.top(), ANCHO_NOMBRES, r.height()),
                                      palette().color(QPalette::Highlight).lighter(170));
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(6, r.top(), ANCHO_NOMBRES - 10, r.height()),
                   Qt::AlignVCenter | Qt::AlignLeft, h_->nombre(k));
        p.save();
        p.setClipRect(QRect(ANCHO_NOMBRES, r.top(), ancho_ondas(), r.height()));
        if (h_->analogica(k)) pinta_analogica(p, k, r);
        else pinta_digital(p, k, r);
        p.restore();
        p.setPen(palette().color(QPalette::Midlight));
        p.drawLine(0, r.bottom(), width(), r.bottom());
    }
    // Los decodificadores, debajo
    for (int k = h_->n_sondas(); k < n_filas(); ++k) {
        const QRect r = fila(k);
        if (r.top() > height()) break;
        int i, f;
        fila_decodificada(k, i, f);
        if (k == elegida_) p.fillRect(QRect(0, r.top(), ANCHO_NOMBRES, r.height()),
                                      palette().color(QPalette::Highlight).lighter(170));
        const Decodificacion& dc = (*dec_)[i];
        p.setPen(dc.error().isEmpty() ? palette().color(QPalette::Text) : QColor(200, 40, 40));
        p.drawText(QRect(6, r.top(), ANCHO_NOMBRES - 10, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(dc.decodificador().filas().value(f), Qt::ElideMiddle,
                                              ANCHO_NOMBRES - 10));
        p.save();
        p.setClipRect(QRect(ANCHO_NOMBRES, r.top(), ancho_ondas(), r.height()));
        if (!dc.error().isEmpty()) {
            p.setPen(QColor(200, 40, 40));
            p.drawText(QRect(ANCHO_NOMBRES + 6, r.top(), ancho_ondas() - 12, r.height()),
                       Qt::AlignVCenter | Qt::AlignLeft, dc.error());
        } else if (dc.decodificador().superior()) pinta_paquetes(p, k, r);
        else pinta_decodificada(p, k, r);
        p.restore();
        p.setPen(palette().color(QPalette::Midlight));
        p.drawLine(0, r.bottom(), width(), r.bottom());
    }
    p.setPen(palette().color(QPalette::Mid));
    p.drawLine(ANCHO_NOMBRES - 1, 0, ANCHO_NOMBRES - 1, height());
    // Lo que aún no se sabe, más claro
    const double xf = x_de(double(h_->t_hasta()));
    if (xf < width()) p.fillRect(QRectF(std::max(xf, double(ANCHO_NOMBRES)), ALTO_EJE,
                                        width() - xf, height() - ALTO_EJE), QColor(128, 128, 128, 30));
    // Los cursores
    auto cursor = [&](double t, const QColor& c, const QString& n) {
        if (t < 0) return;
        const double x = x_de(t);
        if (x < ANCHO_NOMBRES || x > width()) return;
        p.setPen(QPen(c, 1, Qt::DashLine));
        p.drawLine(QPointF(x, ALTO_EJE), QPointF(x, height()));
        p.setPen(c);
        p.drawText(QPointF(x + 3, ALTO_EJE + 12), n);
    };
    // La condición de un disparo con retardo: a trazos, y abajo, una raya
    // hasta el disparo con lo que dura el retardo
    if (td_ >= 0 && tc_ >= 0 && tc_ < td_) {
        const QColor naranja(230, 120, 0);
        const double xc = x_de(tc_), xd = x_de(td_);
        p.setPen(QPen(naranja, 1, Qt::DashLine));
        if (xc >= ANCHO_NOMBRES && xc <= width()) p.drawLine(QPointF(xc, ALTO_EJE), QPointF(xc, height()));
        const double a = std::max(xc, double(ANCHO_NOMBRES)), b = std::min(xd, double(width()));
        if (b > a) {
            // Abajo, para no tapar el eje: una raya de la condición al disparo,
            // y encima lo que dura, sobre el fondo
            const double y = height() - 3;
            p.setPen(QPen(naranja, 1));
            p.drawLine(QPointF(a, y), QPointF(b, y));
            const QString r = QStringLiteral("dly ") + tiempo(td_ - tc_);
            const int w = p.fontMetrics().horizontalAdvance(r), fh = p.fontMetrics().height();
            if (b - a > w + 16) {
                const QRectF caja(0.5 * (a + b) - 0.5 * w - 3, y - fh - 1, w + 6, fh);
                p.fillRect(caja, palette().color(QPalette::Base));
                p.drawText(caja, Qt::AlignCenter, r);
            }
        }
    }
    // El disparo: una línea naranja, y un triángulo en el eje
    if (td_ >= 0) {
        const double x = x_de(td_);
        if (x >= ANCHO_NOMBRES && x <= width()) {
            const QColor naranja(230, 120, 0);
            p.setPen(QPen(naranja, 1.5));
            p.drawLine(QPointF(x, ALTO_EJE), QPointF(x, height()));
            QPolygonF tri;
            tri << QPointF(x - 5, 0) << QPointF(x + 5, 0) << QPointF(x, 8);
            p.setBrush(naranja);
            p.drawPolygon(tri);
            p.setBrush(Qt::NoBrush);
            p.drawText(QPointF(x + 6, 10), QStringLiteral("T"));
        }
    }
    cursor(ca_, QColor(30, 90, 220), QStringLiteral("A"));
    cursor(cb_, QColor(210, 40, 40), QStringLiteral("B"));
}

} // namespace mcusim
