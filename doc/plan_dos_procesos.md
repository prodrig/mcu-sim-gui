# Plan por fases: `mcu-sim` + `mcu-sim-gui`, dos procesos

Cómo se construye la contraparte gráfica de `mcu-sim` siguiendo la **opción de
dos procesos** —el escenario 3 de `mcu-sim/doc/analisis_gui.md`— y cómo se
conectan los dos programas.

---

## 0. Cómo leer esto, y qué crédito darle

Las fuentes de este plan son tres, y conviene saber cuál es cuál:

| | |
| :--- | :--- |
| `[AG]` | `mcu-sim/doc/analisis_gui.md`, el análisis previo: 1 188 líneas, 21 secciones, con medidas reproducibles |
| `[CÓDIGO]` | El árbol de `mcu-sim` leído para escribir esto: `top/sim_main.cpp` (615 líneas, el ejecutable del producto), `parts/part_base.h`, `common/red.h`, `common/gdb_rsp.h` |
| **⚠ SIN VERIFICAR** | Lo que no se ha podido probar todavía; se dice qué lo cerraría |

**Estado del árbol**, que es la línea de la que se parte y contra la que se
mide cualquier regresión. La primera columna es la de cuando se escribió este
plan y se queda como estaba; la que vale es la segunda:

| | Al escribir el plan | **Hoy** (2026-11-03, `mcu-sim` `ea99e1a`, rama `cnc`) |
| :--- | ---: | ---: |
| Suite del F407 | 2074, en `2336217899213 ps` | **2151**, `resto` **`2281249034555 ps`** (total `2416514909555 ps`) |
| Suite del F446 | 203, en `1033367277932 ps` | **204**, en `1033367277932 ps` |
| Banco del F417 | 164, en `718988288 ps` | **165**, en `718988288 ps` |
| Banco del puente UART (`testserie`) | — | **189**, en `400677589564 ps` |
| Banco de la frontera con la ventana (`testgui`) | — | **145**, en `76450000000 ps` |
| Suite del MSP432P401R (`testp4`) | — | **406**, `resto` **`22456139139423 ps`** |
| Suite del MSP432E401Y (`teste4`) | — | **296**, `resto` **`4505148675235 ps`** |
| Suite del STM32F303 (`testf3`) | — | **428**, `resto` **`116875480154660 ps`** |
| Capa de red, sin SystemC | `make red` 13/13 | `make red` 13/13 |
| Placas en `placas/` | 6, que validan con 0 avisos | 67 |
| Referencias en el catálogo | 29 | 46: las STM32F4, las STM32F302/303/358 y los MSP432P401R y MSP432E401Y |

Lo que ha cambiado por el camino, para que nadie lo tome por una regresión:

* **Desde el 2026-10-01**, cada cambio de una cifra está explicado en el
  propio `invariantes.txt`, en el commit que la movió. Las suites del MSP432 y
  del F303 llegaron con sus ramas.
* **+43 en el F407**: las comprobaciones de `--gui` de la fase 0 (§8.4).
* **+1 en cada suite**: `T00`/`A0`, que contrastan las huellas de los
  firmwares antes de simular nada (**T-22** de `mcu-sim/doc/todo.md`).
* **El F407 se mide por `resto` y no por el total.** El total lleva dentro lo
  que tarda un GDB de verdad en contestar por un socket de verdad (T96 y T97),
  y eso depende de la máquina (**T-16**). `resto` es el total menos esos dos
  grupos.
* **El invariante del F407 se movió una vez, a propósito**: al corregir que
  el IWDG reseteaba un tick antes de su plazo (**T-23**, 2026-09-23), `resto`
  pasó de `2239552024213` a `2240553274213 ps`, 1,00125 ms más. Las otras
  suites no se movieron.
* **`testserie` es un banco nuevo**, el del puente UART (**P-14**). Monta la
  pieza `PuenteSerie`, que heredará los métodos nuevos de `ExtPartBase` de la
  fase 1 igual que las demás, así que **entra en el criterio**.

> **El criterio de aceptación de las fases 1 a 6 es `mcu-sim/src/verif/invariantes.txt`.**
> Es la única fuente de esas cifras: una línea por suite, con el número de
> comprobaciones y el tiempo simulado al picosegundo, y
> `ci/comprueba_invariante.sh` la contrasta en las cuatro plataformas del CI.
> Si un cambio de este plan mueve un tiempo simulado, ha cambiado el
> comportamiento del modelo aunque todas las comprobaciones sigan pasando, y
> hay que entender por qué **antes** de seguir. **El número de comprobaciones
> sí puede crecer**: las fases añaden grupos. Cuando crezca, se actualiza la
> cifra de su línea en `invariantes.txt` en el mismo commit, y la columna de
> picosegundos no se toca.

---

## 1. La decisión, y en qué se aparta del análisis

`[AG]` compara tres escenarios y recomienda el **2** —un solo ejecutable Qt con
la simulación en su propio hilo—. Este plan hace el **3**, dos procesos. La
diferencia no es un descuido, así que conviene dejar escrito el razonamiento
completo, incluido el argumento que se está descartando.

**Lo que `[AG]` pone a favor de los dos procesos** (§6.3, §18.2) y sigue siendo
cierto:

* **aislamiento de verdad**: un firmware raro de un alumno que tumbe el modelo
  no se lleva la ventana, y al revés;
* **`mcu-sim` no aprende Qt**: ni una cabecera, ni una dependencia, ni un `moc`.
  El ejecutable que tiene que compilar en cualquier sitio sigue siendo C++17 y
  `<systemc>`, y la única parte que sabe en qué sistema operativo corre sigue
  siendo un solo fichero, `common/red.h`;
* **el IDE del alumno ya es un tercer proceso** hablando por TCP, así que una
  arquitectura de procesos separados no es una rareza en este producto: es lo
  normal;
* **el protocolo se convierte en un activo**, igual que pasó con el netlist en
  XML: un guion, una prueba automática o un panel web pueden ser clientes sin
  tocar el simulador;
* se puede correr `mcu-sim` bajo ASan con la ventana encima, sin que los
  sanitizers vean el código de Qt.

**Lo que `[AG]` §18.2 pone en contra, y es un argumento serio:** *la
distribución.* «Un alumno tiene que instalar una cosa y pulsar un icono. Dos
ejecutables que se buscan por un puerto es una fuente de incidencias de soporte
—cortafuegos, puertos ocupados, uno que arranca y el otro no— que consume el
tiempo del profesor, que es el recurso escaso.»

**Y ese es exactamente el requisito que este plan convierte en diseño.** El
alumno no lanza dos cosas: lanza `mcu-sim-gui`, y es la GUI la que **escucha
primero y después lanza `mcu-sim`** como proceso hijo, con todos sus argumentos.
De ahí salen tres consecuencias que desactivan la objeción una por una:

1. **no hay carrera de arranque**: cuando el modelo intenta conectarse, el
   escuchador lleva puesto desde antes de existir el proceso;
2. **no hay puerto ocupado**: la GUI pide el puerto al sistema y, si el de la
   configuración está cogido, usa otro y se lo pasa al hijo en `--gui`. El
   alumno no se entera;
3. **no hay cortafuegos**: por omisión es `localhost`, que ningún cortafuegos
   doméstico filtra. El `host` del argumento está para la GUI en otra máquina,
   que es un caso de profesor, no de alumno.

Queda en pie, y hay que decirlo, lo que **no** se desactiva: **son dos ciclos de
compilación y dos sitios donde mirar** cuando algo no cuadra. Es el precio, se
paga a cambio de lo de arriba, y la fase 9 se dedica entera a que ese precio no
lo pague el alumno.

**Y la parte tranquilizadora**, que también es de `[AG]`: las tres columnas
comparten la parte cara —los observables, los mandos, la frontera de §5— y se
diferencian en la barata. Nada de las fases 1, 5 y 8 de este plan cambiaría si
mañana se decidiera volver al escenario 2.

---

## 2. Quién sabe qué

```
   +----------------------+                    +------------------------+
   |     mcu-sim-gui      |   TCP, marco       |        mcu-sim         |
   |  (Qt 6, escucha)     |<==== binario =====>|  (C++17 + SystemC,     |
   |                      |   localhost:3344   |   conecta, --gui)      |
   |  - lanza el hijo     |                    |                        |
   |  - dibuja la placa   |--- QProcess ------>|  - la placa, el MCU,   |
   |  - manda ordenes     |                    |    el firmware         |
   |  - ensena avisos     |                    |  - los dos servidores  |
   +----------------------+                    |    de GDB (sin tocar)  |
              ^                                +------------------------+
              |                                            ^
      el alumno pulsa UN icono                             |
                                                  el IDE del alumno,
                                                  por TCP, como hoy
```

**La GUI no sabe nada del modelo salvo lo que el modelo le cuenta.** No conoce
ni un tipo de C++ de `mcu-sim`: construye su pantalla a partir del XML de la
placa y del catálogo de observables y mandos. **Añadir una pieza nueva al
simulador no recompila la GUI**, que es la diferencia entre una herramienta y
una demo `[AG]` §2.2.

**El modelo no sabe nada de la GUI salvo que hay un socket.** Sin `--gui` no
abre nada, no construye nada y se comporta **exactamente** como hoy.

Lo que **no** cruza la frontera está en `[AG]` §2.3 y repetido en la cabecera de
`protocolo.h`: punteros, tensiones de pin sueltas y registros del MCU. Lo
tercero merece insistencia: **para ver registros están los dos servidores de
GDB**, que ya existen, ya están verificados y hablan un protocolo que los IDE
entienden. Duplicar eso en la ventana sería reinventar mal lo que ya está hecho.

---

## 3. El argumento nuevo de `mcu-sim`: `--gui host:puerto`

```
mcu-sim placa.xml [firmware.bin] [ms] --gui[=host:puerto]
```

| Forma | Quiere decir |
| :--- | :--- |
| *(ausente)* | **Todo sigue exactamente igual que hoy.** Ni un socket, ni un proceso nuevo, ni un picosegundo distinto |
| `--gui` | `localhost:3344` |
| `--gui 7000` | `localhost:7000` |
| `--gui otra-maquina:3344` | ese host, y **un aviso por la salida de error** por no ser de bucle local |
| `--gui [::1]:3344` | IPv6, con la dirección entre corchetes |
| `--gui=...` | lo mismo, en la forma con igual que el resto de opciones del programa ya admite |

**Con `--gui`, la simulación no empieza hasta que la GUI lo diga.** Y no en el
sentido flojo de «empieza y se queda quieta»: en el sentido de que
**`sc_start()` no se ha llamado**. El saludo entero —quién soy, la placa, el
catálogo, la suscripción, incluso una secuencia de órdenes programada por
adelantado— ocurre en `sc_main`, con lecturas bloqueantes normales, antes de que
exista un solo proceso de SystemC corriendo. Los detalles están en
`doc/protocolo.md` §3.

Esto tiene una consecuencia que conviene ver: **el diálogo previo no cuesta
tiempo simulado**, porque no hay tiempo simulado todavía. Sea lo que sea que la
GUI y el modelo se cuenten antes de arrancar, el invariante no se entera.

**Los otros argumentos no cambian.** `--gui` se combina con `--gdb`,
`--gdb-dap`, `--tiempo-real`, `--ondas`, `--mcu`, `--ms` y `--valida` sin
sorpresas, con una excepción que hay que decidir en la fase 3: `--valida` no
simula, así que con `--gui` manda el catálogo, un `T_FIN` y termina. Es útil
—es como la GUI puede enseñar una placa sin ejecutarla— y hay que escribirlo, no
dejarlo pasar.

---

## 4. Las fases

Nueve fases. Cada una dice **qué deja hecho**, **cómo se comprueba** y **qué NO
entra**, que es la parte que impide que una fase se coma a la siguiente.

El orden no es el de `[AG]` §20 porque aquel ordenaba el producto entero y este
ordena una pieza de él; lo que sí se respeta es su regla: **primero lo que puede
invalidar el trabajo de abajo.**

---

### Fase 0 — Los dos esqueletos, y que la cadena de herramientas exista

> **EJECUTADA.** Lo hecho y lo medido está en §8, al final de este documento.

**Por qué va primero.** Porque si Qt 6 no compila en las tres plataformas de
destino, o si el `--gui` mínimo mueve el invariante, todo lo que hay debajo
cambia de forma. Es una tarde y decide el resto.

**Qué se escribe.**

* `mcu-sim-gui`: repositorio, `CMakeLists.txt` con Qt 6 (`Widgets` y `Network`),
  `main.cpp`, una ventana vacía, `.gitignore`, `README.md` y este plan.
* `mcu-sim`: `--gui host:puerto` **reconocido y parseado**, y nada más —ni
  socket—: imprime a dónde se conectaría y sigue como hoy.
* `src/protocolo.h` en los dos árboles, idéntico.

**Cómo se comprueba.**

1. `make test407 && make test446 && make test417` → **2074 / 203 / 164, 0
   fallos**, y `2336217899213 ps` al picosegundo. Sin `--gui`, nada ha cambiado.
2. `mcu-sim placas/discovery_min.xml --gui` imprime `localhost:3344` y simula
   igual que sin el argumento.
3. Una comprobación nueva en la suite que valide el parseo de las cinco formas
   de `--gui` **sin abrir un socket ni gastar tiempo simulado** — es una función
   pura sobre una cadena, así que se prueba como tal.
4. La GUI compila y abre una ventana en Linux. **⚠ SIN VERIFICAR** en Windows y
   macOS; lo cierra construirla allí, y es el riesgo R-1 de §5.

**Qué NO entra.** Ningún socket. Ninguna pieza con observables. Ninguna ventana
con contenido.

---

### Fase 1 — La frontera dentro del modelo, todavía sin socket

Esta es la fase cara y la que se reaprovecha entera, dijera lo que dijera el
escenario elegido `[AG]` §5. **Se puede escribir y verificar sin GUI ninguna.**

**Qué se escribe.**

```cpp
// En parts/part_base.h, junto a los terminales y el inventario que ya están.
struct Observable {
    const char* nombre;      // "encendido", "corriente", "angulo"
    const char* unidad;      // "", "mA", "grados"
    float       min, max;    // para la escala de la GUI; iguales = sin escala
    bool        interesante; // lo que la pieza SUGIERE pintar
};
struct Mando {
    const char* nombre;
    enum Tipo { Boton, Interruptor, Continuo } tipo;
    float       min, max;
};

class ExtPartBase {
    // ...lo de hoy, intacto...
    virtual unsigned   n_observables() const { return 0; }
    virtual Observable observable(unsigned) const { return {"", "", 0, 0, false}; }
    virtual float      valor_observable(unsigned) const { return 0.f; }
    virtual unsigned   n_mandos() const { return 0; }
    virtual Mando      mando(unsigned) const { return {"", Mando::Boton, 0, 0}; }
    virtual void       acciona(unsigned, float) {}
};
```

Con valores por omisión **las 22 piezas que hay hoy compilan sin tocarlas**, que
es lo que permite que esta fase no sea un terremoto. Eran 21 al escribir el
plan; la 22.ª es `PuenteSerie`, la del puente UART (P-14). El catálogo al día
está en `mcu-sim/doc/parts.md`, y `mcu-sim --help` lista las piezas que conoce
la factoría. Se implementan las tres que
el enunciado necesita de verdad: `Led` (`encendido`, `corriente`), `Button`
(`pulsado`, y el mando `pulsar`) y `Crystal` (`frecuencia`).

Y las dos mitades de la frontera:

* el **muestreador**: un `SC_THREAD` que despierta cada `periodo_ns` de tiempo
  simulado, recorre los observables suscritos y publica una `Instantanea` plana;
* el **aplicador**: un `SC_THREAD` que vacía una cola de `Orden` y llama a
  `acciona()`.

**La trampa del invariante, y cómo se sortea.** La elaboración de SystemC es
estática: estos dos procesos se construyen siempre, haya `--gui` o no. Un
proceso que se construye y despierta **sí** mueve el tiempo simulado. La salida
ya está probada en este proyecto: **un módulo cuyos procesos nunca despiertan no
mueve el invariante** — se demostró en la fase 4 del plan del F415/F417, donde
se añadieron el CRYP y el HASH enteros a la elaboración del F407 sin que
`2336217899213 ps` se moviera un picosegundo. Sin `--gui`, los dos procesos
esperan sobre un `sc_event` que nadie notifica nunca. Eso es todo.

**Cómo se comprueba.** Un grupo nuevo en la suite del F407 que, **sin gastar
tiempo simulado**, pregunte al modelo: que un `Led` declara dos observables con
sus unidades, que un `Button` declara un mando, que `acciona()` sobre un botón
cambia su `pulsado`, que una orden con pieza inexistente devuelve `RES_PIEZA`. La
doctrina del proyecto aquí es conocida: **se pregunta al modelo, no se pasa por
el bus**, porque una sola lectura de bus cuesta 62 500 ps y mueve el invariante.

Y la comprobación que de verdad importa: **`ci/pasa_suites.sh` y
`ci/comprueba_invariante.sh` en verde para las cuatro suites de
`verif/invariantes.txt`**, con los picosegundos de hoy intactos:

| Suite | Comprobaciones | Tiempo simulado |
| :--- | ---: | ---: |
| `test407` | **2118 + las del grupo nuevo** | `resto` **`2240553274213 ps`** |
| `test446` | 204 | `1033367277932 ps` |
| `test417` | 165 | `718988288 ps` |
| `testserie` | 189 | `400677589564 ps` |

Solo cambia una cifra, el recuento del F407, y se actualiza en
`invariantes.txt` en el mismo commit que añade el grupo. Si cualquier otra se
mueve, la fase no está cerrada. `testserie` está en la lista porque
`PuenteSerie` también deriva de `ExtPartBase`.

**Qué NO entra.** El socket. Las piezas nuevas (`PwmMeter`, `Servo`, `Encoder`,
`StepperDriver`, `DcMotor`): son `[AG]` §8, son la parte grande y van después de
todo esto.

> **Ejecutada el 2026-10-01** (§9), con dos desviaciones de lo de arriba, las
> dos a propósito: `Crystal` declara `presente` y no `frecuencia`, porque la
> pieza no tiene frecuencia (§9.2); y **ninguna comprobación va en `test407`**:
> todas están en un banco aparte, `testgui`, y la de `test407` es que su línea
> de `invariantes.txt` no cambie ni en el recuento (§9.3).

---

### Fase 2 — La capa de transporte, probada sin SystemC

**Qué se escribe.**

* En `common/red.h`, lo que hoy no hay: **`conecta(host, puerto)` y
  `escucha(host, puerto)`**. Hoy solo existen `conecta_local` y `escucha_local`,
  de bucle local a propósito «porque esto es un depurador con acceso total a la
  memoria del objetivo». La versión con host se añade **al lado**, no en lugar
  de, y las de GDB siguen usando la local: el cambio de política tiene que ser
  visible en el código, no heredado.
* El codificador y el decodificador del marco, en `common/proto_io.h`: leer una
  cabecera, validar magia, versión y longitud, y entregar el cuerpo. Sin
  dependencias y sin asignar memoria por mensaje pequeño.
* El mismo par en la GUI, sobre `QTcpServer`/`QTcpSocket`.

**Cómo se comprueba.** Con el precedente que ya existe: `make red` son trece
comprobaciones de la capa de sockets **sin SystemC de por medio**, y sirven para
validar una plataforma nueva antes de pelearse con la biblioteca. Se añade
`make gui-proto` en la misma línea: dos hilos, un socket, todos los tipos de
mensaje de ida y vuelta, y los casos feos —magia mala, versión imposible,
longitud de 4 GB, tipo desconocido que hay que **saltar** y seguir, mensaje
partido en dos `recv`, dos mensajes en un `recv`—. Nada de esto necesita
SystemC ni Qt, así que cruza a Windows y a macOS con el resto de `make red`.

**Qué NO entra.** Mensajes con significado. Esta fase mueve bytes.

> **Ejecutada el 2026-10-01** (§10). Una cosa más de lo que pedía: el lector y
> el emisor del marco no están escritos dos veces, una con sockets de Berkeley
> y otra con Qt. Son **el mismo fichero**, `proto_io.h`, copiado en los dos
> repositorios como `protocolo.h`; cada extremo pone encima su manera de mover
> bytes (§10.1).

---

### Fase 3 — El saludo y el arranque diferido

Aquí es donde `--gui` empieza a hacer algo.

**Qué se escribe.** En `sc_main`, después de construir la placa y **antes de
`sc_start()`**: conectar, `T_HOLA`, esperar `T_VERSION`, mandar `T_PLACA` con el
volcado de `--netlist` —que ya existe y no hay que inventar— y `T_CATALOGO` con
los observables y mandos de la fase 1, `T_LISTO`, y quedarse leyendo hasta
`T_ARRANCA`.

En la GUI: escuchar, aceptar, y **construir la pantalla a partir de los dos
XML**. Un panel por pieza, un indicador por observable interesante, un control
por mando. Sin conocer un tipo.

**Cómo se comprueba.** Un cliente de prueba **sin Qt** —el equivalente de
`verif/gdb_client.h`, que es como la suite prueba hoy los servidores de GDB
contra sí misma— que hace el saludo completo, comprueba que el catálogo declara
las piezas de `placas/discovery_min.xml` y **no manda `T_ARRANCA`**: el modelo
tiene que quedarse esperando para siempre sin consumir CPU y sin avanzar un
picosegundo de tiempo simulado. Ese «para siempre sin avanzar» es la prueba de
que el arranque diferido es real.

Y el caso que hay que decidir aquí y no después: `--valida --gui`.

**Qué NO entra.** Instantáneas, órdenes, control. Al llegar `T_ARRANCA` el
modelo simula su ventana como hoy y termina.

> **Ejecutada el 2026-10-01** (§11). `--valida --gui` queda decidido: placa,
> catálogo y `T_FIN`, sin `T_LISTO` y sin esperar (§11.2). Y destapó un fallo
> de la fase 1 que nadie podía ver hasta juntar los dos XML: las piezas que no
> son `sc_module` tenían en el catálogo un nombre distinto del de la placa
> (§11.3).

---

### Fase 4 — Instantáneas, avisos y estado en marcha

**Qué se escribe.** El `SC_THREAD` que atiende el socket en marcha, con el mismo
patrón que `common/gdb_rsp.h`: no bloqueante, cada 100 µs de tiempo simulado.
El muestreador de la fase 1 conectado a `T_INSTANTANEA`. El desvío de
`sc_report_handler` a `T_AVISO`, que es lo que pone delante del alumno los
avisos de placa que hoy solo ve quien ejecuta `--valida`. `T_ESTADO` con los dos
relojes.

**La política de contrapresión, escrita antes y no después:** las instantáneas
**se tiran** cuando el socket no traga y se cuenta cuántas; los avisos **no se
tiran nunca** y si su cola se llena se cierra la conexión con `M_ERROR`. El
motivo está en el protocolo: un aviso perdido se parece mucho a un modelo que
funciona, y eso es lo peor que puede pasar en una herramienta de enseñanza.

**Cómo se comprueba.** El cliente sin Qt arranca la simulación de
`placas/discovery_min.xml` con el `blinky`, se suscribe a `encendido` del LED y
comprueba que **el LED parpadea en las instantáneas** con el periodo que el
firmware programa. Es la primera prueba de extremo a extremo del protocolo, y no
necesita ventana.

**Qué NO entra.** Órdenes y control: esto es el sentido modelo → pantalla
entero, y nada más.

> **Ejecutada el 2026-10-01** (§12). Tres cosas que el plan no decía: el
> enlace no habla con un socket sino con un **canal**, para que `testgui`
> pruebe la contrapresión sin sockets (§12.1); los avisos de **placa** salen
> en el saludo, antes de arrancar (§12.2); y destapó un fallo de
> `--tiempo-real` con ventana finita, que ya estaba en `mcu-sim` (§12.3).

---

### Fase 5 — Las órdenes

**Qué se escribe.** `T_ORDENES` con la semántica de deltas de
`doc/protocolo.md` §5, la validación de pieza, mando y rango, y `T_ORDEN_HECHA`
con el instante real. El aplicador de la fase 1 conectado al otro extremo.

**Cómo se comprueba.** Con **el ejemplo del enunciado, ejecutado sin GUI**: la
secuencia de cuatro órdenes sobre un pulsador enviada antes de `T_ARRANCA`, y
comprobar que los cuatro `T_ORDEN_HECHA` traen exactamente 1,00 s, 1,50 s,
4,00 s y 4,22 s de tiempo simulado. Si esa prueba pasa, la parte con miga del
protocolo está bien.

Y las tres que hacen falta al lado: pieza inexistente → `RES_PIEZA`; valor fuera
de rango → recorte, `RES_RANGO` y un `T_AVISO`; delta 0 → dos órdenes en el mismo
instante, en el orden del mensaje.

**Qué NO entra.** La grabación de sesiones. Es la fase 8 y depende de esta.

---

### Fase 6 — El control de la simulación

**Qué se escribe.** `T_PAUSA`, `T_SIGUE`, `T_PASO` y `T_PARA`, y las tres
políticas de ritmo de `[AG]` §5.3: tiempo real (la de por omisión), libre y a
demanda.

**La trampa que hay que resolver aquí**, y está dicha en `[AG]` §4.1 y §18.1:
el socket lo atiende un proceso de SystemC, así que **solo se atiende si el
tiempo simulado avanza**. «Pausado» no puede ser dejar de llamar a `sc_start()`,
porque entonces el modelo se queda sordo y no oye el `T_SIGUE`. La forma
correcta es la que `sim_main.cpp` ya usa cuando hay un stub de GDB esperando
—trocear rodajas de tiempo simulado corto— con el resto del modelo quieto.

Y el aviso que va con ella: **`sc_stop()` es definitivo**. Por eso `T_PARA` y
`T_PAUSA` son mensajes distintos y no uno con un booleano.

**Cómo se comprueba.** El cliente sin Qt: arrancar, pausar, comprobar que el
tiempo simulado **deja de avanzar** pero el modelo **sigue contestando a
`T_PING`** —que es justo la propiedad que se acaba de describir—, seguir,
comprobar que avanza, y parar.

---

### Fase 7 — La ventana de verdad, y el lanzamiento automático

**Qué se escribe.**

* El **lanzador**: la GUI escucha primero, pide el puerto, lanza `mcu-sim` con
  `QProcess` pasándole `--gui localhost:<puerto>` más el resto de argumentos, y
  recoge su salida estándar y de error en un panel. Si el puerto de la
  configuración está cogido, coge otro **sin decir nada**: esa es la mitad de la
  objeción de `[AG]` §18.2, desactivada.
* La **configuración**, en JSON (`QJsonDocument`, que Qt trae; ninguna
  dependencia nueva): ruta al ejecutable, placa, firmware, ms, mcu, modo de GDB
  y puerto, `--ondas`, `--tiempo-real`, y el host y puerto propios.
