#include "analizador.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStringListModel>
#include <QVBoxLayout>
#include <algorithm>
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
    quitar->setToolTip(tr("Quita la sonda o el decodificador elegido en el visor (un clic en su nombre)"));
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

    // El disparo
    auto* fila_d = new QHBoxLayout;
    tipo_ = new QComboBox(this);
    tipo_->setObjectName(QStringLiteral("disparo_tipo"));
    tipo_->addItems({tr("Sin disparo"), tr("Flanco"), tr("Nivel"), tr("Patrón")});
    tipo_->setToolTip(tr("Sin disparo, la vista sigue lo ultimo. Flanco: una digital que sube o "
                         "baja, o una analogica que cruza el nivel. Nivel: que este por encima o "
                         "por debajo. Patron: varias digitales a la vez"));
    sonda_disparo_ = new QComboBox(this);
    sonda_disparo_->setObjectName(QStringLiteral("disparo_sonda"));
    sonda_disparo_->setMinimumContentsLength(10);
    sentido_ = new QComboBox(this);
    sentido_->setObjectName(QStringLiteral("disparo_sentido"));
    nivel_ = new QDoubleSpinBox(this);
    nivel_->setObjectName(QStringLiteral("disparo_nivel"));
    nivel_->setRange(-1e6, 1e6);
    nivel_->setDecimals(3);
    nivel_->setValue(1.65);
    nivel_->setToolTip(tr("El nivel de una analogica; una digital, alta o baja"));
    patron_ = new QLineEdit(this);
    patron_->setObjectName(QStringLiteral("disparo_patron"));
    patron_->setPlaceholderText(tr("ck=1 rst=0 dir=X"));
    patron_->setMinimumWidth(140);
    patron_->setToolTip(tr("Cada digital a 0, a 1 o X (no importa); dispara cuando empieza a cumplirse"));
    retardo_ = new QLineEdit(this);
    retardo_->setObjectName(QStringLiteral("disparo_retardo"));
    retardo_->setPlaceholderText(tr("dly"));
    retardo_->setMaximumWidth(90);
    retardo_->setToolTip(tr("Retardo (dly): el disparo se hace efectivo este tiempo despues de "
                            "cumplirse la condicion: 1ms, 250us, 40ns. En el patron tambien vale "
                            "dly=1ms"));
    modo_disparo_ = new QComboBox(this);
    modo_disparo_->setObjectName(QStringLiteral("disparo_modo"));
    modo_disparo_->addItems({tr("Único"), tr("Normal"), tr("Automático")});
    modo_disparo_->setCurrentIndex(1);
    modo_disparo_->setToolTip(tr("Unico: el primero, y para. Normal: cada uno, y sin disparo se queda "
                                 "el ultimo. Automatico: si en una vista no llega, enseña lo ultimo"));
    antes_ = new QSpinBox(this);
    antes_->setObjectName(QStringLiteral("disparo_antes"));
    antes_->setRange(0, 100);
    antes_->setValue(50);
    antes_->setSuffix(tr(" % antes"));
    antes_->setToolTip(tr("La parte de la vista antes del disparo"));
    marcha_ = new QPushButton(tr("Parado"), this);
    marcha_->setObjectName(QStringLiteral("disparo_marcha"));
    marcha_->setCheckable(true);
    marcha_->setToolTip(tr("En marcha, busca el disparo; parado, la vista se queda quieta"));
    para_ = new QCheckBox(tr("Parar la simulación"), this);
    para_->setObjectName(QStringLiteral("disparo_para"));
    para_->setToolTip(tr("El modelo se pone en pausa en el disparo -el efectivo, con su dly-, "
                         "en su mismo picosegundo. Uno cada vez que se arma: «En marcha» lo vuelve a armar"));
    estado_ = new QLabel(this);
    estado_->setObjectName(QStringLiteral("disparo_estado"));
    fila_d->addWidget(new QLabel(tr("Disparo:"), this));
    fila_d->addWidget(tipo_);
    fila_d->addWidget(sonda_disparo_);
    fila_d->addWidget(sentido_);
    fila_d->addWidget(nivel_);
    fila_d->addWidget(patron_, 2);
    fila_d->addWidget(retardo_);
    fila_d->addWidget(modo_disparo_);
    fila_d->addWidget(antes_);
    fila_d->addWidget(marcha_);
    fila_d->addWidget(para_);
    fila_d->addStretch(1);
    v->addLayout(fila_d);
    // Lo que dice el disparo, en su linea: con el modelo detras, no cabe al lado
    v->addWidget(estado_);

    // Los decodificadores (fase F)
    auto* fila_dec = new QHBoxLayout;
    dec_texto_ = new QLineEdit(this);
    dec_texto_->setObjectName(QStringLiteral("decodificador"));
    dec_texto_->setPlaceholderText(tr("uart rx=PA2 baud=115200 8N1   ·   spi sclk=PA5 mosi=PA7 miso=PA6 "
                                      "modo=0   ·   i2c scl=PB6 sda=PB7"));
    dec_texto_->setToolTip(tr("Un decodificador: uart (rx, baud, 8N1, inv, msb), spi (sclk, mosi, miso, "
                              "cs, modo=0..3, bits, lsb, csalto) o i2c (scl, sda); y ver=hex, ascii, "
                              "dec o bin. Usa sondas digitales; las que falten se añaden. Cada uno se "
                              "queda con un id (uart1, spi1...) que otro puede leer encima: modbus "
                              "de=uart1 [gap=2.5]; registros de=spi1 [dc=SONDA] [rw=bit7|no] [inc=bit6] "
                              "[valor=16] [le], tambien de=i2c1; st7735 de=registros1. Se quita con "
                              "«Quitar», eligiendo su fila en el visor, y con él los que leen de él"));
    auto* dec_anade = new QPushButton(tr("Decodificar"), this);
    dec_anade->setObjectName(QStringLiteral("decodificar"));
    auto* dec_exporta = new QPushButton(tr("Exportar tramas..."), this);
    dec_exporta->setToolTip(tr("Todas las tramas decodificadas, en CSV"));
    fila_dec->addWidget(new QLabel(tr("Decodificar:"), this));
    fila_dec->addWidget(dec_texto_, 1);
    fila_dec->addWidget(dec_anade);
    fila_dec->addWidget(dec_exporta);
    de_placa_ = new QPushButton(tr("Los de la placa"), this);
    de_placa_->setObjectName(QStringLiteral("de_la_placa"));
    de_placa_->setToolTip(tr("Vuelve a las sondas, los decodificadores y el disparo que trae la placa "
                             "en su <analizador>, olvidando los cambios guardados"));
    de_placa_->setEnabled(false);
    fila_dec->addWidget(de_placa_);
    connect(de_placa_, &QPushButton::clicked, this, &Analizador::pide_los_de_la_placa);
    v->addLayout(fila_dec);
    auto anade_dec = [this] {
        QString e;
        if (anade_decodificador(dec_texto_->text(), &e)) dec_texto_->clear();
        else estado_->setText(tr("Decodificar: %1").arg(e));
    };
    connect(dec_anade, &QPushButton::clicked, this, anade_dec);
    connect(dec_texto_, &QLineEdit::returnPressed, this, anade_dec);
    connect(dec_exporta, &QPushButton::clicked, this, &Analizador::exporta_tramas_con_dialogo);

    visor_ = new VisorOndas(this);
    visor_->pon_decodificaciones(&dec_);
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
    connect(quitar, &QPushButton::clicked, this, [this] {
        // La fila elegida es de una sonda o de un decodificador
        int i, f;
        if (visor_->fila_decodificada(visor_->elegida(), i, f)) quita_decodificador(i);
        else quita(visor_->elegida());
    });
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
    auto cambia = [this] {
        const Disparo::Tipo t = Disparo::Tipo(tipo_->currentIndex());
        sonda_disparo_->setVisible(t == Disparo::FLANCO || t == Disparo::NIVEL);
        sentido_->setVisible(t == Disparo::FLANCO || t == Disparo::NIVEL);
        nivel_->setVisible(t == Disparo::FLANCO || t == Disparo::NIVEL);
        patron_->setVisible(t == Disparo::PATRON);
        retardo_->setEnabled(t != Disparo::LIBRE);
        modo_disparo_->setEnabled(t != Disparo::LIBRE);
        antes_->setEnabled(t != Disparo::LIBRE);
        marcha_->setEnabled(t != Disparo::LIBRE);
        para_->setEnabled(t != Disparo::LIBRE);
        // Un nivel: por encima o por debajo
        const int i = sentido_->currentIndex();
        const QSignalBlocker b(sentido_);
        sentido_->clear();
        if (t == Disparo::NIVEL) sentido_->addItems({tr("Por encima"), tr("Por debajo")});
        else sentido_->addItems({tr("Sube"), tr("Baja"), tr("Las dos")});
        sentido_->setCurrentIndex(std::clamp(i, 0, sentido_->count() - 1));
        arma();
    };
    connect(tipo_, &QComboBox::currentIndexChanged, this, cambia);
    connect(sonda_disparo_, &QComboBox::currentIndexChanged, this, &Analizador::arma);
    connect(sentido_, &QComboBox::currentIndexChanged, this, &Analizador::arma);
    connect(nivel_, &QDoubleSpinBox::valueChanged, this, &Analizador::arma);
    connect(patron_, &QLineEdit::editingFinished, this, &Analizador::arma);
    connect(retardo_, &QLineEdit::editingFinished, this, &Analizador::arma);
    connect(modo_disparo_, &QComboBox::currentIndexChanged, this, &Analizador::arma);
    connect(antes_, &QSpinBox::valueChanged, this, [this] {
        avisa_disparo();
        disparador_.pon_antes(antes_->value() / 100.0);
        // Lo que se enseña se mueve con la posición; lo demás sigue igual
        if (disparador_.t_disparo() >= 0) {
            const double a = visor_->t1() - visor_->t0();
            visor_->pon_vista(disparador_.t_disparo() - a * disparador_.antes(),
                              disparador_.t_disparo() - a * disparador_.antes() + a);
        }
    });
    connect(marcha_, &QPushButton::toggled, this, [this](bool si) {
        if (si) arma();
        else {
            disparador_.para();
            arma_modelo();
        }
        pinta_estado();
    });
    connect(para_, &QCheckBox::toggled, this, [this] {
        arma_modelo();
        pinta_estado();
        avisa_disparo();
    });
    cambia();
    pinta_lista();
    pon_medidas();
}

