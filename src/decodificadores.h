// =============================================================================
// decodificadores.h — Leer UART, SPI e I²C en lo capturado
//
// Fase F del analizador lógico (doc/analisis_analizador_logico.md de mcu-sim,
// §4.3 y §17). Sobre las sondas DIGITALES de HistoriaOndas, cada
// decodificador saca sus TRAMAS -un byte con su instante de principio y de
// fin, y lo que se vio raro-, que el visor pinta en una fila propia debajo
// de las sondas:
//
//   * UART: una línea en reposo alta (o baja, `inv`); el bit de arranque se
//     busca en el flanco de bajada, y cada bit se lee en su MITAD -con los
//     baudios dichos-, como lo hace la USART. Datos de 5 a 9 bits, LSB
//     primero (o `msb`), paridad N/E/O y 1 o 2 de parada: `8N1`, `7E1`,
//     `8O2`. Una paridad que no cuadra o un bit de parada a 0 (error de
//     trama) se marcan, y la trama sigue saliendo;
//   * SPI: el reloj y MOSI y/o MISO, con un CS opcional (activo bajo, o
//     `csalto`). El MODO, de 0 a 3, dice el flanco de lectura -subida si
//     CPOL = CPHA, bajada si no-; palabras de `bits` bits, MSB primero (o
//     `lsb`). Con CS, una palabra a medias cuando CS se suelta se tira, y la
//     cuenta vuelve a empezar al seleccionar. Una fila por línea de datos;
//   * I²C: SCL y SDA. START (SDA baja con SCL alto), START REPETIDO, STOP
//     (SDA sube con SCL alto); cada byte se lee en las subidas de SCL, y el
//     noveno bit es el ACK (0) o el NACK (1). El primer byte tras un START es
//     la DIRECCIÓN de 7 bits con su R/W.
//
// Se escriben como las sondas, en una línea: el tipo y luego `clave=valor`:
//
//   uart rx=PA2 baud=115200 8N1 [inv] [msb] [ver=hex|ascii|dec|bin]
//   spi sclk=PA5 mosi=PA7 miso=PA6 [cs=PA4] [modo=0..3] [bits=8] [lsb] [csalto]
//   i2c scl=PB6 sda=PB7
//
// Las sondas se nombran como se capturaron o por su nombre (`PA2`).
//
// INCREMENTAL: `Decodificacion` guarda las tramas y el instante desde el que
// se puede volver a empezar sin equivocarse (`reanuda`): el arranque de una
// trama UART a medias, la primera lectura de una palabra SPI sin acabar, el
// START de una transacción I²C abierta. Con cada T_CAMBIOS se tira lo que
// empieza desde ahí y se decodifica de nuevo hasta el final de lo llegado:
// cada llegada cuesta lo que trae.
//
// Sin Qt Widgets: va en la biblioteca `sesion`, con HistoriaOndas.
// =============================================================================
#ifndef MCU_SIM_GUI_DECODIFICADORES_H
#define MCU_SIM_GUI_DECODIFICADORES_H

#include <QString>
#include <QStringList>
#include <QVector>

#include "historia_ondas.h"

namespace mcusim {

struct Trama {
    enum Tipo : quint8 {
        DATO,          // un byte (UART, SPI, un dato de I²C)
        DIRECCION,     // I²C: la dirección de 7 bits, con `leer`
        INICIO,        // I²C: START
        INICIO_REP,    // I²C: START repetido
        PARADA,        // I²C: STOP
    };
    double  t0 = 0, t1 = 0;          // ps
    Tipo    tipo = DATO;
    quint16 valor = 0;
    bool    hay_ack = false, ack = false;   // I²C
    bool    leer = false;                   // I²C, en la dirección: R (1) o W (0)
    bool    error_paridad = false, error_trama = false;   // UART
    bool    error() const { return error_paridad || error_trama || (hay_ack && !ack); }
};

struct Decodificador {
    enum Tipo { UART, SPI, I2C };
    enum Ver { HEX, ASCII, DEC, BIN };
    Tipo    tipo = UART;
    Ver     ver = HEX;
    // UART
    QString rx;
    double  baudios = 115200;
    int     bits = 8;
    char    paridad = 'N';      // N, E, O
    int     parada = 1;
    bool    invertida = false;
    bool    msb = false;        // UART: LSB primero; SPI: MSB primero (lsb=false)
    // SPI
    QString sclk, mosi, miso, cs;
    int     modo = 0;
    bool    cs_alto = false;
    // I²C
    QString scl, sda;

    // «uart rx=PA2 baud=115200 8N1»: false, con `error`, si no se entiende
    static bool lee(const QString& texto, Decodificador& d, QString* error = nullptr);
    QString     texto() const;            // lo que lee `lee`
    // Las filas que pinta: «uart PA2»; «spi MOSI PA7» y «spi MISO PA6»; «i2c PB6/PB7»
    QStringList filas() const;
    // Las sondas que usa, para comprobar que se capturan
    QStringList sondas() const;
    // Una trama como texto, según `ver`: «0x41», «'A'», «65», «0b01000001»;
    // con la dirección, el R/W; con el ACK de I²C, «A» o «N»
    QString     escribe(const Trama& t, bool corto = false) const;
};

// Decodifica de `desde` a `hasta` (ps). En `filas`, una lista de tramas por
// fila (Decodificador::filas()); en `reanuda`, desde dónde hay que volver a
// empezar cuando llegue más. false, con `error`, si una sonda no se captura,
// es analógica o los parámetros no valen
bool decodifica(const HistoriaOndas& h, const Decodificador& d, double desde, double hasta,
                QVector<QVector<Trama>>& filas, double& reanuda, QString* error = nullptr);

// Lo de un decodificador, incremental
class Decodificacion {
public:
    explicit Decodificacion(const Decodificador& d = {}) : d_(d) {}
    const Decodificador& decodificador() const { return d_; }
    // Lo nuevo de `h`: tira lo que empieza desde `reanuda` y vuelve a
    // decodificar hasta el final. false, con `error()`, si no se puede
    bool actualiza(const HistoriaOndas& h);
    void olvida();                 // una captura nueva
    const QVector<QVector<Trama>>& filas() const { return filas_; }
    const QString& error() const { return error_; }
    int  n_tramas() const;
    // En CSV: fila;t0_ps;t1_ps;tipo;valor;texto;error
    QString csv() const;

private:
    Decodificador d_;
    QVector<QVector<Trama>> filas_;
    double  reanuda_ = -1;
    quint32 captura_ = 0;
    QString error_;
};

// Los baudios estándar más cercanos a 1/(el pulso más corto) en [t0, t1]: lo
// que vería un analizador con «autobaudios». 0 si no hay pulsos
double sugiere_baudios(const HistoriaOndas& h, int k, double t0, double t1);

} // namespace mcusim

#endif // MCU_SIM_GUI_DECODIFICADORES_H