* El **diálogo de lanzamiento**, donde **todos** los argumentos de `mcu-sim` se
  pueden poner a mano.

**Y aquí una decisión que evita una deuda desde el primer día.** Que el diálogo
conozca los argumentos de `mcu-sim` quiere decir que hay **dos sitios** que
saben la lista, y el segundo envejece. La salida es la que este proyecto ya ha
usado dos veces —el netlist y `--help`, programas que se describen a sí
mismos—: `mcu-sim --argumentos` vuelca su lista de opciones en XML (nombre,
forma, tipo, valor por omisión, una línea de ayuda) y **la GUI construye el
diálogo a partir de ella**. Con eso, añadir una opción al simulador la hace
aparecer sola en la ventana, y no hay segundo sitio que envejezca.

**Cómo se comprueba.** Aquí sí hace falta una persona: abrir la GUI, elegir
`placas/discovery_min.xml` y el `blinky`, pulsar arrancar y **ver el LED
parpadear a la velocidad correcta** con el reloj simulado y el de pared en
pantalla. Más la lista de fallos que se prueban a mano: matar `mcu-sim` desde
fuera, cerrar la GUI con el modelo corriendo, un puerto ocupado a propósito, una
ruta de ejecutable mala.

**Qué NO entra.** Nada bonito. Esta fase es que funcione.

---

### Fase 8 — Grabación y reproducción de sesiones

`[AG]` §9 dice que esto **no es opcional**, y lleva razón: una GUI interactiva
sin grabación convierte un simulador determinista en uno que a veces falla, y
ese cambio es difícil de deshacer una vez la gente se acostumbra.

**Qué se escribe.** La GUI guarda los `T_ORDEN_HECHA` en un XML de sesión; y
`mcu-sim` gana `--sesion fichero.xml`, que aplica esas órdenes en sus instantes
simulados exactos **sin GUI ninguna**.

```xml
<sesion placa="placas/discovery_min.xml" firmware="verif/fw/blinky/blinky.bin">
  <orden t_ns="1250000000" pieza="btn_marcha" mando="pulsar" valor="1"/>
  <orden t_ns="1310000000" pieza="btn_marcha" mando="pulsar" valor="0"/>
</sesion>
```

**Cómo se comprueba.** Ejecutar una sesión dos veces y comprobar que el tiempo
simulado final es **idéntico al picosegundo**. Con eso, un fallo encontrado a
mano se convierte en un caso reproducible, y de ahí en una prueba de la suite,
que es la moneda de este proyecto.

---

### Fase 9 — Que el precio de los dos procesos no lo pague el alumno

La fase que salda la objeción de `[AG]` §18.2 del todo.

**Qué se escribe.** El repaso completo de lo que puede salir mal: cada fila de
la tabla de `doc/protocolo.md` §6 con una comprobación detrás. El empaquetado
—un instalador por plataforma que lleve los dos ejecutables— y el mensaje de
error para cuando no se encuentra `mcu-sim`, que tiene que decir dónde ha
mirado.

**Y una decisión que la §8.7 acaba de convertir en obligatoria: la FIRMA de los
ejecutables.** Un binario nuevo, sin firmar y desconocido es exactamente lo que
un antivirus heurístico pone en cuarentena — le pasó a este proyecto en su
propia máquina de desarrollo, con ESET, y le va a pasar a cada alumno que
descargue el simulador. Las salidas son tres y hay que elegir una a propósito:
firmar con un certificado de firma de código (cuesta dinero y hay que
renovarlo), distribuir por un canal que dé reputación al binario, o **documentar
la exclusión** y aceptar las incidencias de soporte que eso genera. La tercera
es gratis y es la peor, porque consume el tiempo del profesor, que es el recurso
escaso: exactamente el argumento de `[AG]` §18.2 reapareciendo por otra puerta. Y el modo inverso, `--gui-escucha puerto`, para engancharse a una
simulación ya en marcha: es de profesor, no de alumno, pero es barato aquí y
caro después.

**Cómo se comprueba.** Construir el instalador en las tres plataformas y
ejecutarlo en una máquina limpia. **⚠ SIN VERIFICAR** hasta que exista: hoy el
proyecto está verificado en Linux con g++ y clang, cruza a Windows con MinGW-w64
sin avisos, y **falta construir SystemC allí y ejecutarlo**, además de lo mismo
en un Mac.

---

## 5. Los riesgos, y qué los cierra

| | Riesgo | Cómo se cierra | Cuándo se sabe |
| :--- | :--- | :--- | :--- |
| **R-1** | SystemC no se construye para MinGW, o el modelo no corre en Windows | **Medio cerrado, y por el lado bueno: SystemC 2.3.4 SÍ se construye para MinGW y `mcu-sim.exe` arranca y responde.** Y desde el 2026-10-01 **el CI de los dos repositorios lo cierra en la práctica**: las suites de `mcu-sim` pasan en MSYS2 con los invariantes al picosegundo, y `mcu-sim-gui` compila y pasa `ctest` allí (§10.3). Lo que queda abierto es lo que el CI no ve: una ventana en una pantalla de Windows de verdad, y repartir el ejecutable (fase 9). El relato, con los dos diagnósticos equivocados, en §8.7; la trampa de `libwinpthread`, en §8.8 | fase 0; **cerrado por el CI** salvo lo que se ve a mano |
| **R-2** | Los procesos nuevos mueven el invariante del F407 | Que no despierten sin `--gui`. Probado en la fase 4 del plan del F415/F417 | **cerrado en la fase 1**: con la frontera construida y sin activar, `test407` da 2118 y `resto` en `2240553274213 ps`, y `sim` los mismos deltas (§9.4) |
| **R-3** | El socket solo se atiende si el tiempo simulado avanza, y en pausa no avanza | Rodajas cortas en pausa, como ya hace `sim_main.cpp` con un stub de GDB esperando | fase 6 |
| **R-4** | La interactividad rompe el determinismo | No se puede evitar; se compensa grabando la sesión con sus instantes reales | fase 8 |
| **R-5** | La lista de argumentos envejece en la GUI | `mcu-sim --argumentos`: el programa se describe a sí mismo | fase 7 |
| **R-6** | Las dos copias de `protocolo.h` divergen | Una comprobación en la suite que las compara byte a byte | **cerrado en la fase 2**: `make gui-proto` compara `protocolo.h` y `proto_io.h` con las de este repositorio, y el CI de `mcu-sim` lo clona para eso (§10.3) |
| **R-7** | La tentación de meter lógica en el cliente, «que es como estos diseños se pudren» (`[AG]` §6.3) | La regla: la GUI no calcula nada que el modelo pueda decir. Se revisa en cada fase | siempre |

---

## 6. Lo que este plan NO hace, dicho a propósito

* **Las piezas que no existen.** `PwmMeter`, `Servo`, `Encoder`,
  `StepperDriver` y `DcMotor` son `[AG]` §8 y son la parte grande de verdad —el
  motor de continua es un modelo continuo dentro de un simulador de eventos
  discretos y necesita una decisión propia sobre cuánta física se quiere—. Se
  escriben y se verifican **sin GUI**, con el banco de siempre, exactamente como
  se escribieron las 21 que hay. Este plan solo se asegura de que cuando
  existan, aparezcan solas en la pantalla.
* **Registros del MCU en la ventana.** Están los dos servidores de GDB.
* **Sustituir a `--valida`.** La GUI enseña sus avisos; la orden sigue estando.
* **Una GUI bonita.** La fase 7 es que funcione.

---

## 7. Dependencias entre fases

```
  0 ──┬── 1 ──┬── 3 ── 4 ── 5 ── 6 ── 7 ── 8
      └── 2 ──┘                          └── 9
```

La 1 y la 2 son independientes entre sí y se pueden hacer en cualquier orden o a
la vez: una es el modelo por dentro, la otra son bytes por un socket. De la 3 en
adelante es una cadena, porque cada una necesita que la anterior hable.

**La 1 es la única que se queda si se cambia de idea**: si mañana se volviera al
escenario 2 de `[AG]` —un solo ejecutable con la simulación en un hilo—, las
fases 2, 3 y 9 sobran y todo lo demás vale igual. Por eso está donde está.

---

## 8. Fase 0, ejecutada

### 8.1 Qué se ha escrito

**En `mcu-sim-gui`** (commit inicial): el repositorio, `CMakeLists.txt` con
Qt 6.3+ (`Widgets` y `Network`), `main.cpp`, una `VentanaPrincipal` vacía,
`src/protocolo.h`, `config.ejemplo.json`, el `.gitignore`, el README y estos dos
documentos.

**En `mcu-sim`**, y son cuatro ficheros:

| Fichero | Qué es |
| :--- | :--- |
| `src/common/protocolo.h` | La copia vendida, **idéntica byte a byte** a la de `mcu-sim-gui/src/` |
| `src/common/gui_destino.h` | El parseo de `--gui host:puerto`. Una función pura: no abre nada, no resuelve nombres, no avanza el reloj |
| `src/top/sim_main.cpp` | Reconoce `--gui`, `--gui X` y `--gui=X`, dice a dónde apuntaría, avisa si el host no es la propia máquina, y lo pone en `--help` |
| `src/top/sc_main.cpp` | **T130**, el grupo de comprobaciones del argumento |

**Por qué el parseo es un fichero y no cuatro líneas dentro de `sc_main`.**
Porque así se puede probar. Las formas que se equivocan no son `--gui 7000`
—esa se ve a ojo la primera vez— sino el puerto 0, el 65536, el IPv6 sin
corchetes y el corchete sin cerrar, que nadie escribe a mano en una prueba
manual. Y un parseo que falla ahí **no da error**: se conecta a otro sitio, y
eso se depura mal.

### 8.2 Las seis formas, y las siete que se rechazan

```
--gui                 ->  localhost:3344
--gui 7000            ->  localhost:7000
--gui maquina         ->  maquina:3344
--gui maquina:9000    ->  maquina:9000
--gui=[::1]:5000      ->  [::1]:5000
--gui=[::1]           ->  [::1]:3344
```

y los mensajes de las malas, que se han mirado uno a uno porque un mensaje de
error es lo único que alguien lee cuando se equivoca:

```
--gui=host:99999  ->  --gui: '99999' no es un puerto (1..65535)
--gui=host:0      ->  --gui: '0' no es un puerto (1..65535)
--gui=::1:5000    ->  --gui: '::1:5000' parece IPv6: hacen falta corchetes, como en [::1]:3344
--gui=[::1        ->  --gui: falta el corchete de cierre en '[::1'
--gui=[]:80       ->  --gui: direccion IPv6 vacia en '[]:80'
--gui=:5000       ->  --gui: falta el host antes de ':'
--gui=host:       ->  --gui: falta el puerto despues de ':'
```

**El IPv6 exige corchetes, y no es capricho:** `::1:5000` es una dirección IPv6
perfectamente válida, así que sin corchetes no hay forma de saber si esos dos
puntos finales separan un puerto o son parte de la dirección. Se rechaza en vez
de adivinar, y el error lo dice.

**Y `--gui --ondas` sigue siendo la ventana por omisión y las ondas**, no un
host llamado `--ondas`: lo que sigue al argumento se toma como destino solo si
no empieza por guion. Es la misma regla que `--help` ya usaba.

### 8.3 La política del host, que es una decisión

`--gui otra-maquina:3344` **funciona** —hace falta para una GUI remota— pero
saca un aviso por la salida de error:

```
AVISO: 'otra-maquina' no es la propia maquina. Este enlace NO esta
       autenticado: quien lo alcance podra ver el estado de la simulacion y
       accionar sus mandos. Los servidores de GDB de este programa solo
       escuchan en bucle local por esto mismo.
```

`es_bucle_local()` mira el **nombre**, no resuelve: resolver es una operación de
red y este fichero no hace red. La consecuencia está dicha y comprobada en T130:
un alias del `hosts` que apunte a `127.0.0.1` **avisa de más**. Avisar de más es
el lado bueno en el que equivocarse.

### 8.4 Cómo se ha comprobado

**T130 — «El argumento `--gui`: las formas buenas y las raras»**, 43
comprobaciones, todas puras: siete formas buenas, los cinco límites del puerto,
los seis casos malos con el texto de su error, ocho de `es_bucle_local()`, dos
de cómo se vuelve a escribir un destino y seis de las constantes del protocolo
—versión, puerto y los tamaños de `Cabecera`, `Orden` y `Muestra`—.

Esas seis últimas compilan por `static_assert` de todos modos; están además en
T130 porque **un número que solo vive en un `static_assert` no aparece en ningún
informe de pruebas**, y el tamaño de `Orden` es justo el dato que, si cambia sin
querer, desconecta los dos programas sin un solo error de compilación.

**El resultado, medido:**

| | Antes | Ahora |
| :--- | ---: | ---: |
| `make test407` | 2074 | **2117** *(+43)* |
| Tiempo simulado del F407 | `2336217899213 ps` | **`2336217899213 ps`** |
| `make test446` | 203, `1033367277932 ps` | igual |
| `make test417` | 164, `718988288 ps` | igual |
| `make red` | 13 | igual |
| `make asan407` | limpio | **limpio**, 2117/2117 |
| Placas que validan | 6, con 0 avisos | igual |

**El invariante no se ha movido**, que era lo único que esta fase podía romper.
No se ha movido porque las 43 comprobaciones nuevas son funciones puras sobre
cadenas: no pasan por el bus, no despiertan un proceso y no piden tiempo. Es la
misma doctrina con la que se escribieron las comprobaciones de las máscaras del
RCC y las del catálogo de MCU.

### 8.5 Lo que NO se ha hecho, que también es la fase 0

Ni un socket. Ni un `Observable`. Ni una ventana con contenido. `--gui` hoy
imprime una línea y sigue:

```
gui: hablaria con mcu-sim-gui en localhost:3344 (protocolo v1)
     -- fase 0: todavia no se conecta
```

### 8.6 Lo que sigue sin verificar, y es el riesgo R-1

La GUI **configura, compila, enlaza y arranca** en Linux con g++ 13 y Qt 6.4.2
(con `QT_QPA_PLATFORM=offscreen`). En **Windows y macOS no se ha probado**, ni
la GUI ni SystemC. Nada del esqueleto es específico de plataforma, pero eso no
es una demostración, y sigue siendo el riesgo heredado más grande del proyecto.

Un detalle del camino que vale como aviso: el `CMakeLists.txt` pedía **Qt 6.5**
por costumbre y aquí solo hay 6.4.2. Se bajó a **6.3**, que es la versión desde
la que existe `qt_standard_project_setup()` y por tanto el mínimo real. Pedir
más versión de la que se usa no protege de nada: solo deja fuera máquinas que
habrían funcionado.

### 8.7 Windows: dos diagnósticos equivocados y una causa real

El riesgo **R-1** se puso a prueba antes de lo previsto, con MSYS2, y **sigue
abierto**: `mcu-sim-gui` todavía no se ha compilado en Windows. Pero el camino
hasta saber por qué merece quedar escrito entero, incluidos los dos diagnósticos
que no eran.

**El síntoma.** CMake no podía leer ni borrar el `a.exe` que acababa de escribir
para identificar el compilador, y Ninja decía que un fichero **fuente** recién
creado estaba *ausente*:

```
file STRINGS file ".../CompilerIdCXX/a.exe" cannot be read.
file failed to open for reading (Permission denied)
ninja: error: '.../testCXXCompiler.cxx', missing and no known rule to make it
-- Check for working CXX compiler: /mingw64/bin/c++.exe - broken
```

**Diagnóstico 1, equivocado: Dropbox.** El árbol de compilación estaba dentro de
la carpeta sincronizada, y eso explica los síntomas de manera perfectamente
razonable —el cliente abre cada fichero recién creado para subirlo—. Sacarlo de
ahí era buena idea de todos modos. **Y falló igual.**

**Diagnóstico 2, incompleto: el CMake de MSYS con el compilador de MinGW.** La
traza citaba `/usr/share/cmake/...` mientras el compilador era
`/mingw64/bin/c++.exe`: dos entornos mezclados, un error de verdad que había que
corregir. Corregido, **falló igual**, y esta vez peor: el compilador declarado
`broken`.

**La causa real: el antivirus.** La prueba que lo cerró no usa CMake:

```bash
printf 'int main(){return 0;}\n' > t.cpp
g++ t.cpp -o t.exe && ls -la t.exe && ./t.exe
```

El `.exe` **se creó** —32 KB, `g++` terminó sin una queja—, **no se dejó
ejecutar** («Permission denied») y unos segundos después **había desaparecido
del directorio**. Ahí se acaba la ambigüedad: un fichero bloqueado da permiso
denegado; un fichero que se esfuma está **en cuarentena**.

Y el dato que parecía descartarlo era justo el que lo confirmaba: Defender
informaba `RealTimeProtectionEnabled: False`. Eso no quiere decir que no haya
antivirus —quiere decir que **hay otro** que se ha registrado como el del
sistema y Defender se ha apartado. Era **ESET**.

**Por qué pasa, y por qué no tiene arreglo desde el proyecto.** Un compilador
produce ejecutables **nuevos, sin firmar y desconocidos**, que es literalmente
el perfil que un antivirus heurístico busca. No hay compilador, generador ni IDE
que lo evite. La salida son dos exclusiones de rendimiento —`C:\msys64\*` y el
directorio de compilación—, y están escritas con su ruta de menús en el README.

**Las tres lecciones, que es para lo que sirve escribir esto.**

1. **El primer diagnóstico razonable no es el correcto por ser razonable.**
   Dropbox explicaba los síntomas y era falso. Lo que lo destapó fue bajar un
   escalón: quitar CMake de en medio y probar el compilador a pelo. Cuando una
   herramienta compleja falla de forma rara, la pregunta útil es *qué es lo más
   simple que también debería funcionar*.
2. **«El antivirus está desactivado» hay que leerlo dos veces.** Defender
   apagado es un síntoma de que manda otro, no de que no mande nadie.
3. **El fallo intermitente era una pista, no ruido.** En el primer intento la
   misma ejecución llegó a decir `works` después de haber fallado la detección
   de ABI. Un componente que se contradice consigo mismo casi siempre tiene a
   alguien de fuera manipulándole los ficheros.

**Consecuencia para el producto, y no es una anécdota.** `mcu-sim-gui` se va a
distribuir a alumnos como un `.exe` sin firmar, y lo que acaba de pasar aquí les
va a pasar a ellos en sus máquinas. Es trabajo de la **fase 9**, anotado allí.


---

### 8.8 La trampa que espera al alumno: las DLL

Saliendo de la §8.7 apareció algo que **no es de este plan pero decide la fase
9**, y que se midió en la misma máquina.

`mcu-sim.exe` —construido en MSYS2, 22,5 MB— hace esto según dónde se ejecute:

| Dónde | Qué pasa |
| :--- | :--- |
| Terminal **MINGW64** | funciona |
| **PowerShell** | no dice nada y no hace nada |
| **`cmd.exe`** | *«No se encuentra el punto de entrada `clock_gettime64` en la biblioteca de vínculos dinámicos…»* |

El mensaje **no dice que falte la DLL**: dice que la que ha encontrado no
exporta ese símbolo. La encontró, y es la equivocada. El GCC de MSYS2 usa el
modelo de hilos POSIX, así que `std::chrono` y SystemC arrastran una
importación de `libwinpthread-1.dll`; en el shell MINGW64 el `PATH` lleva
delante la buena, y fuera gana cualquier otra copia que haya por la máquina —de
otro MinGW, de Qt, de un IDE—.

Arreglado en `mcu-sim` con **`-static`** en el enlazado de Windows, que es lo
que `-static-libgcc -static-libstdc++` no cubría. Está contado en
`mcu-sim/doc/compilacion.md` §5.6.

**Y aquí está lo que importa para este plan.** Ese fallo es *exactamente* el que
tendrá el alumno que reciba el ejecutable: un programa que arranca en la máquina
del profesor y no en la suya, con un mensaje sobre una DLL de la que nunca ha
oído hablar, y que además **depende del orden de su `PATH`**, así que funciona
en unas máquinas y en otras no, aparentemente al azar. Es la peor clase de
incidencia de soporte que existe, y es justo el argumento de `[AG]` §18.2 —el
tiempo del profesor es el recurso escaso— apareciendo por tercera vez.

**Para `mcu-sim-gui` el problema es mayor**, no menor: además de las de MinGW
hay que llevar las de **Qt** —`Qt6Core`, `Qt6Gui`, `Qt6Widgets`, `Qt6Network`,
los complementos de plataforma—, y eso no lo arregla un `-static` porque un Qt
dinámico es lo normal. La herramienta es `windeployqt`, y hay que usarla en la
fase 9 y **probar el resultado en una máquina donde no haya Qt instalado**, que
es la única prueba que vale.

Dicho de otro modo: la fase 9 tiene ahora tres deberes, no uno. Firmar el
ejecutable (§8.7), enlazar estáticamente lo que se pueda, y empaquetar con
`windeployqt` lo que no.

---

## 9. Fase 1, ejecutada

Todo en `mcu-sim`, en la rama `gui`. Este repositorio solo cambia en su
documentación: este plan, el README y dos reglas nuevas de `doc/protocolo.md`.

### 9.1 Qué se ha escrito

* **`parts/part_base.h`**: `Observable`, `Mando` y los seis métodos virtuales
  de `ExtPartBase`, con valores por omisión. Las diecinueve piezas que no
  declaran nada compilan sin tocarlas.
* **`parts/ext_parts.h`**: las tres piezas. `Led` declara `encendido` (el que
  sugiere pintar) y `corriente` en mA; `Button`, `pulsado` y el mando `pulsar`,
  que es exactamente `press()`/`release()`; `Crystal`, `presente`.
* **`parts/frontera_gui.h`**, nuevo:
  * `Catalogo`, sobre una copia del inventario. Numera los observables con un
    `id_obs` plano, valida una orden sin aplicarla y escribe el XML de
    `T_CATALOGO` con el formato de `doc/protocolo.md` §3;
  * `FronteraGui`, el módulo con los dos `SC_THREAD`: el **muestreador** y el
    **aplicador**. Sus salidas son dos colas que vaciarán la fase 4
    (instantáneas) y la 5 (ecos de órdenes). Hasta que alguien llame a
    `activa()`, los dos esperan sobre un evento que nadie notifica.
* **`top/sim_main.cpp`**: la frontera se construye siempre y no se activa. La
  activará el saludo de la fase 3.
* **`top/sc_main.cpp`**: la misma frontera, sin activar, en el banco del F407.
  Ningún grupo nuevo (§9.3).
* **`top/sc_main_gui.cpp`**, nuevo: el banco **`testgui`** (§9.3).
* `Makefile.mcu-sim`, `ci/pasa_suites.sh`, los tres bucles del workflow y
  `verif/invariantes.txt`, para que `testgui` sea una suite más.

### 9.2 `Crystal` no tiene frecuencia, y no se le ha inventado

El plan pedía que `Crystal` declarase `frecuencia`. La pieza no la tiene, y su
ficha de `--help` dice que es a propósito: «NO LLEVA LA FRECUENCIA, y no es un
olvido: la del HSE es un dato del árbol de reloj y se configura en el RCC». Darle
un atributo para poder publicarlo duplicaría un dato del RCC y contradiría esa
ficha; y publicar un número que la pieza no tiene sería el modelo diciendo lo
que no sabe, que es peor que la GUI calculando lo que sí sabe (R-7). Así que
declara lo que sí sabe: si está soldado (`presente`). Si un día
hace falta enseñar la frecuencia del HSE, es un observable del RCC, no del
cristal.

### 9.3 Todas las comprobaciones, en un banco aparte

El plan pedía un grupo nuevo en `test407` con lo que no gasta tiempo. **Se
escribió, pasó, y se sacó de allí**, porque choca con una decisión posterior a
este plan: la **D-12** del puente UART (`mcu-sim/doc/analisis_puente_serie.md`
§10), que dice que lo que no necesita el banco del F407 no va en él, ni
siquiera para mover su recuento, porque T130 lo movió en la fase 0. Así que en
`test407` hay una frontera construida y sin activar, y **ninguna comprobación**:
la prueba es que su línea de `invariantes.txt` no ha cambiado.

Y el muestreador y el aplicador **solo hacen cosas en el tiempo**: dejarlos sin
probar hasta la fase 4 era dejar sin probar justo lo que esta fase escribe. Las
dos cosas van a un quinto banco, **`testgui`**, con su propia línea en
`invariantes.txt`, sobre una placa mínima sin chip: un LED, un pulsador que lo
enciende, un pulsador normalmente cerrado, dos resistencias y un cristal. Sus
87 comprobaciones:

| Grupo | Qué |
| :--- | :--- |
| G0 | sin gastar tiempo: lo que declara cada pieza, que `acciona()` hace lo mismo que `press()`/`release()` (también en el NC, donde `pulsado` es el dedo y no el contacto), el catálogo y su XML, la validación (`RES_PIEZA`, `RES_MANDO`, `RES_RANGO`, un NaN) y una frontera sin activar que no acepta nada |
| G1 | el catálogo de esa placa; antes de activar no se acepta nada |
| G2 | el ejemplo de `doc/protocolo.md` §5 a escala de ms: cuatro órdenes con deltas enviadas **antes de arrancar**, aplicadas en 1,00 / 1,50 / 4,00 / 4,22 ms, y siete instantáneas que las ven pasar |
| G3 | órdenes **en marcha**: la primera, relativa al instante en que se encola; un delta de 0, en el mismo instante y en su orden |
| G4 | una orden y una muestra en el **mismo instante**: la muestra ve la orden. Y la corriente del LED contra el nodo resuelto a mano |
| G5 | `RES_TARDE`, `RES_PIEZA`, `RES_MANDO` y `RES_RANGO`: siete órdenes, siete ecos |
| G6 | la suscripción: se rechaza entera si un id no existe, periodo 0 la apaga, las muestras caen en la rejilla desde t = 0 |
| G7 | el atasco: con la cola llena se tiran las nuevas, y la primera que entra después dice cuántas |
| G8 | una orden **anterior** que llega mientras el aplicador espera a otra; y la frontera sin activar, que no ha hecho nada en todo el banco |

**Y se ha comprobado que pueden fallar.** Seis mutaciones de
`frontera_gui.h`, una a una, y las seis rompen lo que tienen que romper:

| Mutación | Lo que cae |
| :--- | :--- |
| quitar el delta de espera del muestreador | G4: la muestra se adelanta a la orden |
| tratar las órdenes en marcha como absolutas | G3, G4, G5 y G8 (10 comprobaciones) |
| no marcar nunca `RES_TARDE` | G5 |
| tirar las instantáneas viejas en vez de las nuevas | G7 (2) |
| contar el periodo desde la suscripción y no desde t = 0 | G6 y G7 (3) |
| no volver a mirar la cola cuando llega una orden anterior | G8 (2) |