// --- El disparo ---------------------------------------------------------------
Disparo Analizador::disparo() const
{
    Disparo d;
    d.tipo = Disparo::Tipo(tipo_->currentIndex());
    d.sentido = Disparo::Sentido(std::max(sentido_->currentIndex(), 0));
    d.sonda = sonda_disparo_->currentText();
    d.nivel = nivel_->value();
    Disparo::lee_tiempo(retardo_->text().isEmpty() ? QStringLiteral("0") : retardo_->text(), d.retardo_ps);
    // El dly del patron, si lo dice, manda
    if (d.tipo == Disparo::PATRON) Disparo::lee_patron(patron_->text(), d.patron, nullptr, &d.retardo_ps);
    else Disparo::lee_patron(patron_->text(), d.patron);
    return d;
}

void Analizador::pon_disparo(const Disparo& d)
{
    {
        const QSignalBlocker b1(tipo_), b2(sonda_disparo_), b3(nivel_), b4(patron_);
        tipo_->setCurrentIndex(int(d.tipo));
        rellena_sondas_disparo();
        const int i = sonda_disparo_->findText(d.sonda);
        if (i >= 0) sonda_disparo_->setCurrentIndex(i);
        nivel_->setValue(d.nivel);
        patron_->setText(d.texto_patron());
        retardo_->setText(d.retardo_ps > 0 ? Disparo::texto_tiempo(d.retardo_ps) : QString());
    }
    // Las listas, los visibles y armarlo, como si se hubiera elegido a mano
    emit tipo_->currentIndexChanged(tipo_->currentIndex());
    const QSignalBlocker b(sentido_);
    sentido_->setCurrentIndex(std::min(int(d.sentido), sentido_->count() - 1));
    arma();
}

