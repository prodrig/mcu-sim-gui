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
// SEGUNDO NIVEL (y tercero): un decodificador puede leer las tramas de OTRO
// en vez de las sondas -`de=ID`, con el `id=` del de abajo- y sacar
// MENSAJES: cada uno con su principio y su fin, un título, sus CAMPOS -cada
// uno en su trozo de tiempo- y, si los hay, el registro y los valores, para
// que otro lo lea encima (decodificadores_superiores.cpp):
//
//   modbus de=uart1 [gap=2.5]
//       Modbus RTU sobre los bytes de un UART: cada trama, separada por un
//       silencio (2,5 caracteres por omisión; la norma dice 3,5 entre tramas
//       y 1,5 como mucho dentro), con su dirección, su función (01 a 06, 15 y
//       16, y las excepciones), sus parámetros -petición o respuesta, por la
//       longitud- y el CRC-16, comprobado;
//   registros de=spi1 dc=PC7 | registros de=spi1 cs=... [rw=bit7|no] [inc=bit6]
//   registros de=i2c1 [valor=16] [le]
//       Accesos a registros: en un SPI con D/C, cada orden (D/C a 0) y sus
//       datos (a 1); sin D/C, cada selección de CS, con el registro en el
//       primer byte -el bit 7, leer, como en tantos sensores- y los valores
//       por MOSI o por MISO; en un I²C, la dirección, el registro y los
//       datos, escritos o leídos tras el START repetido;
//   st7735 de=reg1
//       El controlador de TFT ST7735S sobre esos registros: cada orden con
//       su nombre (SWRESET, SLPOUT, MADCTL, COLMOD, CASET, RASET, RAMWR...) y
//       sus parámetros; y lo que se dibuja, con la ventana, el formato del
//       color y cuántos píxeles van, siguiendo el estado del chip.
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

// Un trozo de un mensaje de segundo nivel: «Función 03», «CRC 0x1A2B»
struct Campo {
    double  t0 = 0, t1 = 0;
    QString nombre, valor;
    bool    error = false;
};

// Lo que saca un decodificador de segundo nivel
struct Paquete {
    double  t0 = 0, t1 = 0;
    QString titulo;                // corto: «@1 03 Leer 0x006B ×3»
    QString detalle;               // entero
    QVector<Campo> campos;
    bool    error = false;
    bool    abierto = false;       // aún puede cambiar: lo que falta no ha llegado
    quint8  clase = 0;             // para el color: 0, normal; 1, petición; 2, respuesta
    // Para el de encima (los registros): -1 si no hay
    int     dispositivo = -1, reg = -1;
    bool    lee = false;
    QVector<quint32> valores;
    QVector<qint32>  estado;       // el de un decodificador con estado (st7735), tras este
};

struct Decodificador {
    enum Tipo { UART, SPI, I2C, MODBUS, REGISTROS, ST7735 };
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
    // Segundo nivel
    QString id;                 // con el que otro lo nombra: «uart1»
    QString de;                 // el de abajo, por su id
    double  gap = 2.5;          // modbus: el silencio entre tramas, en caracteres
    QString dc;                 // registros sobre SPI: la línea D/C
    QString rw = QStringLiteral("bit7");   // registros sobre SPI sin D/C: bit7 o no
    bool    inc_bit6 = false;   // y el bit 6, autoincremento, fuera del registro
    int     valor = 8;          // registros: los valores de 8 o de 16 bits
    bool    le = false;         // y los de 16, little-endian

    bool superior() const { return tipo == MODBUS || tipo == REGISTROS || tipo == ST7735; }
    // «uart», «modbus»...: lo de antes de un id por omisión
    QString nombre_tipo() const;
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

// Segundo nivel: de los mensajes o las tramas de `fuente` (`df`, su
// decodificador), desde el instante `desde`; con `reanuda`, el principio del
// primer mensaje que aún puede cambiar. `previo`, el último mensaje que se
// queda (para el estado del st7735)
bool decodifica_superior(const HistoriaOndas& h, const Decodificador& d, const Decodificador& df,
                         const QVector<QVector<Trama>>& tramas, const QVector<Paquete>& mensajes,
                         const Paquete* previo, double desde, QVector<Paquete>& out, double& reanuda,
                         QString* error = nullptr);
// El CRC-16 de Modbus (polinomio 0xA001, desde 0xFFFF)
quint16 crc_modbus(const quint8* b, int n);

// Lo de un decodificador, incremental
class Decodificacion {
public:
    explicit Decodificacion(const Decodificador& d = {}) : d_(d) {}
    const Decodificador& decodificador() const { return d_; }
    // Lo nuevo de `h`: tira lo que empieza desde `reanuda` y vuelve a
    // decodificar hasta el final. Los de segundo nivel buscan el suyo de
    // abajo en `todas`, por su id. false, con `error()`, si no se puede
    bool actualiza(const HistoriaOndas& h, const QVector<Decodificacion>* todas = nullptr);
    void olvida();                 // una captura nueva
    const QVector<QVector<Trama>>& filas() const { return filas_; }
    const QVector<Paquete>& mensajes() const { return mensajes_; }
    const QString& error() const { return error_; }
    int  n_tramas() const;
    // En CSV: fila;t0_ps;t1_ps;tipo;valor;texto;error
    QString csv() const;

private:
    Decodificador d_;
    QVector<QVector<Trama>> filas_;
    QVector<Paquete> mensajes_;
    double  reanuda_ = -1;
    quint32 captura_ = 0;
    QString error_;
};

// Los baudios estándar más cercanos a 1/(el pulso más corto) en [t0, t1]: lo
// que vería un analizador con «autobaudios». 0 si no hay pulsos
double sugiere_baudios(const HistoriaOndas& h, int k, double t0, double t1);

} // namespace mcusim

#endif // MCU_SIM_GUI_DECODIFICADORES_H