La primera es la que justifica una decisión que el protocolo no tomaba: **las
órdenes de un instante van antes que la muestra de ese instante.** Sin el
delta de espera, con SystemC 2.3.4, la muestra se tomaba antes de aplicar la
orden; con otra versión podría ser al revés, porque la norma no fija en qué
orden despierta dos procesos en el mismo instante. Está escrito ahora en
`doc/protocolo.md` §4.1.

### 9.4 Cómo se ha comprobado

Con SystemC 2.3.4 y g++ 13 en Linux, que es la combinación del trabajo de Linux
del CI; las otras tres plataformas lo dirán en el primer push del pull request.

| | Antes | Ahora |
| :--- | ---: | ---: |
| `test407` | 2118 | **2118** |
| `resto` del F407 | `2240553274213 ps` | **`2240553274213 ps`** |
| total del F407 | `2337219149213 ps` | **`2337219149213 ps`** |
| `test446` | 204, `1033367277932 ps` | igual |
| `test417` | 165, `718988288 ps` | igual |
| `testserie` | 189, `400677589564 ps` | igual |
| `testgui` | — | **87**, `26500000000 ps` |

Las cinco con `ci/pasa_suites.sh` y `ci/comprueba_invariante.sh`, como el CI.
Además:

* **`sim` simula lo mismo con y sin la frontera.** Las diez placas de
  `placas/` validan con la misma salida que el `mcu-sim` de antes, y cinco
  simulaciones (el blinky en dos placas, la Nucleo-F446RE, el VCP en memoria y
  una con `--gui`) dan la misma salida **y el mismo número de deltas**. Solo
  cambia, con `--gui`, la línea que dice que todavía no se conecta.
* **El netlist del banco no cambia**: `test407 --netlist` sigue dando
  `placas/banco.xml` byte a byte. La frontera no es una pieza.
* **`testgui` con ASan y UBSan, limpio.** Sin LeakSanitizer, que no funciona
  bajo `ptrace` en el entorno donde se probó.

### 9.5 Lo que NO se ha hecho, que también es la fase 1

Ni un socket. Nadie activa la frontera fuera de `testgui`, y `--gui` sigue
imprimiendo una línea y nada más. Las otras diecinueve piezas no declaran
observables ni mandos: se irán añadiendo cuando la GUI las necesite, y sin tocar
nada más, porque el catálogo recorre el inventario.

---

## 10. Fase 2, ejecutada

### 10.1 Qué se ha escrito

**El marco, una sola vez.** `proto_io.h` tiene el `Emisor` y el `Lector` del
marco: el emisor añade cabecera y cuerpo a un búfer; al lector se le meten los
bytes que hayan llegado, en los trozos que sea, y devuelve mensajes completos.
No sabe de sockets ni de lo que significa un mensaje. Comprueba lo que manda
`doc/protocolo.md` §2: la magia, la versión, la longitud (con la cabecera sola:
4 GB se rechazan sin esperar a que lleguen) y el sentido. Ante cualquiera de
esas cuatro se queda roto y no intenta resincronizar. Un tipo desconocido no es
un error: lo entrega, y `es_conocido()` dice que no lo es. Ninguno de los dos
reserva memoria por mensaje: trabajan sobre un búfer que se reutiliza.

El plan pedía un codificador en `mcu-sim` y «el mismo par» en la GUI. Escribirlo
dos veces era tener dos lectores que se pueden separar. Así que es **un
fichero** que vive en los dos repositorios, como `protocolo.h`: la copia de
referencia es la de aquí y la de `mcu-sim/src/common/` es vendida.

**Una regla que el protocolo no decía.** `version` es «la que está en uso en
esta conexión», pero antes del saludo no hay ninguna en uso. Ahora sí: **la 1**,
la del saludo, en los dos sentidos, y la negociada después. Si no, un modelo
nuevo que ofreciese la 2 en un `T_HOLA` con un 2 en la cabecera sería rechazado
por una GUI vieja antes de poder ofrecérsela. Está en `doc/protocolo.md` §2.

**En `mcu-sim`:**

* `common/red.h`: **`conecta(host, puerto)`** y **`escucha(host, puerto)`**,
  **al lado** de `conecta_local` y `escucha_local`, que siguen ahí y siguen
  siendo las de GDB. Hablan IPv4 e IPv6 —`--gui [::1]` ya era una forma
  válida— y quitan los corchetes. `conecta` prueba cada dirección del host con
  un plazo de 5 s, porque un `connect` bloqueante contra una máquina que no
  contesta puede tardar minutos y el modelo no debe quedarse colgado antes de
  arrancar. Y dos ayudas: `puerto_local()`, para escuchar en el puerto 0 y
  saber cuál dio el sistema, y `espera_legible()`, para leer sin girar en
  vacío, que es lo que necesitará el saludo de la fase 3.
* `common/proto_io.h`, la copia vendida.
* `verif/prueba_gui_proto.cpp` y **`make gui-proto`** (§10.2).
* `verif/prueba_macros_win.cpp` incluye ahora `proto_io.h`. Y no era
  decorativo: el primer borrador del lector tenía un `enum { FALTA, MENSAJE,
  ERROR }`, y `ERROR` es una macro de `<windows.h>`. Los estados se llaman
  ahora `LEC_FALTA`, `LEC_MENSAJE` y `LEC_ERROR`.

**En `mcu-sim-gui`:**

* `src/conexion.h` y `src/conexion.cpp`: **`Conexion`**, sobre `QTcpServer` y
  `QTcpSocket`. Escucha, acepta **un** modelo (otro se cierra en el acto y se
  cuenta), entrega cada mensaje completo con la señal `mensaje()`, salta y
  cuenta los desconocidos, y si llega algo que no es el protocolo cierra y
  dice por qué con `desconectado()`. Cada conexión empieza de cero.
* `src/proto_io.h`, la copia de referencia.
* `CMakeLists.txt`: el transporte es una biblioteca sin Widgets, y hay pruebas
  con `ctest` que no necesitan pantalla.
* `tests/prueba_conexion.cpp` (§10.2).

### 10.2 Cómo se ha comprobado

**`make gui-proto`**, 40 comprobaciones sin SystemC, en tres partes:

| Parte | Qué |
| :--- | :--- |
| P1, el marco sin red | la cabecera byte a byte (`MSG1` legible en un volcado); los diecinueve tipos de ida y vuelta de un golpe, byte a byte y en trozos de 3, 7, 13, 101, 4099 y 65537 bytes; los casos feos: magia mala (un `GET /` de navegador), versión 0, versión 2 antes de negociar, versión distinta de la negociada, longitud de 4 GB, 8 MiB justos (legal), tipo del otro sentido, tipo desconocido que se salta, salto de secuencia |
| P2, por un socket de verdad, con dos hilos | un hilo hace de modelo con `conecta("localhost")` y el otro de pantalla con `escucha("127.0.0.1", 0)`: los diecinueve tipos en los dos sentidos; una placa de 300 kB que llega en 75 `recv`; un mensaje **partido en dos `recv` a la fuerza** (el emisor espera a que el lector haya leído la primera mitad); **dos mensajes en un solo `recv`**; un desconocido de 300 bytes en medio; el cierre visto como cero bytes; escribir después del cierre sin morir; un navegador en el puerto; `conecta` sin nadie escuchando; un host que no resuelve; IPv6 si la máquina lo tiene |
| P3, las copias | `protocolo.h` y `proto_io.h` idénticos byte a byte a los de `mcu-sim-gui` (R-6) |

**La prueba de la GUI**, 16 comprobaciones con `ctest`, la `Conexion` de verdad
contra un `QTcpSocket` crudo que escribe con el mismo `proto_io.h`: cinco
mensajes con una placa de 300 kB, uno partido a mitad de la cabecera, tres de
un golpe con un desconocido en medio, cinco de vuelta, un segundo modelo
rechazado, el cierre normal, la reconexión, el navegador, los 4 GB, un tipo de
pantalla llegando a la pantalla y `cierra()`.

**Y se ha comprobado que pueden fallar.** Seis mutaciones de `proto_io.h`, una
cada vez:

| Mutación | Lo que cae |
| :--- | :--- |
| sin el techo de longitud | los 4 GB |
| sin comprobar el sentido | las dos pantallas |
| sin comprobar la versión | las tres de versión |
| no avanzar tras un mensaje | 12, casi todo |
| la secuencia no sube | 9 |
| resincronizar después de un error | **nada**, y es correcto: un lector roto no acepta más bytes, así que no hay con qué resincronizarse. Esa propiedad la da la construcción, no la prueba |

**Dónde se ha ejecutado:**

* Linux, g++ 13: `make gui-proto` 40/40, `make red` 13/13, `macros-win`, y la
  prueba de la GUI 16/16 con Qt 6.4.2.
* **Windows, cruzado**: `gui-proto` y `red` compilan con MinGW-w64 sin un aviso,
  y **corren bajo Wine**: 40/40 y 13/13. No es un Windows de verdad —Wine
  traduce a sockets de Linux—, pero ejercita la rama de Winsock del código.
* **IPv6 no se ha podido probar**: la máquina donde se hizo no tiene IPv6 en el
  núcleo, y la prueba lo salta diciéndolo. Lo dirá el CI.
* Las cinco suites, igual que antes: 2118 / 204 / 165 / 189 / 87 y los cinco
  invariantes al picosegundo. `red.h` lo incluyen los servidores de GDB y el
  puente serie, y no se ha movido nada.

### 10.3 El CI

* `rapidas` clona también **este repositorio** y ejecuta
  `make gui-proto GUI_REPO=../mcu-sim-gui`. Compara con la rama principal de
  aquí, así que **un cambio del protocolo se sube primero aquí** y después a
  `mcu-sim`; al revés, el CI de `mcu-sim` falla, que es lo que tiene que pasar.
  Este repositorio es público y no hace falta token; si deja de serlo, hará
  falta uno.
* `macos` y `windows` pasan `make red gui-proto`, sin comparar copias, que ya se
  comparan en `rapidas`.
* Y este repositorio tiene **CI propio** desde el mismo día:
  `.github/workflows/ci.yml` compila y pasa `ctest` en Linux (Qt 6.4.2 del
  sistema, Ubuntu 24.04: la 22.04 trae la 6.2, por debajo de la 6.3 que pide
  `CMakeLists.txt`), en Windows (MSYS2 y el Qt de MinGW-w64) y en macOS (el Qt
  de Homebrew); en Linux, además, arranca la ventana con `offscreen` y
  comprueba que no se cae. No compara las copias compartidas: eso ya lo hace el
  CI de `mcu-sim`. Es lo que cerrará la mitad de **R-1** que sigue abierta,
  que esto compile en Windows, en cuanto pase allí la primera vez.

### 10.4 Lo que NO se ha hecho, que también es la fase 2

Ni un mensaje con significado: nadie manda un `T_HOLA` de verdad todavía.
`sim --gui` sigue imprimiendo una línea y nada más, y la ventana no usa la
`Conexion`. Las dos cosas son la fase 3.

---

## 11. Fase 3, ejecutada

### 11.1 Qué se ha escrito

**En `mcu-sim`:**

* **`common/gui_cliente.h`**, nuevo: `ClienteGui`, el saludo del lado del
  modelo, **sin SystemC**. Conecta, manda `T_HOLA`, espera `T_VERSION` (10 s
  como mucho), manda `T_PLACA`, `T_CATALOGO` y `T_LISTO`, y espera `T_ARRANCA`
  sin plazo: contesta `T_PING`, acepta `T_PARA` e ignora `T_SUSCRIBE` y
  `T_ORDENES`, que son de las fases 4 y 5. Y `fin()`, que manda `T_FIN` y
  cierra.
* **`top/sim_main.cpp`**: `saluda_gui()`, entre construir la placa y
  `sc_start()`. `T_PLACA` es `Netlist::volcar_xml`, la placa declarada con los
  `--serie` ya aplicados: el mismo volcado que `test407 --netlist`. `T_CATALOGO`
  es el `Catalogo` de la fase 1, y con ese mismo catálogo se **activa la
  frontera**, para que los índices de las fases 4 y 5 sean los que la ventana
  ya tiene. Activarla no cuesta nada sin suscripciones ni órdenes. Al acabar la
  ventana, `T_FIN` con el instante real; si `muere()`, `T_FIN` con `M_ERROR`.
  `T_HOLA` lleva `protocolo_max`, `mcu_sim`, `pid`, `placa`, `mcu`, `firmware`,
  `argumentos` y `modo`. El contenido de `T_ARRANCA` (ritmo, factor, ventana)
  se lee y no se usa: es la fase 6.
* `parts/part_base.h` y `parts/netlist.h`: `pon_id()` (§11.3).

**En `mcu-sim-gui`:**

* **`src/placa.h/.cpp`**: lee `T_CATALOGO` y `T_PLACA` y los junta por el `id`
  de cada pieza en un `PlacaGui`: piezas con sus observables, sus mandos, sus
  patillas y si están soldadas. Solo QtCore. Ni un tipo de C++ del modelo.
* **`src/sesion.h/.cpp`**: `Sesion`, el saludo del lado de la ventana, encima
  de `Conexion`. Elige la versión más alta que conocen los dos (o `protocolo=0`
  y cierra), junta la placa, avisa con `listo()` y manda `T_ARRANCA` y `T_PARA`.
* **`src/panel.h/.cpp`**: `construye_panel()`, la pantalla a partir de
  `PlacaGui`: un recuadro por pieza con sus patillas, un indicador por
  observable interesante (y cuántos no se pintan), y un control por mando según
  su tipo —botón, casilla o deslizador—. Los indicadores dicen «—» y los
  controles están desactivados hasta las fases 4 y 5. Cada widget lleva su
  identificador del protocolo como `objectName`.
* **`src/ventana_principal.*` y `main.cpp`**: la ventana escucha al abrirse
  (`--puerto N`, por omisión 3344), construye el panel al llegar la placa, y
  tiene «Arrancar» y «Parar».
* `src/conexion.cpp`: **`cierra()` ahora es ordenado**. Usaba `abort()`, que
  tira lo que quede por escribir, y lo último antes de un cierre suele ser lo
  que lo explica: un `T_VERSION protocolo=0`. Lo cazó la prueba de la sesión.
* `CMakeLists.txt`: tres bibliotecas por capas —`transporte`, `sesion`,
  `pantalla`— y cuatro pruebas.

### 11.2 `--valida --gui`, decidido

Placa, catálogo y `T_FIN`, **sin `T_LISTO` y sin esperar**, y `modo=valida` en
`T_HOLA` para que la ventana lo sepa desde el principio. Sirve para enseñar una
placa sin simularla. Una placa con errores no llega a conectarse: `mcu-sim`
muere antes, con código 2 y la explicación en la salida de error, que la
ventana verá cuando sea ella quien lo lance (fase 7). Se descartaron dos
alternativas: rechazar la combinación —quita un uso legítimo— y mandar los
avisos de validación por `T_AVISO` —es la fase 4, y la salida de error ya los
lleva—.

### 11.3 Un fallo de la fase 1, destapado aquí

El catálogo usaba `ExtPartBase::pieza()` como `id`. Las piezas que son
`sc_module` (un `Led`) lo reciben en el constructor; **las que no** (`Crystal`,
`Button`, `Rpull`) se quedaban con un nombre numerado. Resultado, en la placa de
la Discovery: el catálogo hablaba de `Crystal_1` y `Button_3`, y la placa de
`X2` y `B1`. La ventana no podía casarlos.

Nadie lo veía porque hasta ahora nadie juntaba los dos XML: la fase 1 solo
comprobaba que el catálogo se escribía bien. Se arregla en el origen:
`Netlist::construye` le pone a cada pieza el `id` de su `<componente>`
(`pon_id`), así que `X2` se llama `X2` en todas partes. Lo único que mostraba
el nombre numerado era el volcado de diagnóstico `test407 --inventario`.
`make gui-saludo` lo comprueba: **cada componente de la placa está en el
catálogo con el mismo id y el mismo tipo**. Quitando el arreglo, cae.

### 11.4 Cómo se ha comprobado

**La prueba que pide el plan**, `make gui-saludo` (`verif/gui/saludo.py`, 22
comprobaciones): el `mcu-sim` de verdad con `placas/discovery_min.xml` y el
blinky, contra una ventana hecha en Python con **su propia implementación del
marco** —no comparte `proto_io.h`, a propósito: un error en ese fichero no lo
cazaría ninguno de los dos extremos de verdad—:

| Grupo | Qué |
| :--- | :--- |
| S1 | `T_HOLA` con lo que tiene que decir; `T_PLACA`, `T_CATALOGO`, `T_LISTO`; los 11 componentes de la placa en el catálogo con su id y su tipo |
| S2 | **sin `T_ARRANCA`, espera**: dos segundos después sigue vivo y ha gastado **0,000 s de CPU**; contesta `T_PING`; y a `T_PARA` contesta `T_FIN` con el tiempo simulado **en cero**. «Para siempre sin avanzar un picosegundo» |
| S3 | con `T_ARRANCA` simula y manda `T_FIN` en **50 ms y 110 µs** —la ventana más el arranque eléctrico—, y la simulación es **la misma que sin `--gui`**: los mismos cuatro LEDs y los mismos **3186 deltas**, con un `T_SUSCRIBE` y un `T_ORDENES` de por medio |
| S4 | `--valida --gui` |
| S5 | nadie escuchando, ninguna versión común, la ventana cerrando antes de arrancar: código 2 y dicho |

**`make gui-proto`**, que pasa de 40 a 58: la parte nueva, P4, es `ClienteGui`
contra una GUI falsa en otro hilo —el camino bueno, `T_PARA`, `--valida`,
`T_PING`, y ocho maneras de fallar, cada una con su mensaje—. Compilado también
con MinGW y ejecutado bajo Wine: 58/58.

**`ctest` en esta GUI**, cuatro pruebas:

| Prueba | Comprobaciones | Qué |
| :--- | ---: | :--- |
| `conexion` | 16 | la de la fase 2, que sigue igual |
| `sesion` | 24 | los dos XML juntos (y lo que no casa), el saludo contra un modelo falso, la versión, `T_ARRANCA`, `T_FIN`, y lo que no puede ser |
| `ventana` | 15 | **con widgets de verdad y sin pantalla** (`offscreen`): el panel —cuatro recuadros, tres indicadores, un control, la pieza desoldada, las patillas, y un servo que la ventana no ha visto nunca saliendo igual— y la ventana entera contra un modelo falso, pulsando «Arrancar» |
| `cruzada` | 12 | **la `Sesion` de verdad contra el `mcu-sim` de verdad**, con la placa de la Discovery: se construye entera, arranca y termina; y para sin simular. Necesita `MCU_SIM` y `MCU_SIM_SRC`; sin ellas se salta, como en el CI |

Una mutación de comprobación: con `cierra()` volviendo a `abort()`, la prueba
de la sesión falla, porque el `T_VERSION protocolo=0` no llega.

Y **las cinco suites de `mcu-sim`, igual que antes**: 2118 / 204 / 165 / 189 /
87 y los cinco invariantes al picosegundo, con `pon_id` cambiando el nombre de
las piezas del banco. `test407 --netlist` sigue dando `placas/banco.xml` byte a
byte, y la interoperabilidad del puente UART, 47/47.

### 11.5 Lo que NO se ha hecho, que también es la fase 3

Los indicadores no tienen valores ni los controles hacen nada: son las fases 4
y 5. El contenido de `T_ARRANCA` no se usa: fase 6. La ventana no lanza el
modelo: hoy se lanza a mano con `--gui`, y lanzarlo es la fase 7.

No se ha probado en Windows ni en macOS más que lo que el CI diga: `gui-saludo`
corre en los tres trabajos de `mcu-sim`, y `ctest` en los tres de este.

---

## 12. Fase 4, ejecutada

### 12.1 Qué se ha escrito

**En `mcu-sim`:**

* **`parts/enlace_gui.h`**, nuevo: `EnlaceGui`, un `SC_THREAD` que despierta
  cada 100 µs simulados —el patrón del GDB— y en cada vuelta lee lo que manda
  la ventana (`T_SUSCRIBE` a la frontera, `T_PING` con su `T_PONG`; lo de las
  fases 5 y 6, leído e ignorado), escribe lo que se quedara atascado, pasa a la
  salida los avisos y las instantáneas, y pone un `T_ESTADO` detrás de cada
  tanda o, cada 250 ms de pared sin ninguno, uno suelto. **No sabe de
  sockets**: habla con un `CanalGui`. En `sim` el canal es el socket; en
  `testgui`, un búfer en memoria que se atasca a voluntad. Así la
  contrapresión se prueba sin un socket y de forma determinista, que es lo
  único que la hace probable: el sistema operativo amortigua megas.
* **La contrapresión**, como la escribía el plan: la salida no pasa de 256 kB;
  las instantáneas que no caben se quedan en la cola del muestreador, que tira
  las nuevas y las cuenta; los avisos esperan en la suya y, si llegan a 1000,
  `T_FIN` con `M_ERROR` va delante de todo, la conexión se cierra **y la
  simulación sigue**.
* **El desvío de `SC_REPORT`**: el enlace pone su manejador al activarse,
  encadenado al de antes —la consola sigue igual—, y lo quita al perder la
  conexión. Va a la ventana lo que se ve en la consola; lo silenciado no; el
  «Simulation stopped by user» del núcleo, tampoco.
* **`common/gui_mensajes.h`**, nuevo: el `CanalGui`, y los cuerpos de
  `T_AVISO` y `T_SUSCRIBE`. No va en `proto_io.h`, que es el mismo fichero en
  los dos repositorios.
* **`common/gui_cliente.h`**: el saludo manda los avisos de placa, guarda el
  último `T_SUSCRIBE` de antes de arrancar y, con `T_ARRANCA`, le **entrega**
  la conexión al enlace —un `CanalSocket`— con el emisor y el lector tal como
  quedaron.
* **`top/sim_main.cpp`**: el enlace se construye siempre y se activa al
  arrancar; la suscripción previa se aplica antes de `sc_start()`; al acabar,
  `termina()` vacía lo pendiente, manda un `T_ESTADO` final y `T_FIN`.
* **`top/sc_main.cpp`**: `test407` lleva un `EnlaceGui` construido y sin
  activar.

**En `mcu-sim-gui`:** `Sesion` lee `T_INSTANTANEA`, `T_AVISO` y `T_ESTADO` y
manda `T_SUSCRIBE`; el panel pasa a ser una clase, `Panel`, que pone cada
muestra en su indicador; y la ventana se suscribe al recibir `T_LISTO` —antes
de arrancar— a lo que pinta, a 60 Hz simulados, enseña los dos relojes y las
instantáneas perdidas, y tiene una lista de avisos. «Parar» se desactiva en
marcha: parar en marcha es la fase 6.

**Cómo se escribe un valor, sin conocer un tipo:** lo decide la declaración
del observable. Uno de 0 a 1 sin unidad es un sí o un no, y se pinta ● / ○;
cualquier otro, el número con su unidad.

### 12.2 Los avisos de placa, en el saludo

El plan decía que el desvío de `SC_REPORT` pondría «delante del alumno los
avisos de placa que hoy solo ve quien ejecuta `--valida`». Pero esos avisos no
son de `SC_REPORT`: los imprime `sim` al montar la placa, antes de que exista
la simulación. Así que van por otro camino, y en otro momento: como `T_AVISO`
de origen `placa` **entre `T_CATALOGO` y `T_LISTO`**, también con `--valida`.
Es cuando sirven: antes de pulsar «arranca», que es cuando un aviso todavía
ahorra tiempo.

### 12.3 Un fallo de `--tiempo-real` que ya estaba

Con una ventana finita, `sim --tiempo-real` hacía una sola espera de toda la
ventana: simulaba los segundos de golpe, en centésimas, y luego dormía lo que
faltaba. El total cuadraba con el reloj de pared, y en la consola no se notaba
—solo se ve cómo acaba cada LED—. Con una ventana mirando es lo primero que se
ve: todo llega en una ráfaga, y luego nada.

Ahora va en rodajas de 1 ms, como ya iba el bucle de GDB y de los puentes. Y al
medirlo apareció un segundo defecto: el freno se calculaba rodaja a rodaja, y
lo que cada `sleep_for` se pasaba se iba sumando, **un 10 % de retraso** a los
pocos segundos. Ahora se mide contra un ancla, y si el modelo va por detrás más
de 50 ms el ancla se mueve: no se acumula deuda. Medido con el blinky: los
flancos de 100 ms simulados llegan cada 100 ms de pared, con un desfase fijo
de unos 50 ms del arranque.

### 12.4 Cómo se ha comprobado

**La prueba que pide el plan**, `make gui-marcha` (`verif/gui/marcha.py`, 24
comprobaciones), con la misma ventana en Python de la fase 3:

| Grupo | Qué |
| :--- | :--- |
| M1 | `discovery_min.xml` con el blinky, suscrito desde antes de arrancar a `encendido` y `corriente` de LD4 cada 1 ms: **mil instantáneas sin un hueco ni una pérdida, y el LED parpadea en ellas: seis flancos en 3, 103, 203, 303, 403 y 503 ms, separados 100 ms**, que es lo que programa el firmware. La corriente acompaña (1,77 mA encendido). Los `T_ESTADO`, sin retroceder, y el último, `TERMINADA` y en el instante del `T_FIN` |
| M2 | otra ejecución igual: **las mil instantáneas idénticas**, instante a instante y valor a valor |
| M3 | una placa con un conflicto eléctrico: el aviso llega entre `T_CATALOGO` y `T_LISTO`, con y sin `--valida`, y la consola lo sigue diciendo |
| M4 | en marcha, con `--tiempo-real`: el latido sin suscripción, una suscripción nueva que da muestras desde el siguiente múltiplo del periodo, `T_PING`, una suscripción a un id que no existe (aviso, y la anterior sigue) y una vacía que las apaga |
| M5 | la ventana se va en marcha: `sim` lo dice, simula su ventana entera y sale con 0 |

**`testgui`**, G9 a G12 contra el canal en memoria (87 → 114 comprobaciones, y
`70550000000 ps`): instantáneas con su `T_ESTADO`, `T_PING`, el latido con un
reloj de pared falso, los avisos que se ven y los que no, las suscripciones
malas; el atasco —la salida a su tope, la cola llena, 14 instantáneas tiradas
y **dichas exactamente** por la primera que llega, y las que llegan más las que
faltan son todas las tomadas—, tres avisos que esperan y llegan en orden, el
sexto que cierra con `T_FIN` delante; la ventana que se va; y `termina()`.
**Seis mutaciones del enlace**, una a una, y las seis caen.

**`test407` no cambia**, ni en picosegundos ni en recuento, con el enlace
construido dentro: 2118 y `resto` en `2240553274213 ps`. Las otras tres suites
tampoco, `banco.xml` sale igual, la interoperabilidad del puente UART da 47/47,
`gui-saludo` 22/22 y `gui-proto` 61/61.