Disparador::Modo Analizador::modo_disparo() const { return Disparador::Modo(modo_disparo_->currentIndex()); }
void Analizador::pon_modo_disparo(Disparador::Modo m) { modo_disparo_->setCurrentIndex(int(m)); }
void Analizador::pon_antes(int por_ciento) { antes_->setValue(por_ciento); }
void Analizador::pon_en_marcha(bool si) { marcha_->setChecked(si); }
bool Analizador::en_marcha() const { return disparador_.en_marcha(); }

void Analizador::pon_parar(bool si) { para_->setChecked(si); }
bool Analizador::parar() const { return para_->isChecked(); }

// Fase E: el disparo, también al modelo, si se quiere parar la simulación y
// hay disparo en marcha; si no, se desarma la que hubiera
void Analizador::arma_modelo()
{
    error_para_.clear();
    const bool quiere = para_->isChecked() && disparador_.disparo().tipo != Disparo::LIBRE &&
                        disparador_.en_marcha() && modelo_ && h_.n_sondas() > 0;
    proto::CabParaSi c{};
    QVector<proto::PatronParaSi> p;
    if (quiere && para_si_de(h_, disparador_.disparo(), ++id_para_, c, p, &error_para_)) {
        parada_tc_ = parada_tp_ = -1;
        para_armada_ = true;
        emit pide_parada(c, p);
        return;
    }
    if (para_armada_) {
        para_si_de(h_, Disparo{}, ++id_para_, c, p);
        para_armada_ = false;
        emit pide_parada(c, p);
    }
}

void Analizador::parada_del_modelo(quint32 id, quint64 t_condicion_ps, quint64 t_parada_ps)
{
    if (id != id_para_) return;
    para_armada_ = false;
    parada_tc_ = double(t_condicion_ps);
    parada_tp_ = double(t_parada_ps);
    pinta_estado();
}

void Analizador::rellena_sondas_disparo()
{
    const QString antes = sonda_disparo_->currentText();
    const QSignalBlocker b(sonda_disparo_);
    sonda_disparo_->clear();
    for (const QString& s : sondas_) sonda_disparo_->addItem(s.section(QLatin1Char(':'), 0, 0));
    const int i = sonda_disparo_->findText(antes);
    if (i >= 0) sonda_disparo_->setCurrentIndex(i);
}

// Lo que dicen los controles, al disparador; y a buscar desde el final de lo
// que hay. Sin disparo, la vista vuelve a seguir lo último
void Analizador::arma()
{
    const Disparo d = disparo();
    disparador_.pon(d);
    disparador_.pon_modo(modo_disparo());
    disparador_.pon_antes(antes_->value() / 100.0);
    if (d.tipo == Disparo::LIBRE) {
        disparador_.para();
        visor_->pon_disparo(-1);
        {
            const QSignalBlocker b(marcha_);
            marcha_->setChecked(false);
            marcha_->setText(tr("Parado"));
        }
        seguir_->setEnabled(true);
        arma_modelo();
        pinta_estado();
        avisa_disparo();
        return;
    }
    seguir_->setChecked(false);
    seguir_->setEnabled(false);
    visor_->pon_seguir(false);
    {
        const QSignalBlocker b(marcha_);
        marcha_->setChecked(true);
    }
    disparador_.arma(h_.vacia() ? double(h_.t_inicio()) : double(h_.t_hasta()));
    visor_->pon_disparo(-1);
    arma_modelo();
    mira_disparo();
    avisa_disparo();
}

// Fase G: si la fila del disparo ha cambiado, se dice (la ventana la guarda)
void Analizador::avisa_disparo()
{
    if (poniendo_) return;
    const ConfigDisparo c = config_disparo();
    if (c == ultimo_disparo_) return;
    ultimo_disparo_ = c;
    emit cambia_disparo(c);
}

ConfigDisparo Analizador::config_disparo() const
{
    ConfigDisparo c;
    c.d = disparo();
    c.modo = modo_disparo();
    c.antes = antes_->value();
    c.para = para_->isChecked();
    return c;
}