**En esta ventana**, con `ctest`: `sesion` 33, `ventana` 20 —con el formato de
los valores, la suscripción al recibir `T_LISTO`, las muestras en los
indicadores, los relojes, las pérdidas y los avisos— y `cruzada` 14 contra el
`mcu-sim` de verdad: **700 muestras, y el LED parpadea en ellas con flancos
cada 100 ms**.

### 12.5 Lo que cambió de la fase 3

Con `--gui`, `sim` ya no da los mismos deltas que sin él: el enlace es un
proceso que despierta. `gui-saludo` compara ahora los LEDs —tensión y
corriente— y el instante final, que siguen siendo iguales; que la secuencia
observada se repite lo comprueba M2.

### 12.6 Lo que NO se ha hecho, que también es la fase 4

Los mandos no hacían nada —los ecos de órdenes se recibían y se ignoraban—:
era la fase 5, §13. El ritmo de `T_ARRANCA`, la pausa y parar en marcha: fase 6. Y las
instantáneas de la ventana van a 60 Hz **simulados**, que sin ritmo pueden ser
cientos por segundo de pared: qué se pinta y cada cuánto, cuando el ritmo
exista.

---

## 13. Fase 5, ejecutada

### 13.1 Qué se ha escrito

**En `mcu-sim`:**

* **`parts/enlace_gui.h`**: el enlace lee `T_ORDENES` y lo encola en la
  frontera con el instante en que lo lee —el «sacarla de la cola» de
  `protocolo.md` §5—; `ordenes(cuerpo, en_marcha)` es la misma puerta para los
  que llegaron antes de arrancar. Y vacía hacia la ventana los **ecos** que deja
  el aplicador de la fase 1, un `T_ORDEN_HECHA` por orden, mezclados con los
  avisos por su instante simulado —a igual instante, primero el eco—. **Los
  ecos no se tiran**: son lo único que dice cuándo se aplicó de verdad una
  orden, y lo que la fase 8 grabará. Esperan en la cola de la frontera, con el
  mismo máximo que los avisos y la misma salida si se llena.
* **La validación sin silencios**: la de pieza, mando y rango ya la hacía el
  catálogo de la fase 1 al aplicar; lo nuevo es que el recorte de rango lleva
  **un `T_AVISO` justo detrás de su eco**, que nombra la pieza y el mando, dice
  de qué lado se salió, qué se aplicó y el rango. Y que un `T_ORDENES` mal
  formado —vacío, o que no es un múltiplo de 16 bytes— no se aplica ni a
  medias, y lo dice.
* **`common/gui_cliente.h`**: guarda **todos** los `T_ORDENES` de antes de
  `T_ARRANCA`, en orden —no el último, como la suscripción—.
* **`top/sim_main.cpp`**: los encola antes de `sc_start()`, detrás de la
  suscripción previa. Son instantes absolutos: la secuencia es reproducible.
* **`common/gui_mensajes.h`**: el cuerpo de `T_ORDENES`, de ida y de vuelta.

**En `mcu-sim-gui`:** `Sesion::ordena()` manda `T_ORDENES` —antes de arrancar
y en marcha— y `T_ORDEN_HECHA` es la señal `orden_hecha()`. Los controles del
`Panel` dejan de estar muertos: nacen apagados, `activa_mandos()` los enciende
con `T_LISTO` y los apaga con `T_FIN`, y cada uno emite `orden()` según el
**tipo del mando y su rango declarado**, sin saber qué pieza es: el botón, el
máximo al hundirlo y el mínimo al soltarlo; la casilla, su máximo o su mínimo;
el deslizador, su posición. La ventana manda cada toque al momento, y pone en
la lista de avisos los ecos que no son `RES_OK`, menos el de rango, que ya
avisa el modelo.

### 13.2 Cómo se ha comprobado

**La prueba que pide el plan**, `make gui-ordenes` (`verif/gui/ordenes.py`, 23
comprobaciones), con la ventana en Python de las fases 3 y 4 y sin GUI:

| Grupo | Qué |
| :--- | :--- |
| O1 | **El ejemplo del enunciado** sobre B1 de `discovery_min.xml`, en un solo `T_ORDENES` antes de `T_ARRANCA`: **los cuatro ecos en exactamente 1,000000000 / 1,500000000 / 4,000000000 / 4,220000000 s**, con `RES_OK`; llegan **a medida que se aplican**, cada uno justo detrás de la instantánea de 10 ms antes; y `pulsado`, muestreado cada 10 ms, vale 1 justo en [1,00, 1,50) y [4,00, 4,22) —la muestra de 1,00 ya ve la pulsación—. Sin un aviso |
| O2 | otra ejecución igual: los mismos ecos y las mismas 500 instantáneas, intercaladas en el mismo orden |
| O3 | en cinco mensajes antes de arrancar —cada uno con su primer instante absoluto— y uno malformado: pieza inexistente → `RES_PIEZA`; un LED, que no tiene mandos, y un mando 7 → `RES_MANDO`; 5 y −2 → recortados a 1 y 0, `RES_RANGO` y **cada uno con su `T_AVISO` justo detrás**; **delta 0 → pulsa y suelta en el mismo instante, en el orden del mensaje**, y la muestra de ese instante ve lo último; 20 bytes → un `T_AVISO`, y ninguna orden |
| O4 | en marcha, con `--tiempo-real`: la primera orden cae 100 ms después de un instante que la ventana no conoce —nunca antes de lo último que vio más 100 ms—, y las demás guardan sus deltas **exactos** |

**`testgui`**, G13 contra el canal en memoria (114 → 126 comprobaciones, y
`75300000000 ps`): la orden relativa a la vuelta que la lee, al microsegundo;
el primer eco que sale antes de que se apliquen las demás; delta 0; los cuatro
resultados con el aviso detrás de los de rango; dos `T_ORDENES` malformados;
doce ecos que esperan con el canal atascado y llegan en orden, **y detrás** el
aviso que se produjo después; y veinte que cierran la conexión, con la orden
aceptada aplicándose igual. **Cinco mutaciones del enlace**, una a una, y las
cinco caen; y quitar el encolado de las órdenes previas en `sim` tumba
`gui-ordenes`.
`gui-proto` P4 (61 → 64): los `T_ORDENES` de antes de arrancar se guardan
todos y enteros, y el cuerpo de ida y vuelta.

**`test407` no cambia**, ni en picosegundos ni en recuento: 2118 y `resto` en
`2240553274213 ps`. Las otras tres suites tampoco, `gui-saludo` 22/22 y
`gui-marcha` 24/24.

**En esta ventana**, con `ctest`: `sesion` 41 (G5: `ordena()` antes de arrancar,
en marcha y terminada; los ecos; uno que no mide lo que debe), `ventana` 31
(lo que ordena cada tipo de control; los mandos se encienden con `T_LISTO` y se
apagan con `T_FIN`; un toque antes de arrancar y otro en marcha; qué ecos van a
la lista de avisos) y `cruzada` 16 contra el `mcu-sim` de verdad: **B1 pulsado
de 200 a 250 ms con dos ecos en esos instantes exactos, y uno con `RES_PIEZA`,
mientras el blinky parpadea igual**.

### 13.3 Un fallo de la prueba cruzada, destapado aquí

`QProcess::waitForFinished()` devuelve `false` si el proceso **ya** ha
terminado, y `mcu-sim` termina en cuanto manda `T_FIN`: si lo hacía mientras la
prueba esperaba con el bucle de eventos en marcha, «termina con código 0»
fallaba sin que nadie hubiera hecho nada mal. Con las órdenes esa ventana de
tiempo creció, y falló dos de cada tres veces; sin ellas no falló en tres
ejecuciones, pero la carrera era la misma. Ahora se mira
primero si el proceso sigue vivo.

### 13.4 Lo que NO se ha hecho, que también es la fase 5

La grabación de sesiones: es la fase 8, y los ecos con su instante real son lo
que grabará. El control de la simulación —ritmo, pausa, parar en marcha—: fase
6. Y la ventana no refleja el eco en el control: una casilla marcada cuya orden
se recortó sigue marcada; lo que el modelo aplicó lo enseñan los indicadores.

---

## 14. Fase 6, ejecutada

### 14.1 La trampa, y cómo se ha resuelto

El plan pedía resolver que el socket lo atiende un proceso de SystemC, y que
por eso «solo se atiende si el tiempo simulado avanza». Proponía trocear
rodajas cortas de tiempo simulado con el resto del modelo quieto. **Se ha hecho
algo más literal, y más barato**: todos los procesos de SystemC comparten un
hilo del sistema operativo, así que mientras el enlace no llame a `wait()` no
corre ningún otro y el tiempo simulado no se mueve. **La pausa es un bucle de
reloj de pared dentro del proceso del enlace**: duerme en el socket
(`CanalGui::espera_lectura`, un `select`) hasta que llega algo, contesta
`T_PING`, acepta suscripciones y órdenes, manda su latido con `F_PAUSADA`, y
vuelve al llegar `T_SIGUE`. Es lo que ya hacía `--espera-terminal` con los
puentes serie antes de arrancar, ahora en marcha. El modelo queda exactamente
donde estaba —ni un picosegundo, ni un delta— y no gasta CPU.

### 14.2 Qué se ha escrito

**En `mcu-sim`:**

* **`parts/enlace_gui.h`**: `T_PAUSA`, `T_SIGUE`, `T_PASO` y `T_PARA`. La pausa,
  como en §14.1. **`T_PASO` para en t + ns exacto**: el proceso acorta su
  última espera para despertar justo ahí, aunque no caiga en la rejilla de
  100 µs. Pasos seguidos se suman. `T_PARA`, desde la marcha o desde la pausa,
  es `sc_stop()`, y `parada()` se lo dice a quien llamó a `sc_start()`. Si la
  ventana se va en pausa, la pausa se quita; y con `para_al_perderse()` —la
  ventana de tiempo sin fin— la simulación se para, porque ya no queda quien
  la pare.
* **`common/gui_mensajes.h` y `gui_cliente.h`**: `CanalGui::espera_lectura`, y
  su `select` en el `CanalSocket`.
* **`top/sim_main.cpp`**: `aplica_arranca()` aplica el contenido de
  `T_ARRANCA`, que desde la fase 3 se leía y no se usaba. El ritmo: `RIT_REAL`
  con su factor es el freno de `--tiempo-real` —que con `--gui` deja de
  mandar, y se dice—; `RIT_DEMANDA` arranca en pausa. La ventana de tiempo:
  `ventana_ns` > 0 manda; **0 es la de la línea de órdenes o, si no se dio,
  sin fin** —ahora se puede parar desde la ventana—. El resumen del final
  (lo simulado y cada LED) pasa a `informe()`, que se dice también al parar
  desde la ventana; y al salir de una pausa el freno se reancla.
* **`common/protocolo.h`**, en los dos repositorios: el comentario de
  `ventana_ns`, que decía «0 = indefinida» y ahora dice lo de arriba.

**En `mcu-sim-gui`:** `Sesion::arranca(ritmo, factor, ventana)`, `pausa()`,
`sigue()`, `paso(ns)` y `para()` en marcha, cada uno solo cuando vale, y
`pausada()`, que dice lo que dijo el último `T_ESTADO`. En la ventana, un
selector de ritmo antes de arrancar —tiempo real por omisión, a la mitad,
libre, a demanda— y en marcha **Pausa / Sigue**, **Paso** con sus
milisegundos y **Parar**. El botón de pausa dice lo que dijo el modelo, no lo
que se pidió, y Paso se apaga mientras avanza y vuelve cuando el modelo dice
que está otra vez en pausa.

### 14.3 Cómo se ha comprobado

**La prueba que pide el plan**, `make gui-control` (`verif/gui/control.py`, 29
comprobaciones), con el cliente en Python y sin Qt:

| Grupo | Qué |
| :--- | :--- |
| C1 | a tiempo real y sin ventana de tiempo: **pausa**, y durante 1,2 s llegan cinco `T_ESTADO`, todos `PAUSADA` y **en el mismo instante y con los mismos deltas**; tres `T_PING`, tres `T_PONG`; una suscripción nueva no da muestras; y **0,000 s de CPU**. **Sigue**: `T_ESTADO CORRIENDO` y 500 ms simulados en 0,50 s de pared, sin correr para recuperar la pausa. **Para**: `T_FIN` con `M_PARA`, el `T_ESTADO TERMINADA` delante, y `mcu-sim` sale con 0 dando su resumen |
| C2 | a demanda: en pausa en t = 0 y quieto medio segundo; pasos de 100, 250, 0, 50 + 50 y 150 ms que paran en **exactamente** 100, 350, 350, 450 y 600 ms; `T_SIGUE`, un aviso; `T_PARA` en pausa; y **las 59 muestras del LED hasta 600 ms, idénticas a las de una ejecución libre de un tirón** |
| C3 | la ventana de `T_ARRANCA` manda sobre la de la línea de órdenes (30 ms y no 5000); sin ninguna no hay fin; y si la ventana se va, `mcu-sim` se para solo |
| C4 | `--tiempo-real` en la línea de órdenes con ritmo libre en `T_ARRANCA`: va libre y lo dice; `T_PASO` a tiempo real y uno de 3 bytes, avisos |

**`testgui`**, G14 contra el canal en memoria (126 → 136, y `76450000000 ps`).
Como en pausa no corre ningún otro proceso —tampoco el del banco—, lo que la
ventana hace durante la pausa lo hace **un guion** que el canal ejecuta en
cada espera. Comprueba que en las esperas el tiempo y los deltas no se mueven
y que el banco, que esperaba 100 µs, no despierta hasta el `T_SIGUE`; el
`T_PONG` y el latido de pausa; los pasos exactos (250 µs, fuera de la
rejilla), sumados y de cero; `T_SIGUE` a demanda; y la ventana que se va en
pausa. T_PARA no se puede probar aquí: pararía el banco. **Seis mutaciones del
control**, una a una, y las seis caen.

**`test407` no cambia**, ni en picosegundos ni en recuento. Las otras tres
suites tampoco; `gui-proto` 64 (también bajo Wine), `gui-saludo` 22,
`gui-marcha` 24, `gui-ordenes` 23 e `interop` 47.

**En esta ventana**, con `ctest`: `sesion` 51 (G6, el control y cuándo vale cada
cosa), `ventana` 44 (G5, el selector de ritmo, Pausa / Sigue según el modelo,
Paso, Parar) y `cruzada` 21 contra el `mcu-sim` de verdad: a demanda y sin
ventana de tiempo, un paso de 100 ms que para en exactamente 100 ms y `T_PARA`
con su `M_PARA`.

### 14.4 Lo que cambió de las fases anteriores

* `marcha.py` M4 y M5 y `ordenes.py` O4 pedían `--tiempo-real` en la línea de
  órdenes y ritmo libre en `T_ARRANCA`: ahora el ritmo lo dice la ventana, y
  piden `RIT_REAL`.
* `testgui` G9 mandaba un `T_PAUSA` para ver que se ignoraba; ahora pararía el
  enlace, y lo sustituye un tipo desconocido.
* La ventana arranca a tiempo real, no libre.

### 14.5 Lo que NO se ha hecho, que también es la fase 6

Lanzar el modelo desde la ventana: fase 7. Y el ritmo no se cambia en marcha
—el protocolo no tiene mensaje para eso—: se elige al arrancar.

---

## 15. Fase 7, ejecutada

### 15.1 Qué se ha escrito

**En `mcu-sim`:**

* **`--argumentos`** (`top/sim_main.cpp`): vuelca en XML los dos posicionales y
  las quince opciones —forma, tipo, omisión, unidad, grupo, si es repetible,
  si con `--gui` tiene sentido, y una línea de ayuda—, con los 29 MCUs del
  catálogo como valores de `--mcu`. Es lo que el plan pedía para no tener la
  lista de opciones en dos sitios.
* Pero **dentro de `mcu-sim` sigue estando en dos**: la tabla que se vuelca y
  el bucle que lee `argv`. Reescribir el bucle a partir de la tabla era más
  riesgo que beneficio; lo que hay es un vigilante, **`make gui-argumentos`**
  (`verif/gui/argumentos.py`): toda opción que cite `--help` está en el volcado
  y viceversa, y cada una, con su omisión o su ejemplo, la acepta `mcu-sim` de
  verdad.
* Y al escribirlo apareció **I-26**, que llevaba en `doc/todo.md` desde antes
  de este proyecto: una opción desconocida se tomaba en silencio por el nombre
  del firmware. Con un diálogo donde se escriben argumentos a mano ya no era
  barato ignorarlo: ahora es «opcion desconocida» y código 1.
* `--ms` **no declara omisión a propósito**: sin él son 100 ms, pero con
  `--gui` es sin fin, y un diálogo que enseñase «100» mentiría justo en su caso.

**En `mcu-sim-gui`**, cuatro piezas nuevas:

* **`argumentos.h`** (capa `sesion`, sin pantalla): leer el volcado —saltando
  la cabecera de copyright de SystemC, que sale antes de que empiece el
  programa— y escribir la línea de órdenes a partir de los valores. **Una
  opción vacía no se escribe**, que no es lo mismo que escribir su omisión.
* **`configuracion.h`**: el JSON, con `QJsonDocument`. Los argumentos se
  guardan **por nombre**, sin lista: lo que alguien puso. Rutas relativas al
  fichero; al guardar, los comentarios de la plantilla sobreviven.
* **`lanzador.h`**: `mcu-sim` como `QProcess`, su salida línea a línea, cuándo
  termina y si se estrelló. Comprueba que el ejecutable exista —con o sin
  `.exe`— antes de intentarlo. Le quita al hijo la cabecera de SystemC
  (`SYSTEMC_DISABLE_COPYRIGHT_MESSAGE`), que sale por la salida de error y en
  la consola parecía un fallo en cada arranque.
* **`dialogo_lanzamiento.h`** (capa `pantalla`): se construye con la lista —una
  casilla por bandera, un desplegable por elección, un campo con la omisión de
  muestra para lo demás, las del mismo grupo se excluyen—, más «a mano» y la
  línea que va a salir. Si el ejecutable no contesta a `--argumentos`, lo dice
  y deja placa, firmware y «a mano».

Y en la ventana: escucha **primero**, en el puerto de la configuración o, si
está cogido, en otro, sin decir nada; *Simulación ▸ Lanzar mcu-sim* (Ctrl+L),
*Lanzar otra vez* (Ctrl+R) y *Detener*; una pestaña con la salida de
`mcu-sim`, la de error en rojo; y **cerrar con el modelo corriendo** le pide
parar —su resumen, su `T_FIN`— y, si en dos segundos no ha terminado, lo mata.
`main.cpp` gana `--config` y `--lanza`.

### 15.2 Cómo se ha comprobado

El plan dice que aquí **hace falta una persona**. Sigue haciendo falta: falta
abrir la ventana en una pantalla de verdad y verlo. Lo que se ha hecho es
automatizar todo lo que esa persona miraría, y la lista de fallos que el plan
manda probar a mano, con la `VentanaPrincipal` entera en la plataforma
`offscreen` contra el `mcu-sim` de verdad (`prueba_lanzamiento`, 18):

| Grupo | Qué |
| :--- | :--- |
| L1 | `mcu-sim --argumentos` se lee; el diálogo, abierto sin lista, se la pide y sale de ella |
| L2 | `lanza()` con la configuración: el hijo se conecta solo, la consola enseña la orden con su `--gui` y lo que dice `mcu-sim`; **a tiempo real, el LED cambia cada 100 ms simulados y cada 100 ms de pared** (medido: 100 100 100 100), con los dos relojes en pantalla. Con `CAPTURAS=dir`, deja dos capturas de la ventana —LED encendido y apagado— y una del diálogo |
| L3 | **cerrar la ventana con el modelo corriendo**: `T_PARA`, y `mcu-sim` termina con 0 dando su resumen, que llega a la consola |
| L4 | **matar `mcu-sim` desde fuera** (`kill -9`; en Windows, `taskkill /F`, que aquí no se ha podido ejecutar): la ventana lo ve, lo dice, apaga el control, y se puede volver a lanzar |
| L5 | **un puerto ocupado a propósito**: escucha en otro, y el hijo se conecta a ese |
| L6 | una placa que no existe: el hijo termina con 2 sin conectarse, y la ventana lo dice con su salida de error |

Y `prueba_argumentos` (34), sin `mcu-sim`: leer el volcado y lo que no se
puede leer, la línea de órdenes, la configuración —la plantilla versionada se
lee, se guarda y se relee igual—, el diálogo construido con una lista, el
puerto cogido y **una ruta de ejecutable mala**.

En `mcu-sim`: `gui-argumentos` 11; las cinco suites y su invariante sin
cambios —`test407` 2118 y `2240553274213 ps`—; `gui-saludo` 22, `gui-marcha`
24, `gui-ordenes` 23, `gui-control` 29, `gui-proto` 64 e `interop` 47.

### 15.3 Lo que queda para una persona

Abrir la ventana en una pantalla de verdad, `Ctrl+L`, `Lanzar`, `Arrancar`, y
**ver** el LED verde parpadear a su ritmo con los dos relojes avanzando. Y en
Windows, además: que el diálogo encuentra `mcu-sim.exe` sin escribir el
`.exe`, y que cerrar la ventana con el modelo corriendo no deja un `mcu-sim`
en el administrador de tareas.

### 15.4 Lo que NO se ha hecho, que también es la fase 7

Nada bonito: esta fase es que funcione. La grabación de sesiones es la fase 8.

---

## 16. Después de la fase 7: depurar con un botón pulsado

Lo pidió el uso, no el plan: **depurar paso a paso desde CubeIDE con el botón
de la placa pulsado**. Con un botón que solo ordena mientras el ratón está
abajo, eso obliga a sujetarlo aquí y a la vez dar los pasos allí, que no se
puede. Se hizo en tres pasos, cada uno su commit:

| | Qué | Dónde |
| :--- | :--- | :--- |
| 1 | El «switch» al lado de cada botón, y *Siempre encima* | `mcu-sim-gui` |
| 2 | Los rebotes del contacto, en el modelo del pulsador | `mcu-sim` |
| 3 | El rebote como mando en marcha, el valor inicial de los mandos en el catálogo, y el deslizador que enseña su valor | los dos |

**Ninguno toca el protocolo.** El «switch» es la ventana mandando 1 y 0, que el
mando `pulsar` ya aceptaba; el rebote es física del contacto y su sitio es el
XML de la placa, no la ventana —que así sigue sin conocer un tipo—; y el valor
inicial de un mando es un atributo más del catálogo, que es XML.

### 16.1 El «switch» y *Siempre encima*

**El «switch».** Todo mando de tipo `boton` tiene ahora **dos** controles: el
de siempre (`mando:<pieza>:<idx>`), que es un dedo, y al lado uno marcable con
el texto `switch` (`fija:<pieza>:<idx>`), que deja el botón hundido hasta que
se vuelva a tocar. No es una cosa del pulsador: lo lleva cualquier mando de
tipo botón, de cualquier pieza, porque la ventana sigue sin saber qué es un
pulsador.

**La regla cuando se usan los dos**: el mando está hundido si lo está **uno u
otro**, y solo se ordena cuando eso cambia. Con el «switch» puesto, el dedo no
ordena nada —ni al bajar ni, sobre todo, al subir, que soltaría lo que el
«switch» sujeta—; quitar el «switch» con el dedo abajo tampoco. Lo comprueba
G1b de `prueba_ventana` con las seis combinaciones.

***Siempre encima*** (*Vista*, Ctrl+T) pone la ventana por encima de las
demás. Se guarda en la configuración (`vista.siempre_encima`) y se aplica al
abrir. Cambiar las banderas de una ventana la esconde, así que se vuelve a
enseñar si se estaba viendo; la prueba lo mira.

**Cómo se ha comprobado**: `prueba_ventana` 44 → **56** (el «switch» en el
panel, G1b entera y *Siempre encima*), `prueba_argumentos` 37 → **38** (se
guarda y se relee). Lo que no se ve desde aquí es que el gestor de ventanas de
cada sistema respete la bandera: eso es para una persona, en Windows sobre
todo.

### 16.2 Los rebotes, en el modelo

En `mcu-sim` y no aquí: el rebote es física del contacto, y su sitio es el XML
de la placa. `Button` admite `rebote` (ms, 2 por omisión; `no` es un contacto
ideal), `rebotes` (5) y `semilla`, con un patrón pseudoaleatorio reproducible
al picosegundo. Los bancos de pruebas de `mcu-sim` montan sus pulsadores sin
rebote, y su invariante no se mueve por el cambio del modelo —solo por la
prueba nueva, T132—. Está contado en `doc/parts.md` (`Button`) y en P-12 k del
`doc/todo.md` de `mcu-sim`.

Para esta ventana no cambia nada: el observable `pulsado` es el dedo, que no
rebota, y el contacto cambia en microsegundos, mucho más deprisa de lo que la
ventana muestrea.

### 16.3 El rebote en marcha, y los controles que nacen en su sitio

En `mcu-sim`, el pulsador tiene un segundo mando, **`rebote_ms`** (continuo,
de 0 a 20 ms), y cada `<mando>` del catálogo dice lo que vale en el modelo con
un atributo **`valor`** (`doc/protocolo.md` §3). Sin cambiar la versión del
protocolo: es un atributo más del XML.

Aquí:

* `MandoGui::valor`, leído del catálogo; si un `mcu-sim` anterior no lo manda,
  el mínimo;
* **cada control nace donde está el modelo**: el deslizador en su sitio y la
  casilla marcada o no. Colocarlo ahí no ordena nada;
* **el deslizador lleva al lado su nombre y su valor** (`valor:<pieza>:<idx>`),
  que sigue a la mano. Sin el número no se sabía qué se estaba pidiendo.

Para una pieza que esta ventana no conoce sale igual: no hay ninguna palabra
de «rebote» en el código de la ventana.

**Y cuántos rebotes** (2026-10-03, después): un tipo de mando nuevo,
**`discreto`** —un entero del rango—, que la ventana pinta como un
**desplegable** con los enteros del rango (una caja numérica si son más de 31),
y el tercer mando del pulsador, `rebotes`, de 1 a 9. En `mcu-sim`, `rebotes`
pasa a ser el número **exacto** y no un máximo: con 3, la EXTI ve 4 flancos.
`prueba_ventana` 58 → **60** (el desplegable de B1, de 1 a 9 en el 5; elegir
el 3 ordena 3), `prueba_sesion` 53 (el tercer mando, en las comprobaciones que
ya estaban) y `prueba_cruzada` 23, contra el `mcu-sim` de verdad con seis
mandos. Una ventana anterior pintaría `discreto` como un botón: las dos se
actualizan juntas.

**Cómo se ha comprobado**: `prueba_ventana` 56 → **58** (el deslizador del
rebote de B1 nace en 2 de 20 y lo dice; el número sigue al deslizador),
`prueba_sesion` 51 → **53** (el `valor` se lee, y sin él vale el mínimo) y
`prueba_cruzada` 22 → **23** contra el `mcu-sim` de verdad (cuatro mandos;
B1 dice 2 ms y B2 cero).