void Analizador::pon_config_disparo(const ConfigDisparo& c)
{
    poniendo_ = true;
    pon_modo_disparo(c.modo);
    pon_antes(c.antes);
    pon_parar(c.para);
    pon_disparo(c.d);
    poniendo_ = false;
    ultimo_disparo_ = config_disparo();
}

void Analizador::pon_hay_de_placa(bool si) { de_placa_->setEnabled(si); }

void Analizador::mira_disparo()
{
    double t0 = 0;
    const double ancho = visor_->t1() - visor_->t0();
    if (disparador_.mira(h_, ancho, t0)) visor_->pon_vista(t0, t0 + ancho);
    const Disparo& d = disparador_.disparo();
    const int k = d.tipo == Disparo::FLANCO || d.tipo == Disparo::NIVEL ? sonda_de(h_, d.sonda) : -1;
    visor_->pon_disparo(disparador_.t_disparo(), k >= 0 && h_.analogica(k) ? k : -1, d.nivel,
                        disparador_.t_condicion());
    pinta_estado();
}

QString Analizador::estado_disparo() const { return estado_->text(); }

void Analizador::pinta_estado()
{
    const Disparo& d = disparador_.disparo();
    {
        const QSignalBlocker b(marcha_);
        marcha_->setChecked(disparador_.en_marcha());
        marcha_->setText(disparador_.en_marcha() ? tr("En marcha") : tr("Parado"));
    }
    // El nivel solo cuenta en una analogica; una digital, alta o baja
    const int kd = sonda_de(h_, d.sonda);
    nivel_->setEnabled(kd < 0 || h_.analogica(kd));
    QString t;
    if (tipo_->currentIndex() == Disparo::LIBRE) t = QString();
    else if ((d.tipo == Disparo::FLANCO || d.tipo == Disparo::NIVEL) && !h_.vacia() &&
             sonda_de(h_, d.sonda) < 0)
        t = tr("«%1» no se captura").arg(d.sonda);
    else if (d.tipo == Disparo::PATRON && d.patron.isEmpty()) {
        QVector<QPair<QString, int>> p;
        QString e;
        Disparo::lee_patron(patron_->text(), p, &e);
        t = tr("El patron: %1").arg(e);
    } else if (double ps = 0; !retardo_->text().isEmpty() && !Disparo::lee_tiempo(retardo_->text(), ps))
        t = tr("dly: «%1» no es un tiempo (1ms, 250us, 40ns)").arg(retardo_->text());
    else if (disparador_.t_disparo() >= 0 && disparador_.t_condicion() < disparador_.t_disparo())
        t = tr("Disparo en %1, %2 después de la condición (%3)")
                .arg(VisorOndas::tiempo(disparador_.t_disparo()),
                     VisorOndas::tiempo(disparador_.t_disparo() - disparador_.t_condicion()))
                .arg(disparador_.disparos());
    else if (disparador_.t_disparo() >= 0)
        t = tr("Disparo en %1 (%2)").arg(VisorOndas::tiempo(disparador_.t_disparo()))
                .arg(disparador_.disparos());
    else if (disparador_.estado() == Disparador::SIN_DISPARO)
        t = tr("Sin disparo: lo ultimo");
    else if (disparador_.en_marcha()) t = tr("Esperando el disparo...");
    else t = tr("Parado");
    // Fase E: lo del modelo, detrás
    if (!error_para_.isEmpty()) t += tr(" · no se puede parar la simulación: %1").arg(error_para_);
    else if (parada_tp_ >= 0)
        t += tr(" · simulación parada en %1").arg(VisorOndas::tiempo(parada_tp_)) +
             (parada_tp_ > parada_tc_ ? tr(" (condición en %1)").arg(VisorOndas::tiempo(parada_tc_)) : QString());
    else if (para_armada_) t += tr(" · parará la simulación");
    estado_->setText(t);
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

void Analizador::pon_modelo(bool si)
{
    capturar_->setEnabled(si);
    modelo_ = si;
    if (!si) para_armada_ = false;
}

void Analizador::pinta_lista()
{
    if (sonda_disparo_) rellena_sondas_disparo();
    lista_->setText(sondas_.isEmpty()
                        ? tr("Sin sondas: escribe una arriba -un nodo o PIEZA.OBSERVABLE- y pulsa Añadir")
                        : tr("Sondas: %1").arg(sondas_.join(QStringLiteral(", "))));
}

void Analizador::empieza(quint32 id)
{
    h_.empieza(id, sondas_);
    for (Decodificacion& d : dec_) d.olvida();
    visor_->pon_historia(&h_);
    visor_->pon_cursores(-1, -1);
    visor_->pon_vista(0, 1e9);
    visor_->pon_seguir(seguir_->isChecked());
    // Con disparo en marcha, se busca desde el principio de lo nuevo
    if (disparador_.disparo().tipo != Disparo::LIBRE && disparador_.en_marcha()) arma();
    pon_medidas();
}

void Analizador::llegan(quint32 captura, quint64 t_desde, quint64 t_hasta, quint64 hueco_desde,
                        quint64 hueco_hasta, const std::vector<proto::Cambio>& regs)
{
    h_.anade(captura, t_desde, t_hasta, hueco_desde, hueco_hasta, regs);
    decodifica();
    if (disparador_.en_marcha()) mira_disparo();
    visor_->actualiza();
}

// --- Los decodificadores (fase F) ---------------------------------------------
bool Analizador::anade_decodificador(const QString& texto, QString* error)
{
    Decodificador d;
    if (!Decodificador::lee(texto, d, error)) return false;
    // El mismo, con otro id o sin él, no
    auto sin_id = [](Decodificador x) {
        x.id.clear();
        return x.texto();
    };
    for (const Decodificacion& x : dec_)
        if (sin_id(x.decodificador()) == sin_id(d)) {
            if (error) *error = tr("ya esta: %1").arg(x.decodificador().texto());
            return false;
        }
    // El de abajo, antes: se decodifican en orden
    if (d.superior()) {
        bool hay = false;
        for (const Decodificacion& x : dec_) hay = hay || x.decodificador().id == d.de;
        if (!hay) {
            if (error) *error = tr("no hay ningun decodificador con id=%1: añádelo antes").arg(d.de);
            return false;
        }
    }
    // Sin id, uno: el tipo y un número que no esté, para poder leerlo encima
    if (d.id.isEmpty()) {
        for (int n = 1; d.id.isEmpty(); ++n) {
            const QString t = d.nombre_tipo();
            const QString c = t + (t.back().isDigit() ? QStringLiteral("_") : QString()) + QString::number(n);
            bool usado = false;
            for (const Decodificacion& x : dec_) usado = usado || x.decodificador().id == c;
            if (!usado) d.id = c;
        }
    } else
        for (const Decodificacion& x : dec_)
            if (x.decodificador().id == d.id) {
                if (error) *error = tr("ya hay uno con id=%1").arg(d.id);
                return false;
            }
    // Las sondas que usa y no se capturan, a la lista: se pediran con la
    // proxima captura
    bool nuevas = false;
    for (const QString& s : d.sondas())
        if (!sondas_.contains(s) && sonda_de(h_, s) < 0) {
            sondas_ << s;
            nuevas = true;
        }
    if (nuevas) {
        pinta_lista();
        emit cambian_sondas(sondas_, completa());
    }
    dec_.append(Decodificacion(d));
    dec_.last().actualiza(h_, &dec_);
    visor_->update();
    emit cambian_decodificadores(decodificadores());
    pon_medidas();
    return true;
}

void Analizador::quita_decodificador(int i)
{
    if (i < 0 || i >= dec_.size()) return;
    // Y los que leen de él, y los que leen de esos
    QStringList ids{dec_[i].decodificador().id};
    dec_.remove(i);
    for (int j = 0; j < dec_.size();) {
        const Decodificador& d = dec_[j].decodificador();
        if (d.superior() && !d.de.isEmpty() && ids.contains(d.de)) {
            if (!d.id.isEmpty()) ids << d.id;
            dec_.remove(j);
        } else ++j;
    }
    visor_->elige(std::min(visor_->elegida(), std::max(visor_->n_filas() - 1, 0)));
    visor_->update();
    emit cambian_decodificadores(decodificadores());
}

QStringList Analizador::decodificadores() const
{
    QStringList l;
    for (const Decodificacion& d : dec_) l << d.decodificador().texto();
    return l;
}

void Analizador::pon_decodificadores(const QStringList& l)
{
    dec_.clear();
    for (const QString& t : l) {
        Decodificador d;
        if (Decodificador::lee(t, d)) dec_.append(Decodificacion(d));
    }
    decodifica();
    visor_->update();
}

void Analizador::decodifica()
{
    // En orden: los de segundo nivel leen lo de los de antes, ya al día
    for (Decodificacion& d : dec_) d.actualiza(h_, &dec_);
}

bool Analizador::exporta_tramas(const QString& ruta, QString* error) const
{
    QFile f(ruta);
    // Con LF en todas partes, como el VCD
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QString s;
    for (int i = 0; i < dec_.size(); ++i) {
        QString c = dec_[i].csv();
        if (i) c = c.section(QLatin1Char('\n'), 1);   // la cabecera, una vez
        s += c;
    }
    f.write(s.toUtf8());
    return true;
}

void Analizador::exporta_tramas_con_dialogo()
{
    const QString r = QFileDialog::getSaveFileName(this, tr("Exportar las tramas"), QStringLiteral("tramas.csv"),
                                                   tr("CSV (*.csv)"));
    if (r.isEmpty()) return;
    QString e;
    if (!exporta_tramas(r, &e)) QMessageBox::warning(this, tr("Exportar"), tr("No se pudo: %1").arg(e));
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
    int di, df;
    if (visor_->fila_decodificada(k, di, df)) {
        // Una fila de un decodificador: sus tramas, en lo que se ve o entre A y B
        double t0 = visor_->t0(), t1 = visor_->t1();
        QString donde = tr("en lo que se ve");
        if (a >= 0 && b >= 0 && a != b) {
            t0 = std::min(a, b);
            t1 = std::max(a, b);
            donde = tr("entre A y B");
        }
        const Decodificacion& dc = dec_[di];
        const Decodificador& d = dc.decodificador();
        if (!dc.error().isEmpty()) l << tr("%1: %2").arg(d.filas().value(df), dc.error());
        else if (d.superior()) {
            // Los mensajes: sus títulos; con uno solo, entero
            QStringList v;
            const Paquete* uno = nullptr;
            int n = 0, errores = 0;
            for (const Paquete& m : dc.mensajes()) {
                if (m.t1 < t0 || m.t0 > t1) continue;
                ++n;
                uno = &m;
                if (m.error) ++errores;
                if (v.size() < 16) v << m.titulo;
            }
            QString t = tr("%1, %2: %3 mensajes").arg(d.filas().value(df), donde).arg(n);
            if (errores) t += tr(" (%1 con error)").arg(errores);
            if (n == 1) t += QStringLiteral(": ") + uno->detalle;
            else if (!v.isEmpty())
                t += QStringLiteral(": ") + v.join(QStringLiteral(" | ")) + (n > v.size() ? QStringLiteral(" …") : QString());
            l << t;
        } else {
            QStringList v;
            int n = 0, errores = 0;
            for (const Trama& t : dc.filas().value(df)) {
                if (t.t1 < t0 || t.t0 > t1) continue;
                ++n;
                if (t.error()) ++errores;
                if (v.size() < 48) v << d.escribe(t, true);
            }
            QString t = tr("%1, %2: %3 tramas").arg(d.filas().value(df), donde).arg(n);
            if (errores) t += tr(" (%1 con error)").arg(errores);
            if (!v.isEmpty()) t += QStringLiteral(": ") + v.join(QLatin1Char(' ')) + (n > v.size() ? QStringLiteral(" …") : QString());
            // Con errores en un UART, los baudios que dicen sus pulsos
            if (errores && d.tipo == Decodificador::UART) {
                const double sb = sugiere_baudios(h_, sonda_de(h_, d.rx), t0, t1);
                if (sb > 0 && sb != d.baudios) t += tr("; ¿baud=%1?").arg(sb, 0, 'f', 0);
            }
            l << t;
        }
    } else if (k >= 0 && k < h_.n_sondas() && !h_.analogica(k)) {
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