---

## 17. Los ejecutables, a cuenta de la fase 9

Una parte de la fase 9 —repartir la ventana sin que haya que compilarla— se ha
adelantado, porque hacía falta ya: **una etiqueta `v*` publica los
ejecutables** de las tres plataformas, igual que hace `mcu-sim` desde su
`v0.1.0`.

| Plataforma | Paquete | Cómo lleva Qt | Qué se comprueba antes de publicar |
| :--- | :--- | :--- | :--- |
| Windows | `.zip` con la carpeta | `windeployqt6`, y las DLL que Qt arrastra en MSYS2 (ICU, HarfBuzz, FreeType...) buscadas con `ldd` hasta que no falte ninguna | que con un `PATH` sin MSYS2 todo lo que carga está en el paquete o en Windows, y que **su ventana aparece**, por el título, lanzada desde PowerShell |
| Linux | AppImage dentro de un `.tar.gz` (para no perder el bit de ejecución) | `linuxdeploy` con su complemento de Qt | que lleva Qt dentro y que arranca; imprime el suelo de glibc (2.38, la de Ubuntu 24.04) |
| macOS arm64 y x86_64 | `.app` en un `.zip` hecho con `ditto` | `macdeployqt`, y firma *ad hoc* (en Apple Silicon no es opcional). Qt de Homebrew en arm64; en x86_64, desde el 2026-12-11, el del instalador de Qt (la última 6.10, `aqtinstall`; no la 6.8.3, que enlaza con el `AGL` que el SDK de macOS 26 ya no trae), porque Homebrew ya no da *bottles* para Intel | que nada apunta fuera de la `.app` (ni a Homebrew ni al Qt de la compilación), que la firma se verifica y que arranca |

**La trampa de la §8.8 queda cerrada para la ventana.** Lo que le pasó al
usuario —`hb_font_set_pterm` no encontrado en `Qt6Gui.dll`, porque había otra
`libharfbuzz` antes en el `PATH`— no puede pasar con el paquete: Windows busca
las DLL primero en la carpeta del ejecutable, y están todas ahí. Es lo que
comprueba el CI con el `PATH` recortado.

**El empaquetado corre en cada ejecución del CI**, no solo con la etiqueta: así
un push a `main` ya dice si funciona, y sus paquetes se pueden bajar de la
página de la ejecución para probarlos a mano antes de etiquetar. La etiqueta
solo añade el trabajo `publica`, que depende de los otros tres.

*(Desde el 2026-11-03 los paquetes llevan además la vista 3D, con sus módulos
de QML, y con una etiqueta hay otro sin ella por plataforma: §52.)*

`mcu-sim-gui --version` dice ahora de qué etiqueta sale (`MCU_SIM_GUI_VERSION`
en CMake): la del tag en una Release, `<versión>-desarrollo` compilado a mano.

**Cómo se ha comprobado**: el de Linux, entero aquí —AppImage, Qt dentro, que
arranca, `glibc 2.38`, el `.tar.gz`—. **Los de Windows y macOS no se han podido
ejecutar fuera del CI**, así que su primera prueba es el primer push con este
cambio: hay que mirar que los cuatro trabajos acaben en verde y bajar un
paquete antes de poner la primera etiqueta.

**El primer CI con esto** (2026-10-03): Linux y Windows en verde —en Windows,
la ventana apareció lanzada desde PowerShell con el `PATH` recortado—, y los
dos Mac en rojo antes de empezar: «no hay `build/mcu-sim-gui.app`». El parche
había dado por hecho que `qt_standard_project_setup()` convierte el ejecutable
en una `.app`, y no lo hace. Ahora lo dice `CMakeLists.txt` (`MACOSX_BUNDLE`,
con su `Info.plist`). Lo que viene detrás —`macdeployqt`, la firma, que
arranca— todavía no ha corrido nunca: el siguiente CI es su primera prueba.

**El segundo CI** (2026-10-04) llegó a `macdeployqt` en los dos Mac y se paró
en la comprobación. Dos cosas, las dos del **Qt de Homebrew**, que viene partido
en una fórmula por módulo: (1) `macdeployqt` mete todos los complementos que
encuentra —SVG, PDF, teclado virtual, WebP— y cada uno pide un framework de
otra fórmula que no sabe encontrar («Cannot resolve rpath
@rpath/QtPdf.framework…»); (2) `libbrotlicommon` acabó copiada en `Frameworks`
pero con su nombre apuntando todavía a Homebrew, y la comprobación lo cazó, que
es para lo que estaba. Ahora el script copia **solo los dos complementos que la
ventana usa** —la plataforma `cocoa` y el estilo de macOS—, ejecuta
`macdeployqt -no-plugins` con `-executable=` para cada uno, escribe el
`qt.conf`, remata con `install_name_tool` lo que queda apuntando a Homebrew, y
comprueba además que **todo `@rpath/…` esté dentro de la `.app`**. La firma, al
final y una vez: `install_name_tool` rompe la que deja `macdeployqt`.

**El tercero** (2026-10-05) pasó `macdeployqt` limpio y se paró, otra vez, en
la comprobación: los cuatro frameworks de Qt (QtCore, QtGui, QtWidgets, QtDBus)
estaban dentro, y todo el que los usaba ya los pedía por `@rpath`, pero su
**nombre propio** —el `LC_ID_DYLIB`— seguía siendo
`/opt/homebrew/opt/qtbase/lib/QtCore.framework/…`. El remate solo renombraba
las dylib sueltas. Ahora renombra **todo** binario cuyo nombre sea de Homebrew,
framework o no, con su ruta dentro de `Frameworks`; y la lógica se ha probado
aquí con imitaciones de `otool`, `install_name_tool` y `file` —corrige lo que
debe, y la comprobación sigue cazando una referencia a Homebrew o un `@rpath`
que no esté dentro—. Lo que no se puede probar sin un Mac es la firma y el
arranque.

**Lo que sigue pendiente de la fase 9**: firmar (sigue sin firma: SmartScreen y
Gatekeeper avisan, y está dicho en las notas de la Release), un instalador que
lleve **los dos** programas juntos, y bajar el suelo de Linux a 22.04, que pide
un Qt ≥ 6.3 que esa distribución no trae.

---

## 18. Placas sin MCU, y la alarma

En `mcu-sim` (P-12 l en su `doc/todo.md`) el MCU **ya no se supone**: se
declara con `<mcu>` o con `--mcu`, y si están los dos gana `--mcu`. Sin ninguno
la placa va **sin MCU**, que es una placa legítima: un circuito que solo es
electricidad, para mirarlo aquí. Para eso hay dos piezas nuevas, `Fuente` y
`Gnd`, con un límite de corriente opcional y dos observables, `corriente` (mA)
y `sobrecorriente`. La segunda llega en el catálogo con un atributo nuevo,
**`alarma="si"`** (`doc/protocolo.md` §3), sin cambiar la versión del
protocolo.

Aquí:

* `ObservableGui::alarma`, leído del catálogo; sin el atributo, falso;
* **una alarma se nota**: «○» en reposo y «⚠ SI» en rojo y negrita cuando vale
  1, y el título del recuadro de su pieza en rojo mientras alguna de sus
  alarmas esté disparada. El estilo solo se toca cuando cambia, no en cada
  muestra. Tampoco aquí aparece la palabra «Fuente»: lo dice la declaración;
* **el resumen dice «sin MCU»** cuando ni la placa ni `T_HOLA` traen uno, en
  vez de dejar un hueco;
* en el diálogo de lanzamiento, `--mcu` ya no tiene omisión: el desplegable
  empieza en «(sin decir)», que es lo que el XML diga —o ningún MCU—.

Una ventana anterior lo ve casi todo: la corriente igual, y la sobrecorriente
como un ● / ○ más, sin color. Conviene actualizar las dos juntas.

**Cómo se ha comprobado**: `prueba_ventana` 60 → **67** (G6: el texto de una
alarma, el catálogo con ella, «sin MCU» en el resumen y el rojo que llega y se
va con las muestras), `prueba_sesion` 53 → **54** (`alarma="si"` se lee, y sin
él no) y `prueba_cruzada` 23 → **31** contra el `mcu-sim` de verdad con
`placas/fuente_y_masa.xml`: saludo sin MCU, F1 limitando a sus 20 mA con el
pulsador CORTO, la sobrecorriente a 1 y un solo `T_AVISO`. `prueba_argumentos`
sigue en 38, con `--mcu` sin omisión en el volcado de prueba.

---

## 19. Varias placas enchufadas: el protocolo pasa a la versión 2

En `mcu-sim` (P-15, `doc/analisis_placas_conectadas.md` allí) hay ahora una
pieza `Conector` y un fichero `<sistema>` que junta placas —una Nucleo con un
shield, dos placas por un cable— y dice cómo se enchufan. Lo simula aplanado:
todo lo de la placa `N` se llama `N/...`. **`T_PLACA` puede traer ese
`<sistema>`**, y como eso cambia lo que significaba un mensaje que ya existía,
**el protocolo sube a la versión 2** (`doc/protocolo.md` §3). `protocolo.h` es
el mismo fichero en los dos repositorios, y lo vigila `make gui-proto`: este se
sube primero.

Aquí:

* la sesión elige la 2 con un `mcu-sim` que la ofrece, y la 1 con uno viejo;
* `junta_placa` lee un `<sistema>` además de una `<placa>`: las placas
  (`SubPlacaGui`), los acoples y cuántos hilos, y cada pieza sabe de qué
  placa es por el prefijo de su id (`PiezaGui::placa`, `id_local`);
* **el panel pone un recuadro por placa** (`placa:N`) con sus piezas dentro,
  cada una con su nombre local —`LD2`, no `N/LD2`—;
* **una pieza con más de ocho patillas las pliega** en una línea —«38
  patillas, 12 a nodos de la placa»— con la lista en la ayuda. Sin eso, un
  conector morpho se come la pantalla. Tampoco aquí aparece la palabra
  «Conector»: lo decide el número de patillas;
* **un conector enchufado dice con qué** (`acople:<pieza>`), sacado de los
  `<acopla>` del sistema;
* el resumen dice las placas, y cuántos acoples e hilos.

Una ventana anterior, con un `mcu-sim` nuevo, recibe el sistema con la raíz
`<placa>`: lo pinta, sin agrupar. Al revés, igual que siempre.

**Cómo se ha comprobado**: `prueba_sesion` 54 → **58** (un `<sistema>` se lee;
la versión elegida es la 2; lo mismo con la raíz `<placa>` no es un sistema),
`prueba_ventana` 67 → **74** (G7: un recuadro por placa, nombres locales,
patillas plegadas, el acople, y la ventana entera con un modelo falso de la
versión 2) y `prueba_cruzada` 31 → **36** contra el `mcu-sim` de verdad con
`placas/nucleo_y_shield.xml`: saludo en la 2 con un sistema de dos placas y
cuatro acoples, y el blinky encendiendo a la vez —ni una muestra distinta en
700— el LD2 de la Nucleo y el LED del shield.

---

## 20. Pilas, y cada placa descrita para poder dibujarla

En `mcu-sim` un acople puede juntar **más de dos conectores**: una pila, como
la de PC/104, donde el pin *k* es el mismo hilo en todas las placas
(`<acopla conectores="CPU/J1 L1/J1 L2/J1"/>`). Y `T_PLACA` describe ahora
**cada placa entera** —cuántas piezas, sus chips, sus conectores con su forma
y en qué acople están— y dice qué placas une cada acople y cada hilo
(`doc/protocolo.md` §3). Es **añadido a la versión 2**, que ya llevaba el
`<sistema>`, y por eso no sube: la ventana de §19 lo ignora y sigue
funcionando.

Aquí, el modelo lo recoge todo, **para que el día que se dibuje el sistema no
haya que deducir nada**:

* `SubPlacaGui` lleva sus piezas, sus chips y sus conectores (`ConectorGui`:
  forma, numeración y acople);
* `AcopleGui` es una lista de conectores con la placa de cada uno, en orden
  —dos, o los de una pila—; uno escrito solo con `a=` y `b=` se lee igual;
* `HiloGui`, con sus dos placas;
* **`PlacaGui::enlaces()`, el grafo de placas**: una arista por cada par de
  placas vecinas en un acople —en una pila, cada una con la siguiente— y una
  por cada hilo entre placas. Es lo que un dibujo necesita para poner las
  líneas.

Lo que se ve hoy: **cada conector de una pila nombra a los demás** («L1/J1,
L2/J1 (en pila)»), y **el recuadro de cada placa dice en su ayuda a cuáles
está unida y por dónde** («unida a CPU por CPU/J1 ⇄ L1/J1»). El dibujo queda
para después, y para que sea fiel harán falta datos que `mcu-sim` todavía no
tiene: el tamaño de cada placa y dónde va cada conector.

**Cómo se ha comprobado**: `prueba_sesion` 58 → **62** (cada placa con su
descripción, un acople de tres, el hilo, y el grafo), `prueba_ventana` 74 →
**76** (G8: los conectores de una pila y la ayuda de cada placa; G7 con su
ayuda nueva) y `prueba_cruzada` 36 → **43** contra el `mcu-sim` de verdad con
`placas/pila_pc104.xml`: tres placas descritas, un acople de tres, el grafo
CPU - L1 - L2, y el blinky encendiendo a la vez el LED de dos módulos de la
pila.

## 21. Ilustraciones, fase 1: el dibujo de cada placa

Primera de las fases de `doc/analisis-uso-ilustraciones.md` §13: **pintar el
SVG de una placa**, con las piezas que se encuentran en él como elementos
vivos encima, y **decir qué se ha encontrado**. Solo lectura: los efectos y
los mandos son las fases 2 y 3. Con lo decidido el 2026-10-06 —por id y por
tabla de enlaces, sin atributos `mcusim:` de momento; la ilustración no
sustituye al panel; los dibujos viajan con la placa—.

**Leer el dibujo** (`dibujo.{h,cpp}`, sin widgets). `DibujoPlaca::carga`
recorre el SVG una vez con `QXmlStreamReader` y a la vez lo **limpia**: quita
las `<image>` que no llevan el dibujo dentro (`data:`) y los `<use>` que
apuntan a otro fichero —un dibujo puede venir de otra máquina, y así no lee
uno de esta—, y los `<script>` y `<foreignObject>`, y lo dice. De paso apunta
los ids y los **repetidos**. Nada de más de 8 MiB, el techo del protocolo.
Qt SVG no deja tocar su árbol, así que el fondo sin los elementos vivos
(`sin()`) se hace igual: reescribiendo el texto sin esos subárboles. Ojo con
`QXmlStreamWriter::writeCurrentToken`: se inventa un prefijo para el espacio
de nombres por omisión (`n1:svg`) y, a la segunda pasada, lo declara dos
veces; los elementos se escriben a mano, con el nombre tal como venía. El
dibujo limpio de la Nucleo de ejemplo sale **idéntico píxel a píxel** al
original.

**Encontrar las piezas** (`DibujoPlaca::enlaza`): primero la **tabla de
enlaces** (`pieza` → `elemento`, y un `efecto` para la fase 2) y después el
**id**, comparado con el nombre de la pieza **dentro de su placa**
(`id_local`): en un sistema, el dibujo de `N` encuentra `N/LD2` por `LD2`, y
nunca una pieza de otra placa. Una entrada de la tabla rota —una pieza que no
hay, un elemento que no hay, una pieza dos veces— se dice, y la pieza se busca
por su id como si la entrada no estuviera. El **informe** (`InformeDibujo`)
dice en una línea cuántas piezas hay en el dibujo y cuáles faltan, y en el
detalle todo lo demás. Hoy la tabla la pasa quien llama, y la ventana la pasa
vacía: llegará del XML de la placa con `T_ILUSTRACION` (fase 4).

**Pintarlo** (`ilustracion.{h,cpp}`). `VistaPlaca` es un `QGraphicsView`
sobre una escena en las unidades del viewBox: el **fondo**, el SVG sin los
elementos vivos —sin quitarlos, un botón hundido saldría dos veces— y en
caché; y un `QGraphicsSvgItem` por **pieza encontrada** sobre el renderer del
SVG entero (`setElementId`), con la transformación de sus grupos, que
`boundsOnElement` no aplica: así cae donde estaba aunque su grupo lo mueva, lo
escale o lo gire. `VistaIlustracion` es la pestaña: un recuadro por placa
(`QFrame`, no `QGroupBox`, que son los del panel) con su dibujo o un hueco, un
botón «Abrir dibujo…» y el informe.

**En la ventana**, el centro pasa a tener **dos pestañas, «Ilustración» y
«Panel»**. Si hay dibujo se enseña la ilustración; el panel sigue en la suya,
entero. Mientras `mcu-sim` no mande los dibujos, se abren a mano: «Vista ▸
Abrir dibujo de la placa…» (Ctrl+D), o el botón del recuadro; en un sistema,
preguntando antes de qué placa. Lo encontrado va a la lista de avisos, línea a
línea. Y la ventana **recuerda cada dibujo por el nombre de la placa**: al
lanzar otra vez, o en las dos placas iguales de una pila, sale solo.

**Dependencias**: `Qt6::Svg` y `Qt6::SvgWidgets`. En el CI, `qt6-svg-dev` en
Ubuntu y `qt6-svg` en MSYS2; el `qt` de Homebrew ya lo trae. No hace falta
ningún complemento nuevo: se usa la biblioteca, y los guiones de empaquetado
copian lo que el ejecutable enlaza.

**Cómo se ha comprobado**: `prueba_ilustracion`, nueva, **50** comprobaciones
sobre un SVG de prueba hecho para pillar cada cosa —un elemento dentro de un
grupo trasladado, otro trasladado y escalado, otro girado, un id repetido, una
`<image>` a `file:///etc/passwd` y otra incrustada—: lo que no es XML, lo que
no es SVG y lo que pesa demasiado; los ids, la limpieza y las cajas; la tabla
antes que el id y sus entradas rotas; en un sistema, cada placa con lo suyo;
**píxeles**: cada pieza en su sitio, el escalado hasta donde llega, el girado
girado —la esquina del cuadrado sin girar es fondo—, y el fondo **sin** la
pieza viva —apartada, donde estaba se ve la placa—; y la ventana: las dos
pestañas, abrir a mano, el informe en los avisos, el panel intacto, un
recuadro por placa en un sistema y el dibujo recordado al volver a conectar.
Las demás pruebas, igual.

## 22. Ilustraciones, fase 2: los observables sobre el dibujo

Lo que la pieza deja ver, **en el dibujo**: §8 de
`doc/analisis-uso-ilustraciones.md`. Como en el panel, **sin conocer un
tipo**: el efecto lo decide la declaración de los observables y los mandos de
la pieza.

| Lo que declara la pieza | En el dibujo |
| :--- | :--- |
| Un 0/1 sin unidad que no es alarma (`encendido`) | **Brillo**: un halo del color del elemento, encima, más claro en el centro |
| … y un observable con unidad (`corriente`, mA) | La **intensidad** del brillo: 0,3 + 0,7·√(I/Imax) —desde el §43, en escala logarítmica—. El LED azul de la Discovery, que apenas conduce, se ve más tenue que el verde sin que la ventana sepa por qué |
| Un 0/1 y un mando `boton` (`pulsado`) | La tapa **hundida**: el elemento al 88 % y un poco apagado |
| Un observable `alarma` a 1 (`sobrecorriente`) | Un **contorno rojo** alrededor, al momento, que parpadea cada 500 ms |
| Otro numérico que la pieza sugiere | Una **etiqueta** debajo, con su valor y su unidad |
| Todo | La **ayuda emergente** del elemento, con todos sus valores |

La tabla de enlaces cambia el efecto de una pieza (`brillo`, `hundido`,
`ninguno`); uno que no existe se dice en el informe y se usa el de la
declaración. **El color del halo** se saca pintando el elemento en una imagen
de 24 × 24 y promediando sus píxeles, una vez al cargar: Qt SVG no dice de qué
color pinta algo, y en un dibujo con hoja de estilo va por clase. Una regla
por declaración tiene sus rarezas, y se aceptan: el `presente` de un cristal
es un 0/1, así que un cristal dibujado brilla mientras oscila.

**Cada muestra cambia una opacidad, una escala o un texto**, y solo si ha
cambiado: el fondo no se vuelve a pintar.

**La suscripción es la unión** de lo que pintan el panel y la ilustración:
el brillo necesita la `corriente`, que el panel no pinta. Se pide con
T_LISTO, como siempre, y **otra vez si se abre un dibujo con el modelo ya
esperando o corriendo** —vale la última—; `mcu-sim` la acepta también en
marcha. Las muestras van a los dos.

**Cómo se ha comprobado**: `prueba_ilustracion` 50 → **75**. Los efectos por
declaración y por la tabla; el color del halo; **píxeles** del LED apagado,
encendido —el centro se aclara— y con poca y mucha corriente —el halo, más o
menos rojo alrededor—; la tapa hundida —su borde ya no es azul—; el contorno
de una Fuente con sobrecorriente, rojo, que parpadea y se apaga al volver; su
etiqueta en mA, centrada debajo; la ayuda con todos los valores; y en la
ventana, la suscripción nueva al abrir el dibujo —la del panel y, detrás, la
corriente del LED— y una instantánea que enciende el LED del dibujo y hunde
su botón a la vez que el panel.

## 23. Ilustraciones, fase 3: los mandos sobre el dibujo

Lo que se le puede hacer a una pieza, **sobre su dibujo**: §9 de
`doc/analisis-uso-ilustraciones.md`. El clic es para el **primer mando** que
declara la pieza, y lo que hace lo dice su tipo, como en el panel:

| El primer mando | Con el ratón sobre el elemento |
| :--- | :--- |
| `boton` | Hundido mientras el ratón está abajo —el máximo— y suelto al soltarlo —el mínimo—. **Ctrl+clic** lo deja hundido hasta el siguiente Ctrl+clic: el «switch» del panel (§16). Hundido si lo está uno U otro, y solo se ordena cuando eso cambia. La tapa se hunde al momento, sin esperar la muestra |
| `interruptor` | Cada clic lo cambia; un doble clic, dos veces |
| `continuo` | Un clic abre encima un deslizador, con su nombre y su valor; la rueda lo mueve un veinteavo del rango por muesca |
| `discreto` | Lo mismo con una caja numérica; la rueda, de uno en uno |

**Con el botón derecho, un menú con todos los mandos** de la pieza: los que
no son el primero —el rebote de un pulsador— están ahí y, como siempre, en el
panel. Sobre una pieza con mandos el cursor es una mano, y su ayuda dice qué
hace el ratón. Los mandos del dibujo **se encienden y se apagan con los del
panel** —con T_LISTO, con T_FIN, al irse el modelo—, y al apagarse se olvida
un botón a medio pulsar y se cierra el menú abierto. Las órdenes salen por
`VistaIlustracion::orden` al mismo `Sesion::ordena` que las del panel: el
modelo no distingue de dónde viene una orden.

**Cada vista lleva su propio estado** de cada mando: el «switch» del panel y
el Ctrl+clic del dibujo no se ven el uno al otro, y cada control nace en el
`valor` del catálogo. Lo que de verdad hay en el modelo lo dicen las muestras:
la tapa hundida es `pulsado`. Juntarlos haría falta si se quiere que el
deslizador de un dibujo siga al del panel; de momento no se ha echado en
falta.

Una cosa de Qt que se ve en las pruebas: **con un menú abierto, la rueda no
llega a otra ventana**: primero se cierra el menú.

**Cómo se ha comprobado**: `prueba_ilustracion` 75 → **107**, con el ratón de
verdad —eventos a la superficie de la vista, sin QtTest—: el boton al bajar y
al subir y su tapa al momento, Ctrl+clic y lo que no ordena un clic normal con
él puesto; el interruptor, también con doble clic; el deslizador y la caja del
clic, en el valor del modelo; la rueda, con sus topes; el menú del botón
derecho con los tres mandos de un pulsador; el cursor; nada con los mandos
apagados, ni el botón que estaba abajo; y en la ventana, los mandos del dibujo
apagados hasta T_LISTO, un clic que sale como T_ORDENES y apagados otra vez
con T_FIN. A mano, contra el `mcu-sim` de verdad con
`placas/nucleo_y_shield.xml` y el dibujo de ejemplo de la Nucleo en `N`: el
blinky enciende el LD2 del dibujo a la vez que el del panel.

## 24. Ilustraciones, fase 4: el dibujo lo manda `mcu-sim`

Hasta aquí el dibujo se abría a mano. Ahora **viaja con la placa**, como se
decidió: `mcu-sim` lo encuentra —el que declara la placa con
`ilustracion="x.svg"`, o el SVG que se llama como ella— y lo manda en el
saludo. Lo de aquel lado está en su `doc/parts.md` §2.6.

**`T_ILUSTRACION`** (`0x0005`, `doc/protocolo.md` §3): uno por **fichero**,
entre el catálogo y `T_LISTO`, con las placas que lo usan —el mismo módulo dos
veces en una pila, una vez— y el SVG tal cual tras las cabeceras. Es un tipo
nuevo y **la versión no sube**: una ventana anterior lo salta. `protocolo.h` y
`proto_io.h` —que sabe que es conocido— cambian aquí primero, como siempre.

**La tabla de enlaces llega en `T_PLACA`**: la placa la escribe en su XML
(`<ilustracion><enlace pieza elemento efecto/></ilustracion>`) y `mcu-sim` la
reenvía dentro de la raíz o de la `<placa id>` de cada placa del sistema.
`PlacaGui::tabla_de(id)` la da, y es la que la ventana aplica a cada dibujo,
llegue del modelo o se abra a mano.

**En la ventana**, `Sesion` lee cada `T_ILUSTRACION` (`ilustraciones()` y la
señal `ilustracion`) y la ventana lo pone en sus placas como si se hubiera
abierto: el informe a los avisos —ahora diciendo de qué fichero es—, la
pestaña Ilustración delante y la suscripción otra vez si hiciera falta. Un
dibujo del modelo **manda** sobre uno abierto a mano y recordado; una placa
que el modelo nombra y no existe se dice.

**Lo que no se ha hecho, decidido así**: la biblioteca de dibujos de la
propia ventana (§6 c del análisis) —los dibujos viven junto a las placas— y
los atributos `mcusim:` en el SVG —basta el id y la tabla—.

**Cómo se ha comprobado**: `prueba_ilustracion` 107 → **118** (I9: leer un
`T_ILUSTRACION`, la tabla en `T_PLACA` de una placa suelta y de un sistema, y
la ventana poniendo cada dibujo en su placa con su tabla) y `prueba_cruzada`
43 → **44**, contra el `mcu-sim` de verdad: `placas/nucleo_y_shield.xml` trae
un `T_ILUSTRACION` con el dibujo de la Nucleo para la placa N, y ninguno para
el shield. En `mcu-sim`, `make gui-sistema` C10.

## 25. Ilustraciones, fase 5: el dibujo generado, y la bandeja

§7 del análisis: **ninguna placa se queda sin ilustración, y ninguna pieza sin
sitio**.

**El dibujo generado** (`generado.{h,cpp}`). Una placa sin dibujo —o cuyo
dibujo no se puede leer— recibe uno que la ventana escribe con lo que sabe de
ella, **sin conocer un tipo**: un rectángulo verde con el nombre, sus chips
como cuadrados oscuros con su tipo, cada pieza con un glifo según su
declaración (`glifo_de`) —un botón si su primer mando es `boton`, un
interruptor, un mando giratorio si es `continuo` o `discreto`; sin mandos, un
piloto si tiene un 0/1 que no es alarma, un recuadro de medida si tiene otro
observable, y una pieza gris si no tiene nada— con su nombre debajo, y cada
**conector** de un sistema con su forma de verdad —filas, columnas y
numeración de `T_PLACA`— como una tira de pines a 2,54 mm. **Es un SVG de
verdad**, en milímetros, con el id de cada pieza y de cada pin (`J1`,
`J1.1`…): pasa por `DibujoPlaca` como cualquier otro, y brilla, se hunde y se
pulsa igual. En una placa suelta `T_PLACA` no describe sus conectores, y van
como una pieza más.

**La bandeja.** Si el dibujo de una placa no trae todas sus piezas, las que
faltan **y dejan ver o tocar algo** (`para_bandeja`) van a un dibujo generado
pequeño, «sin dibujar», a la derecha del dibujo. Una resistencia de pull-up
que no se dibuja no es una pieza perdida: se queda fuera.

**Para eso `VistaPlaca` aprende a tener CAPAS**: el dibujo de una placa y su
bandeja, cada una colgando de un item raíz que la coloca y la escala, con todo
lo suyo —fondo, vivos, halos, contornos, etiquetas— en las coordenadas de su
dibujo. Ponerla, cambiarla o quitarla (`pon_capa`, `quita_capa`) rehace los
índices de piezas y observables. La escena va en las unidades de la primera
placa, así que con una sola capa sigue siendo su dibujo, como en la fase 1.
**La escala (§10)**: un dibujo que dice su `width` o su `height` en una medida
de verdad (mm, cm, in, pt, pc) se pone a esa escala (`mm_por_unidad`); uno que
no la dice mide lo que la placa más alta que sí la diga, o 80 mm. Es lo que
deja la bandeja —en mm— al tamaño de su placa, y lo que la fase 6 necesita
para poner varias juntas.

**En la ventana** cada recuadro nace con el generado, y un dibujo de verdad
—del modelo o abierto a mano— lo sustituye; uno que no sirve se dice y deja el
que había. **Solo un dibujo de verdad hace que se vea primero la
ilustración**: con generados, el panel sigue delante, que es la vista de
siempre. Y como un generado también brilla, **la suscripción crece**: la
corriente de un LED dibujado así se pide desde `T_LISTO` (`prueba_ventana` lo
dice ahora).

**Cómo se ha comprobado**: `prueba_ilustracion` 118 → **134** (I10): el glifo
de cada pieza por lo que declara; el generado se lee, encuentra todas sus
piezas y se usa —un clic cambia su interruptor, su piloto brilla, su botón se
hunde—; la CPU de la pila con su chip y su J1 de 64 pines en zigzag, a 2,54
mm, y la J9 de una fila de L2; la bandeja con X3 —que deja ver algo— y sin
R35 —que no—, a la derecha y a la escala del dibujo, con X3 brillando en ella;
y la escala de un dibujo que no dice su tamaño. Las de antes, adaptadas: el
hueco de un recuadro sin dibujo es ahora su generado.

## 26. Ilustraciones, fase 6: varias placas, una al lado de otra

§10 del análisis, con lo que se pidió: **las placas de un sistema una al lado
de otra, y líneas para las conexiones entre conectores**. Las placas apiladas
—un shield encima de su Nucleo— no se han hecho.

**Un dibujo para todas.** La pestaña deja de tener un recuadro con su dibujo
por placa: tiene una **fila por placa** —su nombre, lo encontrado en su
dibujo y su «Abrir dibujo…»— y debajo **una sola vista** con todas. Cada
placa es una capa de esa escena (fase 5), en el orden del sistema, centradas
en vertical, a 30 mm unas de otras y **a la misma escala**: la de sus
milímetros. Un dibujo que no dice su tamaño se iguala en altura a la placa más
alta que sí lo dice, y se avisa en su informe. La escena va en las unidades de
la primera placa, y la bandeja de cada una sigue a su derecha.

**Las líneas** (`VistaPlaca::lineas()`): una por cada par de conectores
enchufados —en una pila, cada uno con el siguiente, que es el grafo de
placas de §20—, del color de su acople, y una **de trazos** por cada hilo
entre placas. Enganchan en el **elemento** del conector en el dibujo de su
placa —`N/CN5` es el `CN5` del dibujo de `N`, y un generado los trae todos—,
por el lado que mira a la otra placa; un hilo, en su pin si está dibujado
(`CN5.7`), en su conector si no, y **en el borde de la placa** si tampoco: el
pin de un chip, por ejemplo. Son curvas que salen y entran en horizontal, por
encima de las placas y un poco transparentes, con una ayuda que dice qué unen
(«N/CN5 ⇄ S/J5», «(en pila)»). Se vuelven a trazar cada vez que cambia un
dibujo.

**Un detalle que salió al probarlo con la Nucleo de verdad**: la escala de
cada capa se medía contra la primera capa que se había puesto, y no contra la
primera placa del sistema; al llegar el dibujo de la Nucleo después de su
generado, el shield quedaba a 266 mm. Ahora las dos son la primera del
sistema.

![La Nucleo con su dibujo y el shield generado, unidos por sus cuatro conectores](img/ilustracion-sistema.png)

*`placas/nucleo_y_shield.xml` con el `mcu-sim` de verdad: la Nucleo con su
dibujo, el shield generado y una línea por conector Arduino. El blinky
enciende a la vez el LD2 de la Nucleo y el LD_D13 del shield.*

**Cómo se ha comprobado**: `prueba_ilustracion` 134 → **148** (I11): una sola
vista y una fila por placa; las placas a 30 mm, centradas; las líneas del
acople y del hilo, de lado a lado de CN5 y J5 y de pin a pin, y su color en
los píxeles; el dibujo de verdad de la Nucleo a su tamaño, el shield
recolocado y las líneas saliendo de su CN5; uno sin milímetros, igualado y
avisado; y la pila, con sus tres líneas —dos de la pila y el hilo, que sale
del borde de la CPU porque el pin del chip no está dibujado—. A mano, con el
`mcu-sim` de verdad: `placas/nucleo_y_shield.xml` con el dibujo de la Nucleo
y el shield generado, sus cuatro conectores unidos y el blinky encendiendo a
la vez el LD2 de una y el LED de la otra; y `placas/pila_pc104.xml`, tres
generados en fila.

## 27. La ilustración, en su propia ventana

Para aprovechar mejor la pantalla, la ilustración **sale de la ventana
principal**: ya no es una pestaña junto al panel, sino **una ventana aparte**
(`ventana_ilustracion`), que se pone donde se quiera y tan grande como se
quiera —en otra pantalla, junto al IDE— mientras la principal se queda con el
panel, los mandos de la simulación y los avisos. El centro de la principal
vuelve a ser solo el panel, sin pestañas.

* **Se abre sola** en cuanto alguna placa trae dibujo de verdad —el que manda
  `mcu-sim` o uno abierto a mano—, que es cuando antes se pasaba a la pestaña
  *Ilustración*. Con solo dibujos generados no se abre, pero está.
* **«Vista ▸ Ilustración» (Ctrl+I)**, marcable, la abre y la cierra cuando se
  quiera; se enciende en cuanto hay placa. **Cerrarla solo la esconde**, y el
  menú se entera: sigue al día con la simulación y, al volver a abrirla, sale
  donde estaba y del tamaño que tenía.
* **La primera vez** toma el tamaño que pide el dibujo, sin pasar de tres
  cuartos de la pantalla, y se coloca **al lado** de la principal —a la
  derecha, o a la izquierda si no cabe— para no taparla.
* Es **hija** de la principal (`Qt::Window`): se cierra con ella, no cuenta
  como «la última ventana» para salir, y un modelo nuevo cambia lo que tiene
  dentro, no la ventana. Su título dice qué placas enseña
  («Ilustracion — nucleo-f446re + shield-…»).
* **«Siempre encima»** vale para las dos ventanas: es la ilustración la que se
  quiere ver mientras se depura en el IDE.

**Cómo se ha comprobado**: `prueba_ilustracion` 148 → **153** (I4): sin placa
no hay ventana de ilustración ni pestañas, y Ctrl+I está apagado; con la placa
existe, hija de la principal y escondida mientras solo hay generado; Ctrl+I la
abre con el nombre de la placa en el título; cerrarla la esconde y desmarca el
menú; un dibujo la abre sola; el panel sigue entero en la principal; «Siempre
encima» marca y desmarca las dos; y un segundo modelo reusa la misma ventana.

## 28. Un hilo que llega a un pin dibujado no lo tapa

Las líneas de un sistema (§26) llevaban un punto de 2,6 mm en cada extremo.
En un conector entero se ve bien, pero cuando un hilo llega a **un pin
dibujado** —`F/P1.TX`, y el dibujo tiene un `P1.TX`— el punto tapaba un pin
de 1 mm, y ese pin se veía distinto de sus vecinos: en el adaptador FT232RL,
RX, TX y GND salían como discos grises y DTR, VCC y CTS como pines. Ahora,
en un pin dibujado, la línea llega a su borde y no lleva punto; en un
conector o en el borde de una placa lo sigue llevando, que ahí marca de dónde
sale.

**Cómo se ha comprobado**: `prueba_ilustracion` 153 → **154** (I11): la
línea del acople lleva sus dos puntos, la del hilo de pin a pin ninguno, y la
que sale de un conector porque el pin no está dibujado, solo el de ese lado.

## 29. El mando de un encoder: el efecto `giro`, y la rueda que atraviesa

Pedido por el uso: `mcu-sim` trae un `Encoder` —el del módulo KY-040, con su
pulsador en el eje— y su dibujo, `placas/ky040.svg`, tiene en el centro un
mando que hace las dos cosas. Son dos piezas, una encima de otra: el anillo
moleteado, `ENC`, y la tapa del centro, `SW1`. Hacían falta dos cosas:

1. **El efecto `giro`**, que solo pone la tabla de enlaces: el elemento gira
   sobre el centro de su caja con el primer numérico que la pieza sugiere,
   tomado como posiciones enteras de `min` a `max` —una vuelta son
   `max - min + 1`; la posición `min` es el dibujo tal cual—. El anillo del
   encoder sigue a `posicion`, de 0 a 29: 12° por clic, a la derecha. Ese
   numérico **no lleva etiqueta**: ya lo dice el giro, y la ayuda emergente
   sigue diciendo el valor. Una pieza sin numérico sugerido no puede girar:
   se dice en los avisos del dibujo y se queda sin efecto.
2. **La rueda atraviesa.** Si lo que hay bajo el ratón no tiene un mando
   continuo ni discreto —la tapa es un `boton`—, la rueda es para la primera
   pieza de debajo que sí lo tenga. Así, sobre la tapa, el clic aprieta el
   pulsador y la rueda gira el encoder; sobre el anillo, la rueda lo gira y el
   clic abre su caja numérica, como cualquier mando discreto.

**Cómo se ha comprobado**: `prueba_ilustracion` 154 → **163** (I12): un
encoder con su tapa encima y otro sin numérico; el giro elegido y el aviso del
que no puede; el centro de giro; la marca arriba en la posición 0 y abajo en
la 15, por los píxeles; 90° en la 7,5 y 348° en la 29; sin etiqueta y con la
posición en la ayuda; el clic en la tapa para el pulsador y la rueda, sobre la
tapa y sobre el anillo, para el encoder.

## 30. Una pantalla: las imágenes, por T_IMAGEN

Pedido por el uso: `mcu-sim` trae una pantalla TFT de 1,8" y 128x160 con su
ST7735S (`placas/tft_128x160.xml`), y durante la simulación tiene que verse lo
que enseñaría la de verdad. Un observable es un número; una pantalla son
60 kB. Hacía falta un camino nuevo, sin romper el que había:

1. **El catálogo declara la imagen**, `<imagen>`, con un `id_obs` del mismo
   espacio que los observables y detrás de todos ellos —los de siempre no se
   mueven—, su nombre, su tamaño y su formato, RGB888 (`doc/protocolo.md`
   §3). `lee_catalogo` la guarda en `PiezaGui::imagenes`.
2. **Se pide en la misma suscripción**, con su `id_obs`: el panel y la
   ilustración la ponen en lo que pintan, y la suscripción de siempre la
   lleva.
3. **Llega en `T_IMAGEN`** (`0x0015`), solo cuando cambia, con la luz aparte
   (§4.1 del protocolo). `Sesion` la entrega con la señal `imagen()`; uno que
   no mide lo que dice se ignora y se dice. Hubo que añadirlo a
   `es_conocido()` de `proto_io.h`, la copia compartida: sin eso, la conexión
   lo saltaba como desconocido y no llegaba nada.
4. **En el panel**, la imagen tal cual, a su tamaño en píxeles, en el recuadro
   de su pieza (`img:<id_obs>`), con su luz.
5. **En la ilustración, el efecto `pantalla`**, el de omisión de una pieza con
   imagen: un `QGraphicsPixmapItem` hijo del elemento —va con él y con las
   transformaciones de sus grupos— que pinta la imagen llenando su caja. Si
   el elemento es apaisado y la imagen no, girada un cuarto de vuelta a la
   izquierda: es como va el vidrio del módulo, con el cable plano hacia el
   conector. Hasta la primera imagen se ve el elemento tal cual.
6. **En un dibujo generado**, un vidrio oscuro con la forma de la imagen, y la
   pieza va a la bandeja si al dibujo le falta.

**Cómo se ha comprobado**: `prueba_ilustracion` 163 → **177** (I13): el
catálogo con su imagen; el glifo y la bandeja; el efecto por omisión y la
suscripción; los píxeles de la imagen girada sobre un vidrio apaisado —la fila
de arriba a la izquierda, la columna izquierda abajo—, sin luz y a media luz;
una imagen corta, que no se pinta; y en la ventana, con un modelo falso, la
suscripción que la pide, el panel y el dibujo que la reciben, y un
`T_IMAGEN` malformado. Contra el `mcu-sim` de verdad, su `make gui-marcha`
M6 y M7.

## 31. Una placa montada de otra manera: el dibujo girado

Pedido por el uso: la pantalla TFT de pie, con el conector abajo, o del revés.
No hace falta un dibujo por postura: `mcu-sim` admite `giro="90"` (180, 270)
en una placa o en su `<placa id>` de un sistema, y manda el MISMO SVG con el
viewBox y el tamaño girados y todo dentro de un `<g transform>`. Para la
ventana es un dibujo más, con un grupo más, y casi todo funcionaba ya: cada
pieza viva lleva las transformaciones de sus grupos, y lo que se le pone
encima como hijo -la imagen de una pantalla- gira con ella.

Lo único que hubo que cambiar es el aviso de «girado» (`DibujoPlaca::girado`):
avisaba de cualquier grupo que girase, porque entonces la caja de la pieza es
aproximada. Con un cuarto o media vuelta la caja es exacta, y el aviso salía
para todas las piezas de la placa sin decir nada útil. Ahora solo se avisa de
un giro que no sea de cuarto en cuarto.

**Cómo se ha comprobado**: `prueba_ilustracion` 177 → **180**: un cuarto y
media vuelta no son «girado» y su caja es exacta; y la imagen de una pantalla
sobre una placa girada 90 grados gira con ella. Contra el `mcu-sim` de
verdad, su `make gui-sistema` C15.

## 32. El aspa de un servo: el efecto `angulo`

Pedido por el uso: `mcu-sim` trae un `Servo` —el SG90— y su placa,
`placas/servo_sg90.xml`, cuyo dibujo tiene el aspa en el eje. El servo deja
ver `angulo`, en grados —unidad `°`—, de −90 a 90 en uno normal y de 0 a 360
en uno de giro continuo. `giro` no vale: toma el numérico como posiciones
enteras y reparte una vuelta entre ellas. Hacía falta otro efecto:

1. **`angulo`**, el de omisión de una pieza que sugiere un numérico **en
   grados**, y que la tabla de enlaces también puede pedir: el elemento gira
   sobre el centro de su caja tantos grados como diga ese numérico, a la
   derecha los positivos, sin vueltas ni posiciones. El dibujo pone el aspa
   en el 0.
2. Ese numérico **no lleva etiqueta**: ya lo dice el aspa, y la ayuda
   emergente sigue diciendo el valor.
3. Pedido por la tabla en una pieza sin numérico en grados, **se dice** en los
   avisos del dibujo y se queda sin efecto.

El centro de giro es el de la caja del elemento, como con `giro`. Para que
sea el eje aunque el aspa sea de una sola pala, el dibujo lleva dentro del
elemento un círculo **sin pintar** centrado en el eje y más grande que todo
lo demás: Qt SVG lo cuenta en la caja aunque no pinte nada.

El cuerpo y el aspa del servo son **variantes** del dibujo
(`SERVO.cuerpo@azul`, `SERVO.aspa@cuatro`...), y las resuelve `mcu-sim` antes
de mandarlo: a la ventana le llega un SVG normal.

**Cómo se ha comprobado**: `prueba_ilustracion` 180 → **186** (I14): un servo
con un aspa de una pala y un LED con `angulo` en la tabla; el efecto por
omisión y el aviso del que no puede; la caja, que es la del círculo sin
pintar; la pala arriba en el 0, a la derecha en +90 y arriba a la izquierda
en −45, por los píxeles; los grados tal cual; sin etiqueta y con el ángulo en
la ayuda. Contra el `mcu-sim` de verdad, su `make gui-marcha` M8 y
`make gui-ordenes` O7.

## 33. Las líneas entre placas, a la vista solo si se piden

Pedido por el uso: en un sistema con varias placas cableadas
—`placas/nucleo_f446re_servo.xml`, con el servo, el encoder y la pantalla—
las líneas de todos los hilos a la vez tapan el dibujo, y casi nunca hacen
falta todas.

1. **Nacen escondidas.** La ilustración de cada simulación empieza sin
   ninguna línea a la vista; se siguen trazando como antes (§26), solo que
   invisibles.
2. **Un botón por placa**, en su fila, a la izquierda del nombre
   (`conexiones:<placa>`): un icono con dos placas y un cable —gris y de
   trazos, apagado; con el cable del color del primer acople, encendido—.
   Enseña o esconde LAS LÍNEAS DE ESA PLACA: una línea se ve si están
   encendidos los de cualquiera de sus dos placas, así que encender el del
   servo enseña sus tres hilos con la Nucleo, y no los del encoder.
3. Lo elegido **se recuerda** al volver a trazar las líneas: abrir otro dibujo
   para una placa las recoloca y no las vuelve a esconder
   (`VistaPlaca::muestra_lineas`, `lineas_visibles`).
4. Una placa que **no está unida a ninguna otra** tiene el botón apagado, y su
   ayuda lo dice. Una placa suelta —no un sistema— no lo lleva.

**Cómo se ha comprobado**: `prueba_ilustracion` 186 → **195** (I11): las dos
líneas de la Nucleo y el shield nacen escondidas y no se ven en los píxeles;
el botón de N las enseña y se ven; con el de S y sin el de N siguen a la
vista, y sin ninguno, escondidas; un dibujo nuevo en N no las esconde; en la
pila, el botón de CPU enseña su acople y su hilo y no el acople de L1 con L2,
y el de L1 sus dos acoples y no el hilo; una placa sin uniones tiene el botón
apagado, y una placa suelta no lo tiene.

## 34. Colocar las placas: el botón «Edición», mover y girar

Pedido por el uso, con el análisis y el plan en
[`doc/analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md):
mover, girar y escalar las placas de la ilustración, el tamaño del lienzo, y
que se recuerde. Esta es su fase 1: mover y girar.

1. **El botón «Edición»** (`edicion`), arriba en la ventana de la
   ilustración. Se queda pulsado hasta que se vuelve a pulsar. Pulsado, el
   ratón coloca las placas y los mandos del dibujo no hacen nada:
   `VistaPlaca::mandos_activos()` es falso aunque el modelo corra, y lo que
   estuviera a medias —un botón con el dedo encima, un menú— se suelta. Al
   volver a pulsarlo, el botón queda sin pulsar y los mandos vuelven como
   dijera el modelo. Mientras está pulsado, una línea a su lado dice qué se
   puede hacer.
2. **Arrastrar una placa** la mueve, con su bandeja. Al soltarla se queda en
   milímetros enteros. La primera vez que se toca una placa, todas se quedan
   donde están (`VistaPlaca::Ajuste::fija`), y una que nadie ha tocado se
   coloca sola, a la derecha de las fijas. Mientras se arrastra, la vista no
   se reencaja: la placa no salta bajo el ratón.
3. **Girar, de 90 en 90 grados y sobre su centro**: con un doble clic, a la
   derecha; con Mayús+rueda, hacia un lado o hacia el otro; o con el botón
   derecho, que tiene los dos giros, «Dejar que esta placa se coloque sola» y
   «Colocar todas como al principio». Es un giro de la vista: el `giro=` del
   XML lo aplica `mcu-sim` al SVG, y este va encima.
4. **Lo que va con la placa**: está todo colgado de su raíz, así que sus
   piezas, sus halos, sus contornos y la imagen de su pantalla van solos.
   **Las etiquetas** no: se les quita el giro de la placa y se ponen
   centradas bajo su pieza en la escena (`coloca_etiqueta`).
5. **Las líneas** salen por el lado del conector que mira a la otra placa:
   izquierda o derecha, como siempre, o arriba o abajo si la otra está más
   encima o debajo que de lado. Es lo que pasa con un conector que ha quedado
   de pie.
6. Sin tocar nada, todo es como antes: la colocación automática no cambia, y
   la escena de una placa suelta sigue siendo su dibujo, justo.

`VistaPlaca` gana `pon_edicion`, `gira_placa`, `mueve_placa`, `restablece`,
`restablece_todas`, `placa_en`, `ajuste` y la señal `disposicion_cambiada`,
que es lo que usará la fase 3 para guardar.

**Cómo se ha comprobado**: `prueba_ilustracion` 195 → **210** (I15). Primero,
un sistema con dos placas:

* el botón, sin pulsar y luego pulsado, con los mandos apagados;
* un arrastre con el ratón, que deja la placa a milímetros enteros y la otra
  quieta, y la línea que la sigue;
* el doble clic que la gira sobre su centro, con el conector de pie y la
  línea llegando a su borde;
* Mayús+rueda, el menú y la rueda sola, que no gira;
* colocar todas como al principio;
* soltar el botón, y los mandos vuelven.

Después, en una placa de mandos, que un clic y la rueda no ordenan nada en la
edición y fuera de ella sí. Y en una placa suelta girada, que su etiqueta
queda derecha, del mismo tamaño y centrada bajo la pieza.

## 35. Colocar las placas: la escala, el lienzo y el zoom

La fase 2 de [`doc/analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md).

1. **La escala de cada placa**, sobre su tamaño real (`Ajuste::escala`), y
   sobre su centro, como el giro.
   * **En la edición:** la rueda sola la cambia un paso de `escalas()` —25 %
     a 400 %—, y Mayús+rueda sigue girando. El botón derecho de la placa
     tiene «Mas grande», «Mas pequena» y «Tamano real», con la de ahora en el
     texto.
   * **Desde el código:** `escala_placa` y `escala_pasos`.
   * **Las etiquetas** se quedan del mismo tamaño: se les quita la escala de
     la persona, que la placa lleva en su raíz (`data(2)`), igual que se les
     quita el giro.
   * **Las líneas** no son de ninguna placa, y no engordan.
2. **El lienzo**: automático —las placas justas, lo de siempre— o fijo, en
   mm de la escena (`pon_lienzo`, `lienzo_automatico`, `lienzo`).
   * **Cómo se pide:** «Lienzo...», que se enciende en la edición, abre su
     diálogo (`dialogo_lienzo`). En él, «A la medida de las placas» o un
     ancho y un alto, y un botón que los pone a la medida de las placas más
     10 mm por lado.
   * **Dónde queda:** uno nuevo se centra en las placas; uno que ya era fijo
     conserva su esquina.
   * **Cómo se ve:** una hoja blanca sobre gris. La escena es el lienzo y lo
     que se salga de él, y `imagen()` la pinta.
3. **El zoom**: Ctrl+rueda, un 25 % por muesca, en la edición y fuera de
   ella. Va antes que los mandos: sobre un potenciómetro, aleja la vista y no
   lo mueve.
   * **Al hacer zoom:** la vista deja de estar ajustada (`ajustada()`), salen
     las barras y deja de reencajarse al cambiar de tamaño. Mira de dejar
     bajo el ratón lo que había, hasta donde lo permite la escena.
   * **«Ajustar»** (`ajustar`), que solo se enciende entonces, vuelve a
     enseñar todo el lienzo.

**Cómo se ha comprobado**: `prueba_ilustracion` 210 → **229** (I16):

* los botones apagados y encendidos;
* la rueda sobre una placa, al 125 % y al 75 % sobre su centro, y el menú
  con el tamaño real;
* el diálogo del lienzo: uno de 400 x 250 mm centrado en las placas, que es
  la escena y una hoja blanca, vuelta a lo que había y otra vez automático;
* Ctrl+rueda, que acerca un 25 % sin escalar ninguna placa, y «Ajustar»;
* Ctrl+rueda sobre un potenciómetro, que no lo mueve;
* una placa al doble con su etiqueta del mismo tamaño, y nunca más de 4
  veces.

## 36. Colocar las placas: lo colocado se recuerda

La fase 3 de [`doc/analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md):
lo colocado se guarda en la configuración de la ventana y vuelve la próxima
vez que se abre el mismo sistema, sin tocar `mcu-sim` ni el protocolo.

1. **Qué se guarda.** `VistaPlaca::disposicion()` da lo colocado en JSON, en
   mm de la escena: de cada placa con algo cambiado, su esquina, su giro y su
   escala —cada cosa solo si no es la de siempre—, y el lienzo si es fijo.
   `pon_disposicion()` lo aplica e ignora lo que no vale: un giro que no es
   de un cuarto, una placa que no está o un lienzo sin tamaño. Una escala
   fuera de rango la lleva a su límite.
2. **De quién es.** La clave es el sistema con sus placas, o `placa nombre`
   (`VistaIlustracion::clave_disposicion`). Otro sistema, o el mismo con
   otras placas, no recibe lo que no es suyo.
3. **Cuándo se guarda.** Al soltar «Edición», si algo cambió desde que se
   pulsó (`guarda_disposicion`); si no, nada. También al cerrar la ventana
   en plena edición, o cuando llega otra placa. `VentanaPrincipal` lo pone en
   `Configuracion::disposiciones` —`ilustracion.disposiciones` en el JSON,
   con lo demás del fichero intacto— y lo escribe; la barra de estado dice
   dónde.
4. **Cuándo se pone.** Nada más crear la ilustración, antes de que llegue
   ningún dibujo. Como los ajustes se aplican en cada `coloca()`, valen para
   el dibujo generado y para el de verdad cuando llegue. Una placa sin sitio
   guardado se coloca sola, a la derecha de las que lo tienen.
5. **«Restablecer»** (`restablecer`), en la edición, lo deja todo como al
   principio —las placas, el lienzo y la vista—. Al salir se guarda vacío,
   que es olvidarlo.

**Cómo se ha comprobado**: `prueba_ilustracion` 229 → **241** (I17):

* la clave de un sistema y la de una placa suelta;
* entrar y salir sin tocar nada no guarda nada;
* con algo cambiado, se guarda una vez y con lo que debe;
* puesto en otra ilustración, todo donde estaba;
* lo que no vale;
* una placa nueva, con otra clave y colocada sola;
* «Restablecer», que guarda vacío;
* la configuración de ida y vuelta, sin perder sus comentarios ni lo demás;
* y la ventana entera, con un modelo falso: colocar, cerrar en plena
  edición, abrir otra ventana con la misma configuración y encontrar la
  placa donde se dejó.

## 37. Los hilos de colores, y las líneas en tramos rectos

Pedido por el uso: con varios hilos entre placas —el servo, el encoder y la
pantalla de `placas/nucleo_f446re_servo.xml`— todos grises y en curva no hay
quien los siga. Dos cosas, las dos en `VistaPlaca`
([`doc/analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md)):

1. **Cada hilo de su color** (`color_de_hilo`), como los cables de una placa
   de prototipos:
   * negro si alguno de sus extremos es una masa —lo que va detrás del
     último punto: `GND`, `VSS`, `MASA`, `AGND`—;
   * rojo si es una alimentación: `VCC`, `VDD`, `+...`, `5V`, `3V3`, `U5V`,
     `E5V`, `VIN` o `IOREF`;
   * los demás, uno de una paleta de diez colores sin rojo ni negro, por su
     orden en el sistema.

   El hilo es ahora una línea continua, algo más gruesa, no de trazos. Los
   acoples siguen como estaban.
2. **El enrutado** de cualquier línea, en tramos horizontales y verticales
   con las esquinas redondeadas (`Ruta`). Una ruta es el eje del primer
   tramo —el que sale de `a`— y la coordenada en mm a la que llega cada
   tramo, alternando x e y. Los dos últimos tramos llegan solos a `b`, y cada
   extremo engancha por el lado que mira a su codo. Por eso, al mover una
   placa, los codos se quedan donde estaban y solo se rehacen los tramos de
   los extremos, siempre en ángulo recto.

   En la edición, y solo con las líneas que se ven:
   * un doble clic en una curva la pasa a tramos rectos (`enruta`), con un
     codo a mitad de camino, saliendo por donde salía;
   * un doble clic en un tramo le pone un codo ahí (`anade_codo`): parte el
     tramo en dos, con uno de largo cero en medio, que se separa arrastrando
     una de las mitades;
   * arrastrar un tramo lo mueve: uno horizontal en vertical y uno vertical
     en horizontal (`mueve_tramo`). Al soltarlo se queda en milímetros
     enteros. El primero y el último, pegados a sus extremos, no se mueven;
   * el botón derecho en una línea (`linea:<clave>`) tiene «En tramos
     rectos» o, si ya lo está, «Un codo aqui», «Solo un codo, a mitad de
     camino» y «Otra vez en curva»;
   * el cursor lo dice: flechas sobre un tramo que se mueve, una cruz sobre
     el resto de la línea.

   Las líneas van por encima de las placas, y en la edición se tocan antes
   que ellas.
3. **Se guarda con lo demás**: `disposicion()` lleva `lineas`, con la clave
   de cada línea —`hilo S/P1.PWM N/CN9.6`, `acople N/CN5 S/J5`—, su `eje`
   (`h` o `v`) y sus `codos`. `pon_disposicion()` ignora una línea que no
   está, un eje que no es `h` ni `v` o un codo que no es un número.
   «Restablecer» las deja todas en curva.

**Cómo se ha comprobado**: `prueba_ilustracion` 241 → **255** (I18):

* los colores de los hilos;
* una línea que pasa a tramos rectos con un doble clic, por los lados
  buenos y con las esquinas redondeadas;
* un tramo arrastrado a otra x en milímetros enteros, sin mover ninguna
  placa;
* un codo más y el escalón que sale al separarlo;
* una placa movida, con los codos en su sitio y el final siguiéndola;
* la disposición de ida y vuelta, y lo que no vale;
* el menú, volver a la curva y «Restablecer».

La prueba del hilo de I11 dice ahora que es una línea continua de su color.

## 38. Colocar las placas: la disposición, en el XML

La fase 4 de [`doc/analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md):
lo colocado puede ir también al XML del sistema, y entonces viaja con él
—a otra máquina, a otra persona, al repositorio—, no solo a la configuración
de esta ventana. `mcu-sim` lo lee, lo comprueba y lo manda en `T_PLACA`
(su `doc/parts.md` §2.6), **añadido a la versión 2 del protocolo sin
subirla**: un `mcu-sim` anterior no lo manda y una ventana anterior no lo lee.

1. **Lo que llega** (`junta_placa`, `placa.h`): en cada `<placa id>`, `x`,
   `y` —juntos, la esquina del dibujo en mm— y `escala`, además del `giro`
   que ya llegaba; en la raíz, el `lienzo` (`x y ancho alto`) y, en una placa
   suelta, su `escala` y su `giro`; y las `<ruta linea eje codos>`, que son
   las líneas en tramos rectos del §37 con la misma clave.
2. **Es lo de partida.** `VistaIlustracion::disposicion_xml()` lo convierte
   en una disposición como las del §36 —el giro no, que el dibujo ya llega
   girado— y se pone nada más crear la ilustración. **La configuración manda
   sobre el XML**: si hay algo guardado para ese sistema, se pone encima. Y
   «Restablecer» vuelve a lo del XML, no a la fila automática. Al salir de la
   edición con todo como dice el XML, no hay nada que recordar: se guarda
   vacío, que es olvidarlo.
3. **«Copiar como XML»** (`copiar_xml`), en la edición: lo colocado, como
   texto para pegar a mano en el fichero —el `<sistema lienzo>`, cada
   `<placa id fichero x y [giro] [escala]/>` y las `<ruta>`—, con un
   comentario que dice dónde va. `para_xml()` lo prepara: x e y a la décima
   de mm; el giro, el del XML más el que se le ha dado en la ventana; y el
   giro y la escala solo si cambian respecto a lo que el XML ya decía.
4. **«Guardar en el XML»** (`guardar_xml`), en la edición, **solo si la
   ventana lanzó `mcu-sim`**: entonces sabe qué fichero es —el `placa=` de
   T_HOLA, relativo a la carpeta del programa— y que es de esta máquina. Con
   un `mcu-sim` lanzado a mano no se sabe, y el botón queda apagado. Pide
   confirmación, y si la ruta pasa por `build/` avisa de que parece la copia
   de `make datos` y de que el original está en `src/`.
5. **Se escribe como texto** (`disposicion_xml.h`, `escribe_disposicion`),
   sin rehacer el XML: se buscan la raíz, cada `<placa id>` y cada `<ruta>`
   —saltando comentarios, instrucciones y CDATA—, se cambian, se ponen o se
   quitan solo esos atributos, las `<ruta>` de antes se quitan y las nuevas
   van al final del sistema con la sangría de las placas. Comentarios,
   espacios, el orden de los atributos, las placas escritas dentro y los
   CRLF quedan como estaban. Un XML que no se entiende —una raíz que no es
   lo que se espera, una placa que no está, etiquetas sin cerrar— no se toca,
   y se dice por qué. Se escribe con `QSaveFile`: o entero o nada.
6. **Después de escribirlo**, lo de la configuración para ese sistema se
   borra —ya está en el XML, y encima lo taparía—, y lo que se toque en esa
   sesión ya no se guarda en la configuración. La próxima vez que se lance,
   sale del XML.

**Cómo se ha comprobado**: `prueba_ilustracion` 255 → **273** (I19):

* T_PLACA con el sitio y la escala de cada placa, el lienzo y las rutas;
* eso es la disposición de partida, ni más ni menos;
* los dos botones, apagados fuera de la edición, y «Guardar» apagado sin
  saber dónde está el XML;
* «Restablecer» vuelve a lo del XML, y al salir no hay nada que recordar;
* lo colocado, para el XML: el giro sumado, y el giro y la escala solo si
  cambian;
* el texto de «Copiar como XML»;
* escribirlo en un fichero con comentarios, una placa escrita dentro y
  CRLF, que siguen igual;
* lo que no se deja: una placa donde se espera un sistema, un sistema sin
  una de las placas y un XML roto;
* una placa suelta, en su raíz;
* y la ventana: sin haber lanzado ella `mcu-sim` no sabe dónde está el XML;
  y después de escribirlo, el fichero lleva el sitio y la configuración lo
  olvida.

Y de punta a punta, con la ventana de verdad: las placas de
`placas/nucleo_f446re_servo.xml` colocadas a mano y escritas con «Guardar en
el XML»; `mcu-sim --valida` lo lee sin avisos, y la ventana, lanzada otra
vez, las pone donde estaban. Así está ese fichero en `mcu-sim`.

## 39. Las conexiones, a la vista

Pedido por el uso: las líneas entre placas no se encontraban —el botón de
cada placa era solo un icono gris, a trazos, que parecía apagado—, y sin
verlas no se pueden editar (§37). Tres cambios, solo en la ventana:

1. **El botón de cada placa dice «Conexiones»** al lado del icono y tiene
   aspecto de botón, no de icono suelto. Hace lo mismo que antes (§33).
2. **«Todas las conexiones»**, arriba, junto a «Edición», en un sistema: las
   enseña o las esconde todas a la vez. Sigue a los de cada placa: está
   pulsado si lo están todos los que se pueden pulsar, y apagado si ninguna
   placa está unida a otra.
3. **En la edición se ven**: al pulsar «Edición» sin ninguna línea a la
   vista, se enseñan todas, que es como se editan; al soltarlo se vuelven a
   esconder, salvo que se haya tocado alguno de esos botones mientras tanto,
   y entonces se quedan como estén. Si ya se veía alguna, la edición no
   cambia nada. La ayuda de la edición lo dice.

**Cómo se ha comprobado**: `prueba_ilustracion` 273 → **284** (I20): el
texto y el aspecto del botón; «Todas las conexiones» y cómo sigue a los de
cada placa; entrar y salir de la edición sin ninguna a la vista, tocándolas
en medio, y con alguna ya a la vista; la ayuda; y una placa suelta, sin
botón de todas. La prueba del menú de I18 esconde otra vez el hilo antes de
abrirlo: con la fila más ancha cae en otro sitio.

## 40. Un solo «Abrir dibujo...», con un desplegable

Pedido por el uso: en un sistema, cada fila de placa llevaba su botón «Abrir
dibujo...», y con varias placas eran otros tantos botones iguales ocupando
sitio. Ahora:

1. **Un solo «Abrir dibujo...»**, arriba a la derecha, en la barra de la
   ilustración (`abrir`). En un sistema lleva **a su izquierda un
   desplegable** (`dibujo_de`) con las placas —`N · nucleo-f446re`—, la
   primera de entrada; el botón pide el dibujo de la elegida
   (`pide_dibujo`, como antes). En una placa suelta no hay desplegable.
2. **Las filas de las placas** se quedan con «Conexiones», el nombre y lo
   encontrado en su dibujo.
3. **La ayuda de la edición** baja a su propia línea, a todo lo ancho,
   debajo de la barra: con tantos botones no cabía.

El menú «Abrir dibujo de la placa…» (Ctrl+D) sigue igual, con su lista de
placas.

**Cómo se ha comprobado**: `prueba_ilustracion` 284 → **289** (I21): un solo
botón y ninguno en las filas; el desplegable a su izquierda con las placas;
elegir otra, y una que no está; el botón pide la elegida; y una placa
suelta, sin desplegable. Las pruebas que buscaban `abrir:<placa>` buscan
ahora `abrir`.

## 41. Lo que no interesa ver: `visible="no"`

Pedido por el uso: la bandeja «sin dibujar» (§25) enseña las piezas que el
dibujo no trae y dejan ver algo, y a veces son piezas que no interesan —la
`Fuente` `REG_3V3` y la `Gnd` `MASA` del FT232RL—. `mcu-sim` acepta ahora
**`visible="no"` en un `<componente>`** y lo manda en `T_PLACA` con la pieza
(su `doc/parts.md` §2.6 y §3.1); la simulación no lo mira. En la ventana:

1. `PiezaGui::visible`, leído de `T_PLACA`.
2. **No va a la bandeja** (`para_bandeja`) **ni al dibujo generado** de una
   placa sin SVG (`dibujo_generado`).
3. **El informe la cuenta aparte**: `DibujoPlaca::enlaza` la pone en
   `InformeDibujo::ocultas` en vez de en `sin_elemento`, y la fila de la
   placa dice «4 de 4 piezas en el dibujo; ocultas: REG_3V3, MASA».
4. **Lo que el SVG dibuje se queda**: si el dibujo trae un elemento para esa
   pieza, se enlaza como siempre. El dibujo es de quien lo hace.
5. **El panel no cambia**: sigue enseñándolas todas, con sus alarmas.

Sin el atributo, todo es como antes: la bandeja sigue ahí para lo que no se
ha dicho.

**Cómo se ha comprobado**: `prueba_ilustracion` 289 → **294** (I22): T_PLACA
leído; el generado sin la pieza; con el dibujo de prueba, sin bandeja y con
la pieza contada como oculta; el detalle; y sin el atributo, la bandeja de
siempre. Y de punta a punta, con `mcu-sim`: el sistema de la barra con un
FT232RL con `REG_3V3` y `MASA` ocultas queda sin bandeja.

## 42. El firmware de cada MCU, o ninguno

Pedido por el uso: un sistema que dice su firmware en el XML no se podía
lanzar sin él desde la ventana, y con varios chips el firmware no se podía
cambiar en absoluto —el posicional, con dos o más, lo rechaza `mcu-sim`—.
`mcu-sim` tiene ahora `--firmware ID=FICHERO`, `--sin-firmware[=ID]` y
`placa --mcus`, que lista los chips en XML (su `doc/parts.md` §2.0). En la
ventana:

1. **`Lanzador::mcus_de`** ejecuta `mcu-sim placa --mcus` —con el `--mcu`
   elegido— y `lee_mcus` lo lee (`McuCli`: id, tipo y el firmware del XML).
   Un `mcu-sim` anterior no sabe, y entonces todo es como antes.
2. **El diálogo** se los pide al abrirse, al acabar de escribir otra placa y
   al cambiar el directorio:
   * con **un chip**, la fila del firmware dice de cuál es —«firmware de
     N/u0 (STM32F446RE)»—, enseña de muestra el del XML —o que no dice
     ninguno— y lleva al lado la casilla **«sin firmware»**, que apaga el
     fichero. Sigue siendo el posicional `firmware`, y la casilla es
     `sin-firmware`;
   * con **dos o más**, en vez de esa fila, **una por chip** con lo mismo, en
     `firmware:<id>` y `sin-firmware:<id>`.

   `--firmware` y `--sin-firmware` no salen como opciones sueltas: las
   escriben esas filas. Lo de los chips que ahora no están se sigue
   recordando en la configuración, para cuando se vuelva a su placa.
3. **La línea de órdenes** (`linea_de_ordenes`, con los chips): con uno, el
   posicional, o `--sin-firmware` en su lugar; con varios,
   `--sin-firmware=ID` o `--firmware=ID=FICHERO` por chip, y el posicional
   no. Un campo vacío no escribe nada: el del XML.
4. **Al lanzar**, la ventana pregunta otra vez por los chips: la línea se
   hace con los de la placa de ahora, también sin pasar por el diálogo.

**Cómo se ha comprobado**: `prueba_argumentos` 38 → **51** (G6): leer
`--mcus`, y uno anterior; la línea con uno y con dos chips, sin firmware y
con el de un chip que ya no está; y el diálogo con uno, con dos y de vuelta a
uno, con lo que se recuerda. Y `prueba_lanzamiento` 17 → **23** (L7), con el
`mcu-sim` de verdad: los chips del sistema del servo y de `dos_mcu.xml`, una
placa que no está, el diálogo que se los pide al abrirse y al cambiar de
placa, y lanzar el sistema del servo sin su firmware: `mcu-sim` dice «sin
firmware».

## 43. El brillo de un LED, en escala logarítmica

Pedido por el uso: las barras de LEDs azules con el común a 3,3 V
(`barra8_anodo_comun_azul.xml`, `barra8_catodo_comun_azul.xml`) parecían
apagadas. No es el modelo —con `vf` = 3,0 y 2 kΩ pasan 0,15 mA, como en la
barra de verdad—, es la curva del halo: 0,3 + 0,7·√(I/Imax) hasta los 25 mA de
un pin deja 0,15 mA en 0,35, casi lo mínimo de algo encendido. Pero el ojo ve
el brillo en escala logarítmica, y un LED de hoy con 1 mA ya se ve bien.

1. **`VistaPlaca::opacidad_brillo(I, Imax)`**: 0,3 hasta Imax/2500, 1 desde
   Imax/12,5, y entre medias con el logaritmo de la corriente. Con los 25 mA
   de escala de la `corriente` de un `Led`, de **0,01 a 2 mA**.
2. **Lo que cambia**: la barra azul a 3,3 V (0,15 mA) pasa de 0,35 a **0,66**;
   con el común a 5 V (1 mA), de 0,44 a **0,91**; un LED de la Discovery
   (unos 2 mA), de 0,49 a **0,99**. Cada vez que la corriente se multiplica
   por diez, el mismo escalón.
3. **Lo que no cambia**: el modelo eléctrico, el panel —que dice la corriente
   con su número— y un LED apagado, sin halo.

**Cómo se ha comprobado**: `prueba_ilustracion` 294 → **298** (I23): los
extremos, la barra azul y el común a 5 V, el mismo escalón por década, y que
siempre sube; la prueba del halo de I5 espera ahora 0,91 con 1 mA. Y la barra
azul del sistema de los morpho, capturada antes y después: el LED encendido
se distingue de sus vecinos.

## 44. Un hilo que llega a un pin derecho, a su centro

Pedido por el uso: en los conectores de la Nucleo los pines salen hacia
arriba, y un cable enchufado se ve llegar al centro del pin, no a su borde
(§28). En los de los módulos —KY-040, pantalla, servo, FT232RL— los pines son
**acodados**, salen de lado por el borde de la placa, y ahí el borde sí es lo
que toca.

1. **`mcu-sim` lo dice**: `acodado="si"` en un `Conector` (su
   `doc/parts.md` §4.1), en el `<conector>` de `T_PLACA`; por omisión, derecho.
   `ConectorGui::acodado`.
2. **El extremo de un hilo** en un pin dibujado de un conector **derecho** va
   al **centro** del pin, y lleva **un círculo hueco** del color del hilo,
   algo mayor que el pin, que se sigue viendo debajo (`al_centro` y
   `caja_linea` en `traza_lineas`). **El círculo mide siempre 2,4 mm**: abarca
   un pin de 1,6 mm y cabe en el paso de 2,54. Al principio salía de la caja
   del pin, y donde el dibujo hace del pin un grupo con su patilla —los del
   FT232RL, 6 mm— daba círculos enormes. En uno **acodado**, al principio,
   como hasta ahora: al borde que mira a la otra placa, sin nada encima; hoy,
   a su codo, con el mismo círculo (§46).
3. **Las rutas en tramos rectos** (§37) usan lo mismo: el último tramo llega
   al centro del pin derecho.
4. Lo que no es un pin dibujado —un conector entero en un acople, un pin de
   chip— sigue igual, con su punto.

**Cómo se ha comprobado**: `prueba_ilustracion` 302 → **303** → **304** (I11,
que cambia; y el pin grande, con su patilla, con su círculo de 2,4 mm): el hilo de prueba, entre dos conectores derechos, llega al centro de
cada pin con su círculo; con el dibujo de la Nucleo sin el pin, sale del
conector con su punto y llega al pin del shield con su círculo; el mismo
sistema con J5 acodado llega a su borde, sin círculo; y el hilo de la pila
llega al centro del pin de J9. Y con `mcu-sim`: el sistema de la barra, con
todos los hilos en los morpho, y el del servo, con los módulos acodados.

## 45. `--edit`: la ilustración, para mirarla o para editarla

Pedido por el uso: quien solo usa la ventana para ver su placa no necesita
—y puede estropear sin querer— lo de colocar placas, enrutar líneas o abrir
otros dibujos. Ahora es una opción de la línea de órdenes:

```
mcu-sim-gui --edit
```

1. **Con `--edit`**, todo como hasta ahora (§34 a §40).
2. **Sin él**, la ilustración **solo se mira** (`VistaIlustracion::pon_editable`):
   * no están «Edición» ni lo que va con ella —«Lienzo...», «Restablecer»,
     «Copiar como XML», «Guardar en el XML»—, ni «Abrir dibujo...» con su
     desplegable, y la edición no se deja pedir de ninguna otra manera
     (`pon_edicion` no entra). Sin edición, el ratón no mueve, no gira ni
     escala placas, y las líneas no se enrutan;
   * en la ventana principal, «Vista ▸ Abrir dibujo de la placa…» (Ctrl+D)
     tampoco está (`VentanaPrincipal::pon_editable`);
   * quedan **las conexiones** —el botón de cada placa y «Todas las
     conexiones»— y **la vista**: «Ajustar» y Ctrl+rueda, que acercan o alejan
     sin cambiar nada;
   * lo que ya estaba colocado —en la configuración o en el XML— se ve igual.
3. **Por omisión, en el código, sí se puede editar**: así construyen la
   ventana las pruebas; es `main.cpp` quien la pone sin edición cuando falta
   `--edit`.

**Cómo se ha comprobado**: `prueba_ilustracion` 303 → **309** (I24): por
omisión, todo a la vista; sin poder editar, sale de la edición y no quedan
más que las conexiones y «Ajustar»; la edición no se deja pedir; las
conexiones siguen funcionando; con `--edit` otra vez, todo; y la ventana
entera sin `--edit`, sin el menú de abrir otro dibujo.

## 46. Un hilo que llega a un pin acodado, a su codo

Pedido por el uso: en el FT232RL, el hilo de TX llegaba al borde de la
patilla, por fuera de la placa, sin círculo, y se veía distinto de los de la
Nucleo. Un pin acodado sale de lado por el borde de la placa y **se dobla
hacia arriba donde entra en ella**, en su pad: ahí se suelda o se enchufa el
cable, y ahí debe acabar la línea.

1. **El codo** (`punto_pin` en `traza_lineas`): la caja del pin dibujado es
   larga —la patilla con su pad, `P1.TX` del FT232RL, 5,2 mm por 1—. Su
   extremo de fuera es el que queda **más cerca del borde de la placa** por su
   lado; el codo, el otro extremo, **a media anchura del pin hacia dentro**:
   el centro del pad. Vale de pie o tumbada —la pantalla saca los pines por
   abajo; el FT232RL, por la izquierda— y con la placa girada, que se mira ya
   en la escena.
2. **Un pin acodado sin patilla dibujada** —una caja casi cuadrada, menos de
   1,5 veces más larga que ancha— se acoda en su centro.
3. **El círculo**, el de un pin derecho (§44): hueco, de 2,4 mm, del color
   del hilo. Así todo hilo que llega a un pin dibujado acaba igual, en un
   círculo donde se enchufa.
4. **Las rutas en tramos rectos** (§37) llegan también al codo.

**Cómo se ha comprobado**: `prueba_ilustracion` 310 → **311** (I11): el hilo
a un J5 acodado con pines cuadrados llega a su centro, con su círculo; y con
el pin grande —patilla y pad— en un J5 acodado, a 6,7 mm del borde, en el
centro del pad, con su círculo de 2,4 mm. Y con `mcu-sim`: el sistema de la
barra, con el FT232RL —TX, RX y GND, cada uno en su pad—, y el del servo, con
el KY-040, el servo y la pantalla, que saca los pines por abajo.

## 47. Un chip que no es de ST: el MSP432P401R

Llega con la rama `msp432` de `mcu-sim`, que hace las fases T0 y T1 de su
`doc/analisis_msp432.md`: el mismo núcleo Cortex-M4F, integrado por Texas
Instruments. Lo que importaba aquí era una pregunta, **¿da esta ventana por
hecho que los pines se llaman `PA5`?**, y la respuesta es que no:

1. **Los nombres son cadenas.** Los nodos, las patillas de `T_PLACA` y los
   enlaces de un dibujo llegan como texto, y la ventana no los analiza. `P1.0`,
   `P10.3` o `PJ.4` -con un punto que NO es el del prefijo del MCU- valen lo
   mismo que `PD12`.
2. **`caja_de` busca primero el nombre entero** y solo después va quitando
   segmentos por el final (`F/P1.TX` → `P1`): un `P1.0` dibujado se encuentra
   tal cual.
3. **El tipo del chip es texto**: `u0 (MSP432P401R)` en `mcus`, y el diálogo de
   lanzamiento lo saca de `--argumentos`, donde `mcu-sim` ya lo lista.

No hace falta cambiar código. Lo que se añade es la prueba.

**Cómo se ha comprobado**: `prueba_cruzada` 44 → **51** (G7), contra el
`mcu-sim` de esa rama: la LaunchPad MSP-EXP432P401R con su firmware de
verificación cargado como ELF -el `.out` de Code Composer Studio-; nueve
piezas casadas y sin avisos; sus patillas llegan como `P1.0`, `P2.1`, `PJ.3`
y `RSTN`; y el LED1 parpadea en las muestras, 54 flancos en 60 ms.

**Lo que queda**: el dibujo de la LaunchPad (`placas/msp_exp432p401r.svg` en
`mcu-sim`). Hasta que lo haya, la ventana la enseña con el dibujo generado.

## 48. Otro ST, otra familia: el STM32F303VC

La rama `stm32f303` de `mcu-sim` (fases S0-S2 de su
`doc/analisis_stm32f303.md`) trae un chip de ST que no es un F4 -su RCC, su
Flash y la mitad de sus periféricos son otros- y una placa nueva, la
STM32F3DISCOVERY, con su dibujo. Para esta ventana la pregunta era la de §47
al revés: ¿hay algo que dé por hecho que un chip de ST es un F4? Y la
respuesta vuelve a ser que no: el chip llega como texto (`u0 (STM32F303VC)`),
las piezas son las de siempre (`Led`, `Button`, `Crystal`, `ExtClock`,
`Jumper`, `Conector`) y el dibujo se enlaza por los id de sus piezas y de sus
pines (`EXP1.1` ... `EXP2.50`).

No hace falta cambiar código. Lo que se añade es la prueba.

**Cómo se ha comprobado**: `prueba_cruzada` 53 → **61** (G8), contra el
`mcu-sim` de esa rama: la Discovery con `GPIO_IOToggle` de STM32CubeF3 sin
modificar; diecinueve piezas casadas y sin avisos, con sus patillas (LD3 en
`PE9`, B1 en `PA0`, el MCO del ST-LINK en `PF0`); su dibujo,
`stm32f3discovery.svg`, con cada pin de las dos tiras; y la rosa, en las
muestras de los ocho LED: se enciende de LD6 (`PE15`) a LD4 (`PE8`), uno cada
101 ms -el `HAL_Delay(100)` de ST, con su tick de más-.

**Lo que queda**: los sensores de la placa (el giróscopo y el
acelerómetro-magnetómetro), que en `mcu-sim` son la fase S4 y en el dibujo ya
están, como decoración.

**Desde S3 del F303** la placa lleva el VCP (la USART1 en PC4/PC5, un
`PuenteSerie` como el de la Nucleo), y su dibujo lo enlaza en el ST-LINK: G8
cuenta **veinte** piezas. **Desde S4**, los sensores: la `Postura` (`MOV`,
con tres mandos `continuo` -alabeo, cabeceo y rumbo- que inclinan y giran la
placa), el giroscopo `U5` y la brujula `U3` de la revision que se monta -la E
por omision: I3G4250D y LSM303AGR- y los pull-up del I2C: **veinticinco**
piezas, y G8 comprueba sus tipos y los mandos de la postura (`prueba_cruzada`
61 → **62**). El rotulo del chip
de cada revision es una variante del dibujo (`U5@I3G4250D`). Sin código nuevo, como antes; y
`placas/dos_f3discovery.xml`, el sistema de dos Discovery de S3, se abre en la
ventana como cualquier otro sistema.

## 49. Un display en el dibujo, y dos motores tras un L298N

**El efecto `display`.** La fuente de laboratorio de `mcu-sim` tiene un display
que enseña la tensión y la corriente de media, como el de verdad, y en su
dibujo es un rectángulo negro. Un enlace con `efecto="display"` y varios
observables en `observable=`, separados por espacios, hace que la ventana
escriba sus valores DENTRO del elemento:
* uno por fila;
* cuatro cifras rojas pegadas a la derecha, con los decimales que da la escala
  de cada observable;
* los mA de más de 1000, en A (`7.475 V`, `0.367 A`).

Solo lo pone la tabla de enlaces. Un observable que la pieza no tiene se dice,
y sin ninguno que enseñar, el elemento se queda sin efecto.

**El sistema de dos motores.** `placas/nucleo_f446re_encoder_lcd_servo_2xmcc.xml`
de `mcu-sim` junta en un sistema:
* la Nucleo con el servo, el KY-040 de 24 PPR, la pantalla y el FTDI;
* un L298N con dos motorreductores con su encoder;
* su batería y la fuente de laboratorio.

La ventana no cambia: las piezas nuevas —`MotorCC`, `L298` y `Regulador`—
llegan en el catálogo como cualquier otra, con el ángulo del motor de 0 a 360
grados, que es el que sugiere pintar, y sus mandos `bloquear` y `carga`.

**Cómo se ha comprobado**:
* `prueba_ilustracion` I26: el display, con sus cifras y sus filas.
* `prueba_cruzada` G9, contra el `mcu-sim` de verdad:
  * nueve placas y cuarenta y seis piezas, sin avisos —eran cuarenta y cuatro
    hasta que la Nucleo llevó el pull-up de 4K7 de B1 y su resistencia en
    serie, R30 y R29, que no se ven pero son piezas—;
  * los dos motores comparten dibujo, y el L298N llega sin los puentes de ENA
    y ENB;
  * diez clics del mando, mandados antes de arrancar, los ponen a toda
    marcha, a unas 238 rpm;
  * la fuente, con su display.

## 50. La fresadora CNC en la ilustración

La rama `cnc` de `mcu-sim` simula una fresadora de sobremesa, la 3020, por
fases (`doc/analisis_cnc.md` allí). Su §9 decide cómo se ve: **en planta y
alzado**, con los carros moviéndose sobre el dibujo, y la pieza mecanizada
encima de la mesa. Lo que eso ha pedido aquí, fase a fase:

| Fase de la CNC | Qué ha pedido a la ventana | Prueba |
| :--- | :--- | :--- |
| F0 | El efecto **`desplaza`**, el `angulo` lineal: un enlace con `observable="x z"` y `vector="2.5 0  0 -2.5"` traslada el elemento, cada observable por su vector, en unidades del dibujo, y se suman. Así un elemento se mueve con dos ejes sin componer grupos anidados | I27 |
| F2 | **Las cotas**: un numérico en mm en un `display` lleva siempre su signo y una cifra más (`+123.46 mm`), como el display de un control numérico | I26 |
| F4 | **La imagen a trozos**: con `imagen_parcial=1` en `T_VERSION`, el modelo manda solo lo que cambió de la imagen de la pieza (`T_IMAGEN_RECT`), y la ventana lo pega en la última; un trozo que se sale, o sin la imagen entera antes, se ignora y se dice | I13 |
| F4 | **Una pantalla que se desplaza**: con `observable=` y `vector=`, como `desplaza`: la pieza mecanizada va con la mesa | I28 |
| F4 | **El orden del dibujo**: los elementos vivos se apilan en el orden del SVG, no en el de las piezas: el carro X, dibujado después de la pieza, la recorre por encima | I28 |

`desplaza` no mueve el elemento hasta tener los valores de todos sus
observables. Con él van su halo y su contorno de alarma, y los observables que
lo mueven no llevan etiqueta. Un vector que no casa, o un observable que la
pieza no tiene, se dice, y la pieza se queda sin efecto.

`T_IMAGEN_RECT` y `imagen_parcial` se añadieron sin subir la versión del
protocolo (`doc/protocolo.md` §3 y §4.1): una ventana que no lo dice recibe las
imágenes enteras, como antes.

**Cómo se ha comprobado**: `prueba_ilustracion`, con las pruebas de la tabla;
hoy, **351** comprobaciones.

## 51. La vista 3D

La fase F8 de la CNC: **la misma máquina, en tres dimensiones**, en otra
ventana (*Vista ▸ Vista 3D*, Ctrl+3). El plan de la CNC decía que en `mcu-sim`
no cambiaría nada, y no ha sido así. Los observables dicen dónde está cada
carro, pero no cómo es; y el color de la imagen de la pieza no se puede
deshacer en alturas. Así que:

* **La placa declara su forma** en un `<vista3d>` junto a su `<ilustracion>`,
  y llega en `T_PLACA`:
  * `<solido>`: una caja o un cilindro, con `en=`, `color=` y, si es de una
    pieza, los observables que lo mueven con su vector de tres números. Un
    cilindro puede girar sobre su eje con `gira=`, un observable en grados.
  * `<superficie>`: la imagen de alturas de una pieza.
* **La pieza manda sus alturas** en una segunda imagen, `alturas`: la altura en
  centésimas de mm en el rojo y el verde, y en el azul, por dónde pasó la
  fresa. Solo se pide con la ventana 3D abierta.

**Aquí** (`src/escena3d.*`, `src/vista3d.*`, `src/escena3d.qml`):

* **La escena**, sin Qt Quick: se lee de `T_PLACA` contra el catálogo
  —observables e imágenes por nombre— y dice lo que no casa. Se mueve con las
  muestras y descifra las alturas.
* **La ventana**, con Qt Quick 3D en un `QQuickWidget`:
  * cada sólido es una caja o un cilindro de Qt Quick 3D;
  * cada superficie, una malla de C++ (`QQuick3DGeometry`), un vértice por
    celda, con el color de la pieza en 2D, rehecha como mucho cada 100 ms;
  * la cámara orbita con el ratón (`OrbitCameraController`), y «Vista
    inicial» la devuelve a donde dice la placa.
* **Opcional al compilar**: `MCU_SIM_GUI_3D` (AUTO, ON u OFF). Sin ella, la
  ventana 3D dice que esa compilación no la lleva.

**Lo que costó**: una superficie sin alturas todavía, con su geometría vacía,
tumbaba Qt Quick 3D (un `stride` de 0). La geometría se le pone al llegar sus
primeras alturas.

**Cómo se ha comprobado**: `prueba_vista3d`, **12** comprobaciones:
* la escena leída de `T_PLACA` contra el catálogo, con sus avisos;
* cómo la mueven las muestras;
* el descifrado de las alturas;
* la escena dibujada —con `offscreen` no hay con qué, y se dice—, y la carga
  de `--comprueba-3d` (§52);
* con `MCU_SIM`, el bolsillo de 20 x 10 x 2 mm de la 3020 con la ventana
  entera: el hueco de la superficie 3D mide 1,98 mm y está donde toca.

## 52. La vista 3D en los paquetes, y los paquetes sin ella

**Los paquetes de la §17 llevan la vista 3D**, con los módulos de QML que
importa `escena3d.qml` —`QtQuick3D`, `QtQuick3D.Helpers` y los de `QtQuick`
que piden—:

| Plataforma | Cómo se meten | Dónde van |
| :--- | :--- | :--- |
| Linux | `linuxdeploy-plugin-qt` con `QML_SOURCES_PATHS=src` | `usr/qml` del AppImage |
| Windows | `windeployqt6 --qmldir src`; sus DLL, con el mismo bucle de `ldd`; y un `qt.conf` | `qml/`, junto al `.exe` |
| macOS | A mano, con `qmlimportscanner`; lo que `macdeployqt` no trae, copiado de Homebrew; sin los `rpath` de Homebrew; firmados uno a uno; y un `qt.conf` | `Contents/Resources/qml` |

En macOS, a mano porque, con el Qt de Homebrew partido en fórmulas,
`macdeployqt -qmldir` no encuentra ni `qmlimportscanner` ni los módulos.

**`mcu-sim-gui --comprueba-3d`** es la prueba de cada paquete:
* carga la escena con un cubo, sin enseñarla;
* dice si Qt Quick 3D y sus módulos de QML se han cargado, y de dónde;
* sale con 0 si se carga, 1 si no, y 3 si esa compilación no la lleva.

Cada script la ejecuta desde dentro del paquete —en Windows, con el `PATH` sin
MSYS2— y falla si las rutas de QML apuntan fuera. No la dibuja, porque eso
depende del OpenGL, Direct3D o Metal de cada máquina, no del paquete.

**En Wayland**, el AppImage necesitaba además el complemento de OpenGL de
Wayland (`wayland-graphics-integration-client`). Sin él no hay OpenGL, y el Qt
6.4 se cae al abrir la vista 3D, dentro de `rhiFlush`. Lo mete el complemento
de Qt de `linuxdeploy` con `EXTRA_QT_MODULES=waylandcompositor`.

**Con una etiqueta, dos paquetes por plataforma**:
* el de la vista 3D, con el nombre de siempre;
* otro sin ella, `-sin-3d`, compilado aparte con `-DMCU_SIM_GUI_3D=OFF`: pasa
  sus pruebas, `--comprueba-3d` confirma con un 3 que no la lleva, y se
  empaqueta con el mismo script.

`publica` exige los ocho. En un push normal solo se hace el de la vista 3D, y
lanzando el CI a mano (`workflow_dispatch`) se hacen los dos, para probarlos
sin etiquetar. En Linux, el de sin 3D pesa 35,6 MB y el otro, 44,4.

**Cómo se ha comprobado**, y lo que no:
* **Linux, aquí**: el AppImage carga la vista 3D desde dentro y la dibuja en
  X11 (xvfb) y en Wayland (weston); quitándole un módulo, falla y dice cuál.
  El de sin 3D se empaqueta y arranca.
* **⚠ SIN VERIFICAR**: los scripts de Windows y de macOS con la vista 3D, y
  los paquetes sin ella en esas dos plataformas, hasta su primer CI.

## 53. El contenido de las memorias no volátiles

Pedido por el uso: lo que guardaba una memoria no volátil —la Flash de un
MCU, la EEPROM del MSP432E4, una `I2cEeprom`, una `SdCard`, una `ExtNand`— se
perdía al acabar la simulación. `mcu-sim` tiene ahora el atributo
`contenido="fichero.hex"` en el `<mcu>` y el `<componente>` de la placa, en el
`<mcu ref>` y el nuevo `<memoria ref>` del sistema, y `--contenido ID=FICHERO`,
por ese orden de menos a más; y `placa --memorias`, que las lista en XML (su
`doc/parts.md` §2.7). La memoria se carga de ese fichero Intel HEX al
arrancar —antes del firmware— y se guarda en él al acabar. En la ventana:

1. **`Lanzador::memorias_de`** ejecuta `mcu-sim placa --memorias` —con el
   `--mcu` elegido— y `lee_memorias` lo lee (`MemoriaCli`: id, tipo, clase
   `mcu` o `pieza`, lo que es y el contenido del XML). Un `mcu-sim` anterior
   no sabe, y entonces no hay filas.
2. **El diálogo** se las pide cada vez que pide los MCUs (§42): al abrirse,
   al acabar de escribir otra placa y al cambiar el directorio. Debajo del
   firmware, **una fila por memoria** —«N/U5 (I2cEeprom): EEPROM de 64
   bytes»— con su fichero en `contenido:<id>`, de muestra el del XML —o que
   se pierde al acabar—, y un «…» que deja elegir un fichero que aún no
   existe. `--contenido` no sale como opción suelta. Lo de las memorias que
   ahora no están se sigue recordando.
3. **La línea de órdenes** lleva un `--contenido=ID=FICHERO` por cada fila
   escrita; una vacía no escribe nada, y vale el del XML. Al lanzar, la
   ventana pregunta otra vez por las memorias, como por los chips.
4. **Detener mcu-sim** ya no mata sin más: primero pide parar (`T_PARA`),
   que es el final ordenado en el que `mcu-sim` guarda sus memorias, y solo
   si en tres segundos no ha terminado —o no hay sesión— lo mata. En Windows,
   `terminate()` no llega a un proceso de consola, y la memoria se habría
   perdido siempre.

**Cómo se ha comprobado**: `prueba_argumentos` 51 → **60** (G7): leer
`--memorias`, y uno anterior; la línea con lo elegido, sin elección y con una
memoria que ya no está; y el diálogo sin memorias, con dos, en otra placa y
de vuelta, con lo que se recuerda. Y `prueba_lanzamiento` 23 → **29** (L8),
con el `mcu-sim` de verdad: las memorias del banco de piezas y de
`discovery_min.xml`, el diálogo con la fila de la Flash, y lanzar con
`--contenido`: *Detener mcu-sim* lo para con `T_PARA` y la Flash queda en su
fichero, en Intel HEX.

## 54. Conectores de distinto tamaño: `primer_pin`

*04-12-2026.* `mcu-sim` acopla dos conectores de distinto tamaño si el
pequeño cabe en el grande —un DIP14 en un zócalo de 20, un IDC20 en un
IDC40—, con `primer_pin` (su `doc/analisis_acople_compatible.md`), y
conoce una numeración más, `dip` (en U). En la ventana:

* `T_PLACA`: el `<acopla>` trae `primer_pin`, `grande` y `ocupados` —los
  pines del grande que toca el pequeño—, y el `<conector>`, `numeracion="dip"`
  (`AcopleGui`, `ConectorGui::dip`; `doc/protocolo.md`). Quien empareja los
  pines sigue siendo `mcu-sim`: la ventana no repite la cuenta;
* **la línea del acople** sale, en el grande, de la caja de los pines que
  toca y no de la del conector entero: se ve qué mitad se usa. Su ayuda dice
  «desde el pin 3 de N/CN5»;
* **el panel**: «enchufado a ⇄ S/J5, desde el pin 3 de N/CN5»;
* **el dibujo generado** de un conector `dip` (placas sin SVG), en U.

En `mcu-sim-build` (su `doc/analisis_build.md`, B15): `AcopleSis` lee y
escribe `primer_pin` en su sitio; Ctrl+K lo calcula de los dos pines
elegidos y no acopla si así se sale; las propiedades del acople lo enseñan
y lo cambian, con los pines del grande que toca; y la línea del lienzo
engancha también a esos pines. Para eso el build conoce la forma de cada
conector (`GeomCon`, `coloca_acople`), con la misma cuenta que `mcu-sim`, que
es quien decide al validar.

**Cómo se comprueba**: `prueba_ilustracion` (I11b: la lectura, la ayuda, la
línea desde los pines 3 a 6 y el dibujo generado en U), `prueba_ventana`
(G7b: el panel), `prueba_build` (el zócalo y el 74HC00: uno que se sale, el
`primer_pin` calculado, los pines que toca, deshacer, y la lectura y
escritura en su sitio).

## 55. Una placa vista desde abajo: `giro="180"`

*04-12-2026.* `mcu-sim` admite `<acopla giro="180">`: una de las dos placas
se ve desde abajo y la unión entre pines va girada 180 grados (su
`doc/analisis_placas_conectadas.md` §17); todos los acoples entre las mismas
dos placas, con el mismo giro, y lo comprueba al validar.

* **La ventana**: `AcopleGui::giro`, de `T_PLACA`; el panel dice «enchufado
  a ⇄ S/J5, girado 180°», y la ayuda de la línea del acople, lo mismo. El
  dibujo de la placa no cambia: lo que gira es la unión.
* **`mcu-sim-build`** (`doc/analisis_build.md`, B16): `AcopleSis::giro`,
  leído y escrito en su sitio; `GeomCon::gira`, y la cuenta de `primer_pin`
  con el pequeño girado; `giro_entre` y `giro_incoherente`. Un acople nuevo
  (Ctrl+K) toma el giro de los que ya hay entre las mismas placas, y una
  pila no entra entre dos que van giradas; la casilla «Girado 180°» de las
  propiedades del acople cambia **todos** los acoples entre esas dos placas
  y no deja si hay una pila entre ellas; y un fichero escrito a mano que no
  casa lo avisa en las propiedades del acople.

**Cómo se comprueba**: `prueba_ventana` (G7b: el panel, girado) y
`prueba_build` (la lectura y escritura, las placas del acople, el giro entre
ellas, la cuenta de un DIP14 girado en el zócalo de 20 y lo incoherente,
también con una pila).

## 56. El diálogo de lanzamiento, simplificado y avanzado

*17-12-2026.* El diálogo de lanzamiento (§7) tiene dos vistas. La
**simplificada**, con la que se abre siempre, enseña solo el ejecutable, el
directorio, la `placa`, la casilla `--gdb-dap` —la conexión de GDB más
rápida—, `--port`, `--serie` y «a mano». La **avanzada**, todo lo de antes:
el firmware de cada MCU, el contenido de las memorias y el resto de las
opciones. Un botón junto a «Lanzar» (`objectName` «vista») pasa de una a
otra, y su texto dice a cuál: «Avanzado» en la simplificada, «Simplificado» en
la avanzada.

* **Ocultar no es borrar**: las filas de la otra vista solo se esconden. Lo
  que tienen sigue en `configuracion()` —y por tanto se guarda— y en
  `linea()`, que es la que se ve abajo y la que se lanza.
* **Qué filas** lo dice `es_simple()` en `dialogo_lanzamiento.cpp`, por
  nombre; es la única lista de opciones escrita en el diálogo. Si `mcu-sim`
  no ofrece alguna, no sale, igual que en la avanzada.
* `DialogoLanzamiento::avanzado()` y `pon_avanzado()`; `construye()` vuelve
  a aplicar la vista al rehacer los campos —otra placa, otros MCUs—, así que
  no cambia de vista por eso. La vista no se guarda en la configuración.

**Cómo se comprueba**: `prueba_argumentos` (G4: sale simplificada, con esas
siete cosas y nada más; lo oculto cuenta igual en la línea y en la
configuración; el botón cambia de vista y de texto; rehacer el diálogo no
la cambia). `prueba_lanzamiento`, con capturas, guarda las dos:
`dialogo.png` y `dialogo_avanzado.png`.

## 57. El menú «Ayuda», y las versiones en «Avisos»

*18-12-2026.* Por su tamaño, en cinco fases, todas hechas el mismo día.

| Fase | Qué | Dónde |
| :--- | :--- | :--- |
| 1 | Las dos versiones en *Avisos* | `ventana_principal.cpp`, `ayuda.h` (`texto_versiones`) |
| 2 | El menú y la ventana de ayuda; *Guía rápida*, *Guía de referencia*, *Compilación* y *Acerca de* | `ventana_ayuda.h`, `doc/ayuda/`, `CMakeLists.txt` (recursos) |
| 3 | *mcu-sim guía* y *mcu-sim acerca de* | `ventana_principal.cpp`, `ayuda.h` (`html_opciones`), `Lanzador::salida_de` |
| 4 | *mcu-sim sistemas* y *mcu-sim placas* | `ayuda.h` (`resume_xml`, `html_resumen`), `catalogo()` de `carpetas_busqueda.h` |
| 5 | *mcu-sim piezas* | `ayuda.h` (`carpeta_piezas`, `tipos_de_piezas`) |

**Las versiones.** `mcu-sim` ya decía la suya en `T_HOLA` (`mcu_sim=`, §3 de
`protocolo.md`); no hacía falta nada nuevo en el protocolo. Al recibir el
saludo, la ventana pone **la primera línea** de *Avisos*: `[info] mcu-sim-gui
0.8.0-desarrollo · mcu-sim 0.9.0`, con `Qt::UserRole` = «versiones». Un
`mcu-sim` que no la dice sale como «versión desconocida». La de la ventana es
la de `QCoreApplication` (la pone `main`) o, si no la hay —las pruebas—, la
de la compilación (`MCU_SIM_GUI_VERSION` también en la biblioteca `sesion`).

**El menú.** *Ayuda* se **rehace cada vez que se abre** (`aboutToShow`): las
entradas de `mcu-sim` dependen de que exista el ejecutable configurado
(`ejecutable_mcu_sim()`, con `Lanzador::resuelve`), y eso cambia al aceptar el
diálogo. El orden es *Guía rápida* (F1), *Guía de referencia*,
*Compilación*; si se conoce `mcu-sim`, una raya y *mcu-sim guía*, *sistemas*,
*placas*, *piezas* y *acerca de*; y otra raya y *Acerca de*.

**La ventana de ayuda** (`VentanaAyuda`) es aparte y no bloquea; hay una por
entrada y se reutiliza (`ventana_ayuda(clave)`). Tiene dos formas:

* **Documento**: el texto a la derecha y, a la izquierda, un índice con sus
  títulos de nivel 1 a 3. Los enlaces a un ancla (`#anexo-a-la-línea-de-
  órdenes`) llevan al título que GitHub le daría ese ancla, porque el
  Markdown de Qt no pone anclas en los títulos. Un enlace a la web se abre en
  el navegador; uno a otro documento de la ayuda, en la misma ventana; uno a
  lo que no viaja con el programa (`../README.md`) lo dice abajo y deja la
  página como estaba.
* **Lista**: un filtro y la lista a la izquierda; a la derecha, lo del
  elegido y su SVG debajo (`VistaSvg`, a escala sin deformar). Lo de cada
  elemento se pide **al elegirlo**: con más de doscientas piezas, abrir la
  lista no ejecuta `mcu-sim` doscientas veces. El `--help` de cada pieza se
  guarda la primera vez.

**Los documentos van dentro del ejecutable**, en `qrc:/ayuda`
(`qt_add_resources` sobre `pantalla`): `doc/ayuda/guia_rapida.md` y
`doc/ayuda/compilacion.md`, nuevos; la guía de usuario como
`guia_de_usuario.md`, con las imágenes que usa (`img/`) y `notas_release.md`,
al que enlaza. El Markdown se lee **sin HTML** (`MarkdownNoHTML`): la guía
tiene un `*<retardo>*` en §8.2 que, como HTML, abría una etiqueta y **se
tragaba el resto del documento** (los anexos incluidos). Se ve con el Qt 6.4
de Ubuntu 24.04.

**Lo de mcu-sim, de mcu-sim.** Nada está escrito en la ventana:

| Entrada | De dónde sale |
| :--- | :--- |
| *mcu-sim guía* | `--argumentos`, como una tabla por grupo (`html_opciones`), y `--help` entero |
| *mcu-sim sistemas* / *placas* | `catalogo()` de las carpetas de búsqueda, con la `placas/` de `mcu-sim` (`carpetas_por_omision`) detrás si no está ya; cada fichero, resumido de su XML (`resume_xml`): el comentario de cabecera sin rayas ni sangría, el nombre, los MCUs, las piezas por tipo, los pines, las placas y los hilos de un sistema; y su dibujo, el de `ilustracion=` o el `.svg` del mismo nombre |
| *mcu-sim piezas* | `--exporta-piezas` a una carpeta temporal: un `TIPO.pieza.xml` por tipo que sabe construir. Si no sabe, los de su `biblioteca/piezas`. De cada una, `--help TIPO`, y su dibujo de `biblioteca/piezas`, que se busca junto al ejecutable, encima de él (`build/` → `src/`) o en el directorio de trabajo |
| *mcu-sim acerca de* | `--version`, en un cuadro con una descripción breve |

**Cómo se comprueba**: `prueba_ayuda`.

* **A1 a A3**, sin pantalla: las versiones, el resumen de una placa y de un
  sistema, y la tabla de opciones.
* **A4**: con el modelo falso, las versiones son la primera línea de los
  avisos y siguen siéndolo cuando llegan los de la placa.
* **A5 a A7**: el menú sin `mcu-sim`, los documentos (el índice, las anclas,
  las imágenes, los enlaces y el `<retardo>`) y *Acerca de*.
* **A8**, fuera de Windows: un `mcu-sim` falso, un guion de `sh`, con sus
  cinco entradas en su sitio y cada una con lo suyo.
* **A9**: con `MCU_SIM` y `MCU_SIM_SRC`, lo mismo contra el de verdad, con la
  `nucleo_f446re.xml`, el `barra8_en_nucleo.xml` y la pieza `Led`.

**Verificado** el 2026-12-18 en las dos plataformas:

* **Linux**: Qt 6.4 de Ubuntu 24.04, sin la vista 3D. `prueba_ayuda` da 40
  de 40 con el `mcu-sim` falso y 51 de 51 con uno de verdad: 72 placas, 28
  sistemas y 77 piezas, cada una con su dibujo. El `ctest` completo pasa.
* **Windows**: MSYS2 UCRT64, con GCC 16.2 y el Qt 6 de MSYS2. Compila sin
  avisos, y `ayuda` y `ventana` pasan contra el `mcu-sim` de verdad (`MCU_SIM`
  y `MCU_SIM_SRC`).
