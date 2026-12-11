# El protocolo entre `mcu-sim` y `mcu-sim-gui`

Versión **2** (la 1 se sigue hablando: §3). La definición ejecutable está en
`src/protocolo.h`; esto es lo que ese fichero no puede decir: el porqué, la máquina de estados y qué pasa
cuando algo va mal.

> **Las copias vendidas.** `mcu-sim` lleva su propia copia de `src/protocolo.h`
> y de `src/proto_io.h` —el código que escribe y lee el marco— en
> `src/common/`. Tienen que ser idénticas byte a byte, y `make gui-proto` lo
> exige en el CI de `mcu-sim`. Un protocolo cuyos dos extremos discrepan en un
> `uint16_t` no falla al compilar: falla en marcha y sin decir por qué. Y con
> el lector compartido, un error al leer el marco no puede estar en un extremo
> solo. Por eso un cambio aquí se sube primero a este repositorio y después a
> `mcu-sim`.

---

## 1. Las decisiones, y por qué

**Una sola conexión TCP.** Se consideró una segunda para los avisos y se
descartó: dos sockets son dos ordenaciones distintas, y entonces hay que decidir
qué pasa cuando el aviso «he aplicado la orden» llega antes que la instantánea
que la refleja. Con una sola conexión ese problema no existe, y el volumen no lo
pide: la placa del enunciado tiene del orden de cuarenta observables, que a
60 Hz y 8 bytes por muestra son **19 kB/s** [`analisis_gui.md` §6.3].

**`mcu-sim` es el CLIENTE; la GUI escucha.** Es al revés de lo que uno diría, y
tiene tres razones:

1. quien lanza el proceso es la GUI, así que **ya está escuchando** cuando el
   modelo arranca: no hay carrera de arranque ni espera con reintentos;
2. `--gui host:puerto` quiere decir *dónde está la ventana*, que es la
   información que el que arranca puede dar y el otro no;
3. y si el modelo escuchara, dos simulaciones a la vez se pelearían por el
   puerto — que es justo la incidencia de soporte que `analisis_gui.md` §18.2
   pone como principal argumento en contra de los dos procesos.

El modo contrario —el modelo escuchando, para que una GUI se enganche a una
simulación ya en marcha— es útil y está previsto en la **fase 9**, con un
argumento distinto (`--gui-escucha puerto`). No es la vía normal.

**Marco con longitud explícita.** La longitud está en la cabecera aunque el tipo
ya la determine en casi todos los mensajes. Esa redundancia es lo que permite
que un extremo **se salte** un mensaje que no conoce en vez de morirse, y es
toda la estrategia de versionado: añadir un tipo de mensaje **no** sube la
versión del protocolo.

**Little-endian, y dicho.** Los dos extremos son x86 o ARM en modo
little-endian. No hay conversión de orden de bytes y no se finge que la haya. Si
algún día hay un extremo big-endian esto hay que arreglarlo, y arreglarlo son
seis conversiones que hoy no están.

**Sin autenticación, y por eso el aviso.** Quien habla por este socket puede
leer el estado de la simulación y accionar sus mandos. Por omisión es
`localhost`, que es lo mismo que hacen los dos servidores de GDB del proyecto y
por el mismo motivo. Si `--gui` apunta a un host que no es de bucle local,
`mcu-sim` **lo dice por la salida de error** antes de conectarse. Se permite
—hace falta para una GUI en otra máquina— pero no en silencio.

---

## 2. El marco

```
+---------+---------+---------+-----------+------------+----------------+
| magia   | version | tipo    | longitud  | secuencia  | cuerpo         |
| uint32  | uint16  | uint16  | uint32    | uint32     | `longitud` B   |
+---------+---------+---------+-----------+------------+----------------+
   4         2         6          8            12           16 -> 16+n
```

* `magia` = `0x3147534D` (`MSG1` en little-endian). Un extremo que lee otra cosa
  **cierra la conexión**: no intenta resincronizar. Es el caso de «alguien
  apuntó su navegador al puerto», y seguir leyendo solo prolonga el malentendido.
* `version` es la que está **en uso en esta conexión**, no la máxima que se sabe.
  **Antes de negociarla es la 1**, en los dos sentidos: es la versión en la
  que viaja el saludo (`VERSION_SALUDO` en `proto_io.h`). Así un extremo nuevo
  puede ofrecer `protocolo_max=2` a uno viejo sin que el viejo rechace el
  mensaje que se lo ofrece por traer un 2 en la cabecera. Negociada en
  `T_VERSION`, los dos pasan a la elegida, y desde entonces un mensaje con otra
  es un error.
* `longitud` ≤ `CUERPO_MAX` (8 MiB). Más que eso se trata como corrupción y se
  cierra: sin ese techo, una longitud corrupta es una petición de memoria de dos
  gigas.
* `secuencia` es un contador propio de cada sentido, desde 0. No se usa para
  nada en marcha; sirve para que una traza diga si se perdió algo, que es la
  pregunta que uno se hace cuando dos capturas no cuadran.

**Tipos:** los del rango `0x0000-0x7FFF` van del modelo a la pantalla; los de
`0x8000-0xFFFF`, al revés. Recibir un tipo del propio rango es un error de
conexión —dos GUIs habladas entre sí— y se cierra diciéndolo.

**Tipo desconocido:** se salta por longitud y **se sigue**. No es un error.

---

## 3. El saludo, que ocurre antes de que exista la simulación

Esta es la parte que hace verdadera la frase «la simulación no empieza hasta que
la GUI lo diga»: no es que empiece y se quede quieta, es que **`sc_start()` no
se ha llamado todavía**. Todo el saludo ocurre en `sc_main`, después de
construir la placa y antes de arrancar el núcleo de SystemC, con lecturas
bloqueantes normales. No hay ni un proceso de SystemC involucrado, y por tanto
tampoco ninguna de las trampas de §4.1 del análisis.

```
mcu-sim                                   mcu-sim-gui
   |                                            |
   |  (conecta a host:puerto)                   |
   |------------------ T_HOLA ----------------->|
   |<---------------- T_VERSION ----------------|
   |----------------- T_PLACA ----------------->|   XML de --netlist
   |---------------- T_CATALOGO --------------->|   observables y mandos
   |------------ T_ILUSTRACION ... ------------>|   el dibujo de cada placa, si hay
   |----------------- T_LISTO ----------------->|   "elaborado y esperando"
   |<--------------- T_SUSCRIBE ----------------|   qué quiero ver, cada cuánto
   |<--------------- T_ORDENES  ----------------|   (opcional, 0..n veces)
   |<--------------- T_ARRANCA  ----------------|
   |                                            |
   |            ... sc_start() ...              |
```

**`T_HOLA`** — cuerpo de texto, una línea `clave=valor` por renglón, UTF-8:

```
protocolo_max=2
mcu_sim=0.9.0
pid=48211
placa=placas/discovery_min.xml
mcu=STM32F407VG
firmware=verif/fw/blinky/blinky.bin
argumentos=--gui localhost:3344 --tiempo-real
```

Texto y no POD a propósito: es el mensaje que más va a crecer, y crecer no debe
romper a nadie. Una clave desconocida se ignora.

**`mcu=` puede ir vacío**, y `firmware=` con él: es una placa **sin MCU**. El
chip ya no se supone —se declara con `<mcu>` en el XML o con `--mcu`—, y una
placa que no hace ni lo uno ni lo otro es un circuito sin chip: una `Fuente`,
una `Gnd` y lo que cuelgue de ellas. La ventana dice entonces «sin MCU».

**`T_VERSION`** — la GUI contesta con la versión que va a hablar, que debe ser
≤ `protocolo_max`. Mismo formato:

```
protocolo=2
gui=0.1.0
imagen_parcial=1
```

`imagen_parcial=1` (2026-10, sin subir la versión) dice que la GUI sabe pegar
los TROZOS de una imagen, `T_IMAGEN_RECT` (§4.1). Una GUI que no lo dice no
los recibe nunca: le siguen llegando las imágenes enteras.

Si la GUI no sabe hablar ninguna versión que el modelo ofrezca, manda
`protocolo=0` y cierra; el modelo lo dice por la salida de error y termina con
código distinto de cero. **La negociación es de una sola vuelta**: el que se
conecta propone el máximo, el que escucha elige.

**Las versiones**, que suben cuando cambia el significado de algo que ya
existía —no por añadir un mensaje, que se salta por longitud—:

| Versión | Qué cambió |
| :--- | :--- |
| 1 | La primera |
| 2 | (2026-10-05) `T_PLACA` puede traer un `<sistema>`: varias placas enchufadas entre sí |

Y lo que se ha añadido **sin subir la versión**, porque una ventana o un
`mcu-sim` anteriores lo ignoran o no lo piden:

| Cuándo | Qué |
| :--- | :--- |
| 2026-10-31 | `T_IMAGEN_RECT`, los trozos de una imagen, solo para una GUI que dice `imagen_parcial=1` en `T_VERSION` (§4.1) |
| 2026-11-03 | `<vista3d>` en `T_PLACA`, la forma en 3D de una placa, y la imagen `alturas` de una `Pieza` (abajo) |
| 2026-12-08 | `T_CAPTURA` y `T_CAMBIOS`, las sondas del analizador lógico: cada cambio con su instante (§4.1 y §4.2). Un `mcu-sim` anterior salta el `T_CAPTURA` y no manda nunca `T_CAMBIOS` |
| 2026-12-08 | (fase B2, el mismo día) los tramos de `T_CAMBIOS`: la clase pasa a 3 bits —`sonda·8 + clase`— para la RECTA y la EXPONENCIAL. No hubo un `mcu-sim` publicado con la de 2 bits |
| 2026-12-08 | (fase E del analizador) `T_AVANZA`, `T_PARA_SI` y `T_DISPARO`: avanzar un tiempo o hasta un instante con cualquier ritmo, y parar la simulación donde las sondas cumplen algo (§4.1 y §4.2). Un `mcu-sim` anterior los salta: no avanza ni se para, y no manda nunca `T_DISPARO` |

Las dos se hablan: una ventana de la 2 con un `mcu-sim` de la 1 elige la 1, y
un `mcu-sim` de la 2 con una ventana de la 1 le manda un sistema con la raíz
`<placa>` de siempre (abajo).

**`T_PLACA`** — el XML de `--netlist`, entero y tal cual. No se inventa un
formato: ese volcado ya existe, ya está versionado y la suite ya lo compara
consigo mismo (`git diff --exit-code placas/banco.xml`). La GUI construye sus
widgets a partir de él **sin conocer ni un tipo de C++**, que es todo el
argumento de §2.2 del análisis.

**Desde la versión 2, un `<sistema>`** cuando `mcu-sim` simula varias placas
enchufadas (`doc/analisis_placas_conectadas.md` en `mcu-sim`). Va **aplanado y
resuelto**: las placas delante, con su id; luego todo lo de todas con el nombre
cualificado por su placa y una barra, y los conectores ya convertidos en nodos;
y al final los acoples y los hilos, que ya están aplicados y van para que la
ventana sepa qué se enchufó con qué:

```xml
<sistema nombre="nucleo-y-shield">
  <placa id="N" nombre="nucleo-f446re" fichero="nucleo_f446re.xml"/>
  <placa id="S" nombre="shield-leds" fichero="shield_leds.xml"/>
  <mcu tipo="STM32F446RE" id="N/u0" firmware="verif/fw/blinky446/blinky446.bin"/>
  <componente tipo="Led" id="N/LD2" ...><pin nombre="anodo" nodo="N/u0.PA5"/></componente>
  <componente tipo="Conector" id="S/J5" ...>
    <pin nombre="6" nodo="N/u0.PA5"/>   <!-- enchufado al CN5.6 de la Nucleo -->
    <pin nombre="7" nodo="N/CN5.7"/>    <!-- al aire en las dos -->
    ...
  </componente>
  <componente tipo="Led" id="S/LD_D13" ...><pin nombre="anodo" nodo="N/u0.PA5"/></componente>
  <acopla a="N/CN5" b="S/J5"/>
  <hilo a="N/CN9.2" b="S/J9.1"/>
</sistema>
```

Una pieza es de la placa del prefijo de su id (`N/LD2` es de `N`); el
catálogo usa los mismos ids.

**Cada placa, descrita para poder dibujarla** (añadido el 2026-10-05 a la
versión 2, sin subirla: una ventana que no lo conoce lo ignora). Cada
`<placa id>` lleva dentro lo que la describe, y los acoples e hilos dicen qué
placas unen:

```xml
<placa id="CPU" nombre="pc104-cpu" fichero="pc104_cpu.xml" piezas="2">
  <mcu ref="CPU/u0" tipo="STM32F407VG"/>
  <conector ref="CPU/J1" filas="2" columnas="32" numeracion="zigzag" acople="0"/>
</placa>
...
<acopla n="0" conectores="CPU/J1 L1/J1 L2/J1" placas="CPU L1 L2"/>
<hilo a="CPU/u0.PA2" b="L2/J9.1" placas="CPU L2"/>
```

| Dónde | Atributo | Qué dice |
| :--- | :--- | :--- |
| `<placa id>` | `piezas` | Cuántas piezas lleva la placa |
| `<placa>/<mcu>` | `ref`, `tipo` | Sus chips. No son los `<mcu id>` del sistema, que siguen fuera |
| `<placa>/<conector>` | `ref`, `filas`, `columnas`, `numeracion` | Sus conectores y su forma. `numeracion` es `zigzag`, `filas` o `dip` (en U, como un DIP o su zócalo: del 1 al N/2 por abajo y vuelta por arriba) |
| | `acople` | El `n` del acople en que está; sin él, al aire |
| `<acopla>` | `n`, `conectores`, `placas` | El acople: sus conectores **en orden** y la placa de cada uno. Con más de dos es una **pila** (PC/104): el pin *k* es el mismo en todas. Con dos, lleva además `a=` y `b=`, como en la primera versión de los sistemas |
| | `giro` | `180` si una de las dos placas se ve desde abajo y la unión entre pines va girada 180 grados; sin él, las dos se ven desde arriba. `mcu-sim` ya ha mirado que todos los acoples entre las mismas dos placas lleven el mismo |
| | `primer_pin`, `grande`, `ocupados` | Solo en uno de **dos conectores de distinto tamaño** (un DIP14 en un zócalo de 20; `doc/analisis_acople_compatible.md` de `mcu-sim`): el pin del grande donde cae el 1 del pequeño, como lo escribió el sistema; el grande; y los pines del grande que toca el pequeño, por su nombre y en orden. La línea del acople engancha a esos pines y no a todo el conector. Una ventana que no los conoce los ignora |
| `<hilo>` | `placas` | Las dos placas que une | **A una ventana de la versión 1** le llega lo
mismo con la raíz `<placa nombre="...">` y sin las `<placa id>`, `<acopla>` e
`<hilo>`: la pinta, sin agrupar. Una placa suelta se manda igual en las dos.

**`T_CATALOGO`** — lo que el XML todavía no dice: qué se puede **ver** y qué se
puede **hacer**. También XML, en el mismo estilo:

```xml
<catalogo>
  <pieza idx="0" id="LD_VERDE" tipo="Led">
    <observable idx="0" id_obs="0" nombre="encendido" unidad=""   min="0" max="1" interesante="si"/>
    <observable idx="1" id_obs="1" nombre="corriente" unidad="mA" min="0" max="25" interesante="no"/>
  </pieza>
  <pieza idx="1" id="B1" tipo="Button">
    <observable idx="0" id_obs="2" nombre="pulsado" unidad="" min="0" max="1" interesante="si"/>
    <mando idx="0" nombre="pulsar"    tipo="boton"    min="0" max="1"  valor="0"/>
    <mando idx="1" nombre="rebote_ms" tipo="continuo" min="0" max="20" valor="2"/>
    <mando idx="2" nombre="rebotes"   tipo="discreto" min="1" max="9"  valor="5"/>
  </pieza>
  <pieza idx="2" id="F1" tipo="Fuente">
    <observable idx="0" id_obs="3" nombre="corriente"      unidad="mA" min="-20" max="20" interesante="si"/>
    <observable idx="1" id_obs="4" nombre="sobrecorriente" unidad=""   min="0"   max="1"  interesante="si" alarma="si"/>
  </pieza>
</catalogo>
```

Seis cosas que merecen nombre propio:

* **`idx` de pieza es el índice en el inventario** de `ExtPartBase`, y vale para
  toda la ejecución porque la elaboración de SystemC es estática: después de
  ella no se construye ni se destruye ninguna pieza. Por eso los identificadores
  no se renegocian nunca.
* **`id_obs` es plano y global**, no un par empaquetado en bits. Se probó
  `(pieza << 6) | observable` y se descartó: pone un techo de 64 observables por
  pieza que nadie va a recordar el día que se pase.
* **`interesante`** es la sugerencia de la pieza, no una orden. Un LED sugiere
  `encendido` y no `corriente`; la GUI decide, y lo que decide lo dice en
  `T_SUSCRIBE`. Sin esto la pantalla de una placa con cuarenta piezas nace
  ilegible.
* **`alarma="si"`** dice que un observable de 0 a 1 es un **aviso**: cuando vale
  1 algo va mal —la sobrecorriente de una `Fuente` o de una `Gnd`— y la ventana
  tiene que hacerlo notar, no pintarlo como un LED más: lo escribe «⚠ SI» en
  rojo y pone en rojo el título de su pieza. Solo aparece cuando es cierto, así
  que los observables de siempre salen igual. Se añadió el 2026-10-05 sin
  cambiar la versión: una ventana anterior lo ignora y lo pinta ● / ○.
* **`color="#rrggbb"`** marca un observable como parte de un **canal de
  color** de una pieza que mezcla varios en un encapsulado —un `RGBLed`—: un
  0/1 con color (`rojo`) y una magnitud con unidad del mismo color
  (`corriente_r`) son un canal. La ventana suma los canales encendidos, cada
  uno con el brillo que le da su corriente, lleva la suma al tope y pinta el
  halo de ese color —los tres a la vez, blanco—; en el panel, el ● de un canal
  encendido sale de su color. Solo aparece en los observables que lo tienen.
  Se añadió el 2026-10-19 sin cambiar la versión: una ventana anterior lo
  ignora y pinta la pieza como un LED más con su primer 0/1, `encendido`.
* **`tipo`** de un mando dice qué control poner, sin decir de qué pieza es:
  `boton` (el máximo mientras está hundido, el mínimo al soltarlo),
  `interruptor` (máximo o mínimo), `continuo` (cualquier valor del rango) y
  `discreto` (un **entero** del rango: un desplegable). `discreto` se añadió el
  2026-10-03, también sin cambiar la versión: una ventana anterior no lo conoce
  y lo pinta como un botón, así que conviene actualizar las dos a la vez.
* **`valor`** de un mando es lo que vale en el modelo al mandar el catálogo,
  para que el control nazca ahí y no en el mínimo: un deslizador en su sitio.
  Se añadió el 2026-10-03 sin cambiar la versión del protocolo, porque es un
  atributo más: una ventana que no lo conoce lo ignora, y una que sí, ante un
  `mcu-sim` que no lo manda, toma el mínimo.

**`<imagen>`** (añadido el 2026-10-07 sin subir la versión: una ventana que
no lo conoce lo ignora) — lo que una pieza ENSEÑA entero, que no cabe en un
número: la pantalla de un TFT.

```xml
  <pieza idx="11" id="T/TFT" tipo="Tft128x160">
    <observable idx="0" id_obs="4" nombre="encendida" unidad="" min="0" max="1" interesante="si"/>
    <observable idx="1" id_obs="5" nombre="luz" unidad="mA" min="0" max="40" interesante="no"/>
    <imagen idx="0" id_obs="6" nombre="pantalla" ancho="128" alto="160" formato="rgb888"/>
  </pieza>
```

Su `id_obs` es del mismo espacio que el de los observables, pero va **detrás
de todos ellos**: así los de siempre no cambian por que una placa lleve una
pantalla. Se pide en `T_SUSCRIBE` como cualquier observable, y llega en
`T_IMAGEN` (§4.1). `formato` es `rgb888`, el único que hay.

**`<serie>`** (añadido el 2026-10-25 sin subir la versión: una ventana que no
lo conoce lo ignora) — un PuenteSerie cuyo destino es `memoria`, que no abre
ningún puerto: la ventana hace de terminal, con `T_SERIE` y `T_SERIE_ENVIA`
(§4). `formato` son los baudios y la trama, para enseñarlos. Un puente por red
no lo lleva: su terminal es otro programa.

```xml
  <pieza idx="2" id="VCP" tipo="PuenteSerie">
    <serie destino="memoria" formato="115200 8N1"/>
  </pieza>
```

**`T_ILUSTRACION`** (`0x0005`, añadido el 2026-10-06 sin subir la versión:
una ventana que no lo conoce lo salta por su longitud) — el **dibujo SVG** de
una o varias placas, **uno por fichero**, entre `T_CATALOGO` y los avisos de la
placa; también con `--valida`. Cuerpo de texto: las cabeceras al estilo de
`T_HOLA` hasta la primera línea en blanco, y detrás el SVG tal cual.

```
placas=L1 L2
fichero=pc104_leds.svg

<svg xmlns="http://www.w3.org/2000/svg" ...>...</svg>
```

`placas` son los ids de las placas del sistema que usan ese dibujo —el mismo
módulo dos veces en una pila se manda una vez—; **vacío en una placa suelta**.
`fichero` es solo el nombre, para decirlo: la ventana no lee ficheros de
`mcu-sim`, que puede estar en otra máquina. Lo que dice `mcu-sim` de cada placa
—cuál es su dibujo, la tabla de enlaces— está en su `doc/parts.md` §2.6; lo
que hace la ventana con él, en `doc/analisis-uso-ilustraciones.md`.

En **`T_PLACA`** va lo que la placa DECLARA de su dibujo: `ilustracion="x.svg"`
en la raíz `<placa>` de una placa suelta, o en la `<placa id>` de un sistema, y
dentro la **tabla de enlaces**, como se escribe en la placa:

```xml
<placa id="N" nombre="nucleo-f446re" fichero="nucleo_f446re.xml" ilustracion="nucleo.svg" piezas="6">
  <ilustracion>
    <enlace pieza="LD2" elemento="led-verde" efecto="brillo"/>
  </ilustracion>
  ...
```

La `pieza` es el nombre DENTRO de su placa (`LD2`, no `N/LD2`): el dibujo es
de una placa, y en él no hay barras.

Un enlace con `efecto="giro"` o `"angulo"` puede llevar además
`observable="..."`: el NOMBRE del observable de la pieza que mueve el efecto,
cuando no es el que se elegiría solo (S8 del F303: la aguja de la Discovery
sigue el `rumbo` de la `Postura`, que es su tercer ángulo y se mide en
«grados»). Una ventana anterior lo ignora; un `mcu-sim` anterior no lo manda.

Con `efecto="display"`, `observable=` son varios, separados por blancos: los
que se escriben, uno por fila. Con `efecto="desplaza"` (fase F0 de la CNC de
`mcu-sim`), varios también, y además `vector="..."`: dos números por
observable, x e y, lo que se traslada el elemento por unidad de cada uno, en
unidades del dibujo. `mcu-sim` ya ha comprobado que el vector tenga dos números
por observable; si no casa, la ventana deja la pieza sin efecto y lo dice. Una
ventana anterior no conoce el efecto y le pone el que toca; un `mcu-sim`
anterior no lo acepta.

**La vista 3D** (fase F8 de la CNC de `mcu-sim`). Junto a su `<ilustracion>`,
una `<placa>` puede traer un **`<vista3d>`**, como se escribe en la placa
(`doc/parts.md` §2.6 de `mcu-sim`):
* `<solido>`: cajas y cilindros;
* `<superficie>`: la imagen de alturas de una pieza;
* cada uno, movido por observables con un vector de tres números.

`mcu-sim` lo ha validado ya; que las piezas tengan esos observables y esas
imágenes lo mira la ventana. La superficie es una imagen más del catálogo,
`alturas` de una `Pieza`, y llega como las otras (`T_IMAGEN` y
`T_IMAGEN_RECT`):
* la altura en centésimas de mm, con el byte alto en el rojo y el bajo en el
  verde;
* en el azul, 255 donde la fresa pasó por encima.

Una ventana anterior ignora el elemento; un `mcu-sim` anterior no lo acepta en
la placa.

**`T_LISTO`** — sin cuerpo. Quiere decir: *la placa está construida, el catálogo
es el que has recibido, y estoy parado esperándote.*

**La espera hasta `T_ARRANCA`** no tiene plazo y no gasta CPU: es un `select`
que duerme hasta que llega algo. Mientras tanto el modelo:

* contesta **`T_PING`** con `T_PONG`;
* acepta **`T_PARA`**: manda `T_FIN` con motivo `M_PARA` y el tiempo simulado
  en cero, y termina **sin haber simulado nada**;
* acepta **`T_SUSCRIBE`** y **`T_ORDENES`**, que es donde una secuencia
  enviada antes de arrancar se vuelve reproducible (§5). Del `T_SUSCRIBE` vale
  el último, y se aplica **antes de `sc_start()`**: la secuencia de
  instantáneas se repite entonces al picosegundo de una ejecución a otra. De
  los `T_ORDENES` valen **todos**, en el orden en que llegan, y también se
  encolan antes de `sc_start()`: la primera orden de cada uno es un instante
  absoluto (§5).

**Los avisos de la placa** —lo que `mcu-sim` encuentra al validar lo eléctrico
y los puentes serie— llegan como `T_AVISO` **entre `T_CATALOGO` y `T_LISTO`**,
con origen `placa` y `t_sim_ns` = 0, también con `--valida`. Es cuando sirven:
antes de pulsar «arranca».

**Los ids casan.** El `id` de cada `<pieza>` del catálogo es el mismo que el del
`<componente>` de la placa: lo pone la placa. Es lo que permite a la ventana
juntar los dos XML sin conocer ningún tipo.

**`T_HOLA` lleva `modo=`**: `simula`, o `valida` si `mcu-sim` se lanzó con
`--valida`. Con `--valida` el saludo es más corto: tras `T_CATALOGO` llega
`T_FIN`, sin `T_LISTO` y sin esperar a nada. Sirve para que la ventana enseñe
una placa sin simularla. Una placa con errores no llega a conectarse: `mcu-sim`
termina antes, con código 2 y la explicación en la salida de error.

**Los plazos.** Hay uno solo, y lo pone el modelo: si la GUI no contesta a
`T_HOLA` en **10 s**, termina con código 2. Una GUI que no contesta al saludo no
va a contestar a nada.

---

## 4. En marcha

### 4.1 Del modelo a la pantalla

**`T_INSTANTANEA`** — `CabInstantanea` + `n` × `Muestra`. La publica un
`SC_THREAD` que despierta cada `periodo_ns` de **tiempo simulado**, recorre los
observables suscritos y escribe. Medido en §3.3 del análisis: a 60 Hz el coste
sobre la simulación no es medible.

El campo `perdidas` es la parte honesta: si el socket no traga, **las
instantáneas se tiran** —son muestras, la siguiente dice lo mismo y mejor— y
aquí se cuenta cuántas, para que la GUI pueda enseñar que va por detrás en vez
de mentir con una gráfica continua. Se tiran las **nuevas**, no las viejas: la
primera que vuelve a entrar lleva en `perdidas` cuántas faltan justo delante de
ella, y eso solo es verdad si lo que falta es lo de después.

**En qué instantes.** En los múltiplos del periodo contados **desde t = 0**, no
desde el instante en que llegó la suscripción. Así dos ejecuciones con la misma
suscripción muestrean en los mismos instantes aunque la suscripción llegue en
momentos distintos.

**Y qué ve una instantánea de su propio instante.** Si una orden y una muestra
caen en el mismo instante simulado, **la muestra ve la orden aplicada**. No ve
necesariamente su consecuencia eléctrica —un LED que se enciende porque se
pulsó un botón tarda deltas en enterarse—; esa la verá la siguiente. Hace falta
decirlo porque SystemC no fija el orden en que despierta dos procesos en el
mismo instante: sin una regla, la respuesta dependería de la versión de la
biblioteca. El modelo la cumple con un delta de espera antes de muestrear.

**`T_IMAGEN`** (`0x0015`, añadido el 2026-10-07 sin subir la versión: una
ventana que no lo conoce lo salta, y además no lo recibe nunca, porque no pide
imágenes que no sabe pedir) — `CabImagen` + `ancho` x `alto` píxeles RGB888,
por filas, de arriba abajo. Lo saca el mismo muestreador que las
instantáneas, en los mismos instantes: de cada imagen suscrita, **solo si ha
cambiado** desde la última que salió —su contenido o su luz— y siempre la
primera vez tras suscribirse. Va detrás de la instantánea de su instante.

`brillo` es la luz con que se ve, de 0 (negra) a 1, y va **aparte** de los
píxeles: es la retroiluminación, **media** desde la muestra anterior —una
retroiluminación con PWM se ve con la luz media, que es lo que ve el ojo—.
La ventana multiplica cada color por ella.

Una imagen de 128x160 son 60 kB: más que todo lo demás junto. Por eso no se
manda si no cambia, y si la ventana no lee y hay **dos** esperando, la
siguiente no se toma —la muestra de después mandará la que haya—: no hay
`perdidas` que contar, porque la imagen que llega es siempre la de ahora.

**`T_SERIE`** (`0x0016`, añadido el 2026-10-25 sin subir la versión) —
`CabSerie` + `n` bytes: lo que el MCU ha mandado por un puente serie en
memoria desde el anterior, tal cual, en el orden en que salió de la línea. No
son texto: pueden traer cualquier byte, el cero incluido. `pieza` es el índice
del catálogo. `t_sim_ns` es el instante en que el enlace lo recoge —en cada
vuelta, cada 100 µs simulados—, no el de cada byte. Van a trozos de 4 KiB como
mucho, y con la salida atascada **no se tira nada**: se queda en el puente y
sale cuando haya sitio.
**`T_IMAGEN_RECT`** (`0x0016`, añadido el 2026-10-31 sin subir la versión, y
solo para una GUI que dijo `imagen_parcial=1` en `T_VERSION`) —
`CabImagenRect` + `w` x `h` píxeles RGB888, por filas: **el rectángulo que ha
cambiado** desde la anterior que salió de esa imagen, entera o a trozos.
`ancho` y `alto` son los de la imagen entera, para comprobar que es la que se
tiene; `x`, `y`, `w` y `h`, los del trozo; un trozo vacío (0 x 0) cambia solo la
luz. La primera tras una suscripción va siempre entera, en `T_IMAGEN`, y
también la que cambia en más de media imagen. Como salen en el orden en que se
tomaron, pegarlos uno detrás de otro sobre la última entera da siempre la de
ahora, aunque la ventana vaya atrasada. Uno que se sale de la imagen, o de una
imagen que no ha llegado entera, se ignora y se dice.

Es lo que hace barata la pieza mecanizada de una fresadora
(`parts/pieza.h` de `mcu-sim`): cada instantánea cambia unas pocas celdas de
una imagen de 288 kB. Once segundos de una ranura con instantáneas cada 5 ms son
196 MB en imágenes enteras y 319 kB a trozos.

**`T_AVISO`** — `CabAviso` + el `id` de `SC_REPORT` + el texto. Es la tubería por
la que sale todo lo que hoy va a la consola: los avisos de «esto no está
modelado», los de placa (dos piezas conduciendo el mismo nodo, un pad no
soldado, un reloj por encima de su máximo) y los errores del modelo. **Nunca se
tira uno**: van a una cola acotada, y si esa cola se llena la conexión se cierra
con un `T_FIN` de motivo `M_ERROR`. Perder un aviso es peor que perder la
conexión, porque un aviso perdido se parece mucho a un modelo que funciona.

Las reglas exactas, desde la fase 4:

* va a la ventana **lo que iría a la consola**: lo que lleva `SC_DISPLAY`, y
  los errores y fatales. Lo silenciado (`SC_DO_NOTHING`) sigue silenciado. Y la
  consola lo sigue enseñando: el aviso se **añade**, no se desvía;
* menos los informativos del propio núcleo de SystemC —«Simulation stopped by
  user»—, que no son del modelo: para eso está `T_FIN`;
* la cola es de **1000**. Si se llena, `T_FIN` con `M_ERROR` va **delante** de
  todo lo que no ha salido, se cierra la conexión y **la simulación sigue**
  hasta su ventana, como si la ventana se hubiera ido. El código del `T_FIN` es
  0: el proceso no termina por esto.

**`T_ESTADO`** — los dos relojes, el simulado y el de pared desde `T_ARRANCA`,
la fase y los deltas; el factor entre ellos lo calcula quien lo lea. Va
**detrás de cada tanda de instantáneas**, y si en **250 ms de reloj de pared**
no ha salido ninguno —sin suscripción, por ejemplo—, uno suelto. Es lo que
contesta a «¿se ha colgado?» en el único caso donde la respuesta es no
[`analisis_gui.md` §3.4]. Al terminar, uno último con `F_TERMINADA` justo antes
de `T_FIN`.

**`F_CONGELADA`** (`4`, añadida el 2026-11-09 sin subir la versión): con
`--stopped-core-stops-sim`, mientras el depurador tenga un núcleo parado el
tiempo simulado no avanza —ni los periféricos ni las piezas—. A diferencia de
la pausa, el modelo **sí cede el hilo**: los servidores de GDB y las sondas de
OpenOCD siguen atendidos, y esta conexión también —`T_ESTADO` cada 250 ms de
pared, todos en el mismo instante, `T_PING`, `T_ORDENES` (se aplican al
seguir), `T_PAUSA` y `T_PARA`—. Sin instantáneas: no pasa el tiempo. Cuando el
núcleo sigue, otra vez `F_CORRIENDO`. Una ventana que no conoce esta fase la
toma por una fase en marcha: no pierde nada salvo el aviso.

**El atasco, en números.** Lo que no ha salido no pasa de **256 kB**. Por encima,
las instantáneas se quedan en la cola del muestreador, que cuando se llena tira
las nuevas y las cuenta en `perdidas`; los avisos esperan en la suya.

**`T_ORDEN_HECHA`** — uno por orden, a medida que se aplican; véase §5. **No
se tira ninguno**, como los avisos: esperan en la cola de la frontera, con el
mismo máximo de 1000. Avisos y ecos salen ordenados por su instante simulado;
a igual instante, primero el eco.

**`T_FIN`** — motivo y código de salida. Después de mandarlo el modelo cierra.

**`T_CAMBIOS`** (`0x0018`, añadido el 2026-12-08 sin subir la versión: no llega
nunca sin un `T_CAPTURA` que lo pida) — **cada cambio** de las sondas de
`T_CAPTURA` (§4.2), con su instante exacto: el analizador lógico, fase B de
`doc/analisis_analizador_logico.md` de `mcu-sim`. `CabCambios` (40 bytes) y
detrás `n` registros en orden de tiempo:

| Campo | Qué |
| :--- | :--- |
| `varint dt` | picosegundos desde el registro anterior; el primero, desde `t_desde_ps` |
| `varint sonda·8 + clase` | la sonda k es la línea k de `T_CAPTURA`; la clase, abajo |
| `float`… | lo que lleve la clase |

| Clase | Qué | Detrás |
| :--- | :--- | :--- |
| 0, 1 | una digital a 0 o a 1 | nada |
| 2 | Z: el nodo flota | nada |
| 3 | ESCALÓN: una analógica que vale esto hasta su registro siguiente | `float` valor |
| 4 | RECTA (fase B2): se ha llegado aquí en línea recta desde el **punto** del registro anterior de la sonda —su instante y su valor en él— | `float` valor aquí |
| 5 | EXPONENCIAL (fase B2): desde aquí, `v = v_inf + (v0 − v_inf)·e^(−(t − aquí)/τ)`, hasta el registro siguiente de la sonda | `float` v0, `float` v_inf, `float` τ en segundos |
| 6, 7 | sin usar: un `T_CAMBIOS` con una es un error | |

(`varint`: LEB128 sin signo, 7 bits por byte, el bajo primero.) Un flanco
digital son unos 3 bytes. Las reglas:

* el **primero** de una captura trae un registro por sonda, en el instante en
  que empieza: los valores de partida;
* cada uno **cubre** `[t_desde_ps, t_hasta_ps]` y el siguiente empieza donde
  acabó: entre medias ninguna sonda ha cambiado. **A igual instante vale el
  último** —los deltas de SystemC no llegan—;
* **lo que no cambia no se manda**: una digital que vuelve a dar lo mismo, o
  una analógica que se mueve menos que su **banda muerta** (1 mV en un nodo, la
  milésima de la escala en un observable, si `T_CAPTURA` no dice otra);
* **los tramos** (fase B2): una analógica de **nodo** va a escalones. Una de
  **observable** cuya pieza sabe su ley —la carga de un condensador— manda la
  ley, una EXPONENCIAL, en el instante en que empieza, y otra cuando la curva
  se aparta más que su banda muerta: no una por muestra. Una de observable sin
  ley se manda en RECTAS: las muestras se juntan en tramos que no se apartan
  de ninguna más que su banda muerta, y el tramo abierto se cierra en cada
  `T_CAMBIOS`. Con banda 0, a escalones, cada cambio;
* `captura` es el `id` del `T_CAPTURA`: la ventana sabe de cuál es cada uno;
* un **hueco** —`hueco_hasta_ps > hueco_desde_ps`— dice que en ese trozo se
  tiró lo que pasó (abajo), y en `hueco_hasta_ps` viene un registro por sonda
  con su valor de entonces.

Los cambios esperan en la cola de la captura y salen en cada vuelta del enlace
(cada 100 µs simulados), a trozos de 64 kB como mucho, detrás de las
instantáneas. **Si la ventana no lee**, lo dice el modo del `T_CAPTURA`:

* **`CAP_HUECOS`** (el de omisión): la cola no pasa de `max_cambios`
  registros (262 144 por omisión). Lo que llega con ella llena **se tira**, y la
  simulación no espera; cuando la cola baja a la mitad, el hueco;
* **`CAP_COMPLETA`**: no se tira nada. El enlace **no cede el hilo** —la
  simulación no avanza— mientras la captura tenga algo o la salida pase de sus
  256 kB; entre tanto atiende `T_PING`, `T_PARA`, `T_PAUSA` y otro
  `T_CAPTURA`, como en la pausa. El modelo va al paso de la ventana.

La ventana lo lee con `lee_cambios()` de `src/proto_io.h` —el mismo código que
lo escribe, `pon_cambio()`— y `Sesion` lo entrega en `cambios()`.

**`T_DISPARO`** (`0x0019`, añadido el 2026-12-08 sin subir la versión: no
llega nunca sin un `T_PARA_SI` que lo pida) — `Disparado` (24 bytes: el `id`
del `T_PARA_SI`, `t_condicion_ps` y `t_parada_ps`). La simulación se ha puesto
en pausa porque se cumplió la condición de `T_PARA_SI` (§4.2): en
`t_condicion_ps` se cumplió, y en `t_parada_ps` —su retardo después, o en
cuanto se vio si ya había pasado— se paró. Va detrás de los `T_CAMBIOS` hasta
la pausa y delante del `T_ESTADO` con `F_PAUSADA`. `Sesion` lo entrega en
`disparo()`.

### 4.2 De la pantalla al modelo

Las atiende el **enlace** (`parts/enlace_gui.h` en `mcu-sim`), un `SC_THREAD`
que lee el socket sin bloquear cada 100 µs de tiempo simulado —exactamente el
mismo patrón que los servidores de GDB (`common/gdb_rsp.h`)— y que, en la misma
vuelta, escribe lo del sentido contrario. Es un proceso más con la simulación
en marcha, así que con `--gui` hay más deltas que sin él; el modelo hace lo
mismo. Sin `--gui` el enlace se construye y no despierta nunca.

**`T_ORDENES`** se encola en el instante simulado en que el enlace lo lee: ese
es el «instante en que el modelo la saca de la cola» de §5. Como el enlace
lee cada 100 µs simulados, una orden en marcha aterriza en el primer múltiplo
de 100 µs —contados desde que se activó el enlace— posterior a su llegada,
más su delta.

**Y eso trae la trampa de siempre, escrita aquí para que no sorprenda:** ese
proceso solo corre **si el tiempo simulado avanza**. Con la simulación en pausa
no hay tiempo que avance y el socket no se atiende, así que «pausado» **no
puede** ser dejar de llamar a `sc_start()`: el modelo se quedaría sordo y no
oiría el `T_SIGUE`.

**Cómo se resolvió, en la fase 6.** El plan proponía trocear rodajas cortas de
tiempo simulado con el resto del modelo quieto. Se hizo algo más literal: todos
los procesos de SystemC comparten **un** hilo del sistema operativo, así que
mientras el enlace no llame a `wait()` no corre ningún otro y el tiempo simulado
no se mueve. **La pausa es un bucle de reloj de pared dentro del propio
proceso del enlace**: duerme en el socket hasta que llega algo —sin gastar CPU—,
contesta `T_PING`, acepta `T_SUSCRIBE` y `T_ORDENES`, manda un `T_ESTADO` con
`F_PAUSADA` cada 250 ms de pared, y sale cuando llega `T_SIGUE`. El modelo
queda exactamente donde estaba: ni un picosegundo ni un delta. Lo que se ordene
en pausa se aplica al seguir, y una suscripción nueva no da muestras hasta
entonces, porque no pasa el tiempo.

**`T_PAUSA`** pone la simulación en pausa en la vuelta que lo lee —en el
primer múltiplo de 100 µs posterior—; si ya lo está, no hace nada, y si había
un paso a medias, lo cancela. La pausa empieza con un `T_ESTADO` `F_PAUSADA`.

**`T_SIGUE`** la quita, con un `T_ESTADO` `F_CORRIENDO`. Con `RIT_DEMANDA` no
vale —allí solo se avanza con `T_PASO`—: un `T_AVISO` lo dice y se ignora.

**El ritmo y la ventana de `T_ARRANCA`**, desde la fase 6:

| `ritmo` | qué hace |
| :--- | :--- |
| `RIT_REAL` | frena la simulación al reloj de pared, multiplicado por `factor` (1 = tiempo real, 0,5 = a la mitad). Es el `--tiempo-real` de la línea de órdenes, y el ritmo por omisión de la ventana. Un `factor` que no es un número positivo vale 1 |
| `RIT_LIBRE` | todo lo deprisa que se pueda |
| `RIT_DEMANDA` | arranca **en pausa** en t = 0 y solo avanza con `T_PASO` |

Con `--gui` el ritmo lo dice la ventana: el `--tiempo-real` de la línea de
órdenes deja de mandar, y `mcu-sim` lo dice. La ventana de tiempo, `ventana_ns`:
si es mayor que 0, esa; si es 0, la de `mcu-sim` —la de su línea de órdenes—
o, si no se le dio ninguna, **sin fin**: hasta que la ventana diga `T_PARA`. Y
si en ese caso la ventana se va, `mcu-sim` se para solo, porque ya no queda
nadie que pueda pararlo. Tras una pausa a tiempo real el freno se reancla: no
corre para recuperar el rato que estuvo parado.

**`T_SUSCRIBE`** puede llegar tantas veces como quiera: reemplaza a la anterior.
Cambiar de pestaña en la GUI es volver a suscribirse. Si trae un `id_obs` que no
existe se rechaza **entera** y la anterior sigue en pie: una suscripción a
medias es peor que ninguna, porque la pantalla creería estar viendo lo que
pidió. El rechazo se dice con un `T_AVISO` que nombra el id que no existe, y lo
mismo un `T_SUSCRIBE` que no mide lo que dice. Una suscripción vacía apaga las
instantáneas.

**`T_PASO`** solo tiene sentido con `RIT_DEMANDA`. Con cualquier otro ritmo se
contesta con un `T_AVISO` de nivel `N_AVISO` y se ignora, y lo mismo uno cuyo
cuerpo no mide 8 bytes. Avanza `ns` simulados y vuelve a la pausa **en
exactamente t + ns**, caiga o no en la rejilla de 100 µs del sondeo: el enlace
acorta su última espera para despertar ahí. Uno que llega con otro paso a
medias se suma al final de aquel; uno de 0 no se mueve y contesta con un
`T_ESTADO`. Lo que el modelo tenga programado **exactamente** en t + ns puede
haber corrido o no al pararse —SystemC no ordena procesos del mismo instante—;
lo verá el paso siguiente. Pararse no cambia el orden de nada: en
`make gui-control`, lo simulado a pasos sale idéntico a lo simulado de un
tirón.

**`T_AVANZA`** (`0x800B`, añadido el 2026-12-08 sin subir la versión: la fase
E del analizador) — `Avanza` (16 bytes: `ps`, `modo` y relleno). Lo mismo que
`T_PASO`, en picosegundos y **con cualquier ritmo**, en pausa o en marcha: con
`AV_DURANTE`, avanza `ps` desde ahora —o desde el final del avance en curso— y
se pone en pausa **exactamente** allí; con `AV_HASTA`, hasta el instante
absoluto `ps`. Uno hasta un instante que ya ha pasado deja la simulación en
pausa donde está, con un `T_AVISO`; uno que no mide 16 bytes o con otro modo,
un `T_AVISO`, y se ignora. `T_PAUSA` lo cancela. **Antes de `T_ARRANCA`** se
guarda el último, y vale desde t = 0. La ventana lo usa en «Paso» cuando el
ritmo no es a demanda.

**`T_PARA_SI`** (`0x800C`, añadido el 2026-12-08 sin subir la versión) —
`CabParaSi` (32 bytes: `id`, `tipo`, `sentido`, `sonda`, `nivel`, `n` y
`retardo_ps`) y detrás `n` × `PatronParaSi` (`sonda`, `valor`). **Parar la
simulación donde las sondas cumplen algo**, como el disparo de la pestaña
«Analizador», sobre las sondas de la captura en curso por su número —el de su
línea en `T_CAPTURA`—:

| `tipo` | Qué | Con |
| :--- | :--- | :--- |
| `PS_FLANCO` (1) | la `sonda` sube (`PS_SUBE`), baja (`PS_BAJA`) o cualquiera (`PS_AMBOS`): una digital, de 0 a 1 o de 1 a 0; una analógica, cruzando `nivel` | `sonda`, `sentido`, `nivel` |
| `PS_NIVEL` (2) | la `sonda` está por encima (`PS_SUBE`) o por debajo (`PS_BAJA`) de `nivel` —una digital, a 1 o a 0—; si ya lo está al armarla, ahora | `sonda`, `sentido`, `nivel` |
| `PS_PATRON` (3) | las `n` digitales del patrón, cada una a su `valor` (0 o 1), cuando empieza a cumplirse | el patrón |
| `PS_NADA` (0) | desarma la que hubiera | |

Las reglas:

* el modelo se pone en **pausa** `retardo_ps` después del instante en que se
  cumple —en ese mismo picosegundo, si es 0— y lo dice con `T_DISPARO` (§4.1) y
  un `T_ESTADO` `F_PAUSADA`. Se sigue con `T_SIGUE` o con `T_AVANZA`;
* el instante es el de verdad, no el de lo comprimido de `T_CAMBIOS`: el del
  cambio en un nodo; en un observable, el que hay entre dos muestras —el de
  su ley si la tiene (el cruce de una exponencial, al picosegundo), o en
  recta—. Si con el retardo ya ha pasado cuando se ve, se para entonces;
* es **de un disparo**: para otro, otro `T_PARA_SI`. Otro `T_PARA_SI` la
  reemplaza; un **`T_CAPTURA` nuevo la desarma** —las sondas son otras—, con un
  `T_AVISO`;
* si no vale —sin captura, una sonda que no está, un sentido o un tipo que no
  existen, un patrón con una analógica o con un valor que no es 0 ni 1, un
  cuerpo que no mide lo que dice—, un `T_AVISO` dice por qué y no se arma
  nada. Si vale, un `T_AVISO` de `N_INFO` («T_PARA_SI 7: flanco»);
* **antes de `T_ARRANCA`** se guarda el último, y se arma con la captura
  inicial: puede parar en el primer picosegundo.

La ventana lo manda con «Parar la simulación» en la pestaña «Analizador», cada
vez que el disparo se arma. Se prueba en `make gui-disparo` de `mcu-sim`
(`verif/gui/disparo.py`) y en `prueba_analizador` A8 de esta ventana.

**`T_PARA`** es un final ordenado: el modelo llama a `sc_stop()` —desde la pausa
también—, da su resumen de siempre por la consola y manda lo que tenga
pendiente, un `T_ESTADO` `F_TERMINADA` y `T_FIN` con motivo `M_PARA` y código 0.
**`sc_stop()` es definitivo** —no hay «volver a arrancar»— y por eso `T_PAUSA` y
`T_PARA` son mensajes distintos y no uno con un booleano. Antes de `T_ARRANCA`
`T_PAUSA`, `T_SIGUE` y `T_PASO` no quieren decir nada —no hay simulación que
pausar; para arrancar en pausa está `RIT_DEMANDA`— y se leen y se ignoran.

---

**`T_SERIE_ENVIA`** (`0x8009`, añadido el 2026-10-25 sin subir la versión) —
`CabSerie`, con `t_sim_ns` a cero, + `n` bytes hacia el MCU por el puente serie
en memoria de `pieza`. Entra en la cola del puente cuando el enlace lo lee, y
de ahí sale a la línea a sus baudios. Lo que no cabe en esa cola (4 KiB por
omisión) se tira, y un `T_AVISO` lo dice; también uno a una pieza que no es un
puente en memoria, sin cabecera o que no mide lo que dice. **Antes de
`T_ARRANCA` no vale**: el saludo lo salta, como lo que no conoce. La ventana
solo deja mandar con la simulación en marcha.

**`T_CAPTURA`** (`0x800A`, añadido el 2026-12-08 sin subir la versión) — qué
sondas grabar con cada cambio, para `T_CAMBIOS` (§4.1). `CabCaptura` (24 bytes:
`id`, que vuelve en cada `T_CAMBIOS`; `modo`, `CAP_HUECOS` o `CAP_COMPLETA`;
`max_cambios`, 0 = 262 144; y `periodo_ns`, cada cuánto se miran las sondas de
observable, 0 = 1 µs) y detrás **texto UTF-8, una sonda por línea**, con la
sintaxis de la `--sonda` de `mcu-sim`:

    REF[:digital|analogica[:umbral|banda]]

REF es un nodo (`PA5`, `N/u0.PA5`, `S/J5.3`) o lo que deja ver una pieza
(`LD1.encendido`, `C1.tension`). Un nodo es digital por omisión, con 1,65 V de
umbral; un observable, digital si su escala es de 0 a 1. El tercer campo es el
umbral de una digital o la banda muerta de una analógica. Las reglas:

* **reemplaza** a la anterior —lo que quedaba de ella sale antes—; sin líneas,
  la apaga;
* si una sonda no vale —no existe, un tipo o un modo que no existen, la misma
  dos veces, sin cabecera— **no se aplica ninguna**, sigue la anterior, y un
  `T_AVISO` dice por qué. Si vale, un `T_AVISO` de `N_INFO` dice qué es cada
  una («0 ck: nodo ck, digital, umbral 1.65 V»);
* **antes de `T_ARRANCA`** se guarda el último, como `T_SUSCRIBE`, y graba
  desde t = 0;
* si la ventana se va, se apaga.

## 5. Las órdenes, que es la parte con miga

```cpp
struct Orden { uint64_t t_sim_ns; uint16_t pieza, mando; float valor; };
```

Un `T_ORDENES` lleva **una o más** `Orden`. Dentro del mensaje:

| | `t_sim_ns` significa |
| :--- | :--- |
| la **primera**, si el mensaje llega **antes** de `T_ARRANCA` | instante **absoluto** desde el inicio de la simulación |
| la **primera**, si la simulación **ya corre** | tiempo **relativo** al instante en que el modelo la saca de la cola |
| **las demás** | tiempo **transcurrido desde la anterior** |

Como el campo no tiene signo, los instantes absolutos que resultan son
**monótonos por construcción**: no hay forma de expresar una orden que vaya
hacia atrás. Un delta de cero es legal y quiere decir «en el mismo instante
simulado, y en el orden en que vienen en el mensaje».

**El ejemplo del enunciado**, enviado antes de arrancar, con la pieza 3 un
pulsador normalmente abierto y su mando 0 el estado:

```cpp
{ {1000000000, 3, 0, 1.0},   // pulsa en t = 1,00 s
  { 500000000, 3, 0, 0.0},   // suelta en t = 1,50 s   (la pulsación dura 0,5 s)
  {2500000000, 3, 0, 1.0},   // pulsa en t = 4,00 s
  { 220000000, 3, 0, 0.0} }  // suelta en t = 4,22 s
```

y el modelo responde con cuatro `T_ORDEN_HECHA` —a medida que las aplica, no de
golpe— con los instantes absolutos 1,00 s, 1,50 s, 4,00 s y 4,22 s.

**Por qué deltas y no instantes absolutos en todas.** Porque el caso que hay que
hacer fácil es «esta secuencia, empezando ahora», y con instantes absolutos eso
obliga a la GUI a saber en qué instante simulado va el modelo —que no lo sabe
con exactitud, porque va por detrás— y a rehacer la aritmética. Con deltas, la
misma secuencia vale antes de arrancar y en marcha, y la única cuenta la hace
quien tiene el dato bueno.

**Lo que esto le hace al determinismo, que es la propiedad más valiosa del
proyecto.** Una secuencia enviada **antes** de `T_ARRANCA` es reproducible al
picosegundo: dos ejecuciones dan el mismo tiempo simulado y el mismo resultado.
Una orden enviada **en marcha** aterriza donde el reloj de pared, la carga de la
máquina y la latencia del socket decidan, y esa ejecución **no se puede
repetir**. No es un defecto que se pueda arreglar: es lo que significa tener una
persona dentro del lazo [`analisis_gui.md` §9].

Lo que sí se puede hacer, y es la razón de que `T_ORDEN_HECHA` exista, es
**grabar** lo que pasó con sus instantes reales y volver a ejecutarlo después
como una secuencia absoluta, sin GUI ninguna. Un fallo encontrado a mano se
convierte así en un caso reproducible, y de ahí en una prueba de la suite, que
es la moneda de este proyecto.

**Validación.** Una orden cuya pieza no existe, cuyo mando no existe o cuyo
valor se sale del rango declarado **no se descarta en silencio**: se contesta con
`T_ORDEN_HECHA` y el `resultado` correspondiente, y en el caso del rango se
recorta y además se manda un `T_AVISO`. El silencio es lo que convierte un error
de la GUI en una tarde perdida mirando el modelo.

Las reglas exactas, desde la fase 5:

* se valida **al aplicarla**, en su instante, no al recibirla: el resultado va
  en su eco, y el eco lleva el instante real y el valor **aplicado** —el
  recortado, si se recortó—;
* el `T_AVISO` del recorte va **justo detrás de su eco**, con el mismo
  instante, nivel `N_AVISO` y origen `mcu-sim/gui`, y dice la pieza y el mando
  por su nombre, de qué lado se salió, qué se aplicó y el rango:
  *«orden fuera de rango para B1.pulsar en t = 150000000 ns: lo pedido pasa del
  maximo; se aplica 1 (rango 0 a 1)»*. Un NaN no está en ningún rango: se
  lleva al mínimo;
* un `T_ORDENES` vacío o cuyo cuerpo no es un múltiplo de 16 bytes **no se
  aplica ni a medias**: un `T_AVISO` dice cuántos bytes traía, y ninguna orden
  tiene eco, porque no hay ninguna orden que leer;
* `RES_TARDE` no puede darse con esta semántica —un instante absoluto antes de
  arrancar nunca ha pasado, y uno relativo en marcha tampoco—, pero el modelo
  lo sabe dar, y la ventana lo enseña como información;
* si la ventana se va, las órdenes **ya aceptadas se siguen aplicando** en su
  instante: el modelo hace lo que se le dijo. Sus ecos ya no van a ninguna
  parte.

**En la ventana**, el control de cada mando ordena según el tipo del mando y
su rango declarado, sin conocer la pieza: un **botón** manda el máximo al
hundirlo y el mínimo al soltarlo, una **casilla** su máximo o su mínimo, y un
**deslizador** su posición entre los dos. Cada toque es un `T_ORDENES` de una
orden con delta 0: «ahora», que antes de arrancar es t = 0.

---

## 6. Qué pasa cuando algo va mal

| Situación | Qué hace `mcu-sim` | Qué hace `mcu-sim-gui` |
| :--- | :--- | :--- |
| No hay nadie escuchando en `host:puerto` | lo dice por la salida de error y **termina con código 2**. No reintenta: si la GUI lo lanzó, la GUI estaba escuchando | — |
| La GUI no contesta a `T_HOLA` en 10 s, contesta `protocolo=0`, elige una versión que no se le ofreció o no empieza por `T_VERSION` | lo dice por la salida de error y **termina con código 2** | — |
| El modelo ofrece una `protocolo_max` sin ninguna versión común | — | contesta `protocolo=0` y cierra |
| La GUI cierra la conexión **antes** de `T_ARRANCA` | lo dice y **termina con código 2**, sin simular: ya no hay nadie que vaya a decir «arranca» | — |
| La GUI cierra la conexión en marcha | **sigue simulando** hasta agotar su ventana y termina con normalidad —si estaba en pausa o a demanda, se quita la pausa—. No se muere ni se queda colgado. Si la ventana de tiempo era **sin fin**, se para: ya no queda quien lo pare | — |
| El modelo se rinde (`muere()`) con la GUI conectada | manda `T_FIN` con `M_ERROR` y código 2 antes de irse | lo enseña |
| `mcu-sim` muere | — | lo ve por el `QProcess` y por el socket cerrado; enseña el código de salida y lo que quedara en la salida de error |
| Magia mala, versión imposible, longitud > `CUERPO_MAX` | cierra diciendo por qué | igual |
| Tipo de mensaje desconocido | se salta por longitud y sigue | igual |
| El socket no traga instantáneas | las **tira** y cuenta cuántas en `perdidas` | enseña que va por detrás |
| El socket no traga avisos | cola de 1000; si se llena, `T_FIN` con `M_ERROR`, cierra **y sigue simulando** | — |
| El socket no traga ecos de órdenes | igual que con los avisos: 1000 en cola, y luego `T_FIN` con `M_ERROR`, cierra y sigue simulando —con las órdenes ya aceptadas— | — |
| `T_SIGUE` a demanda, o `T_PASO` con otro ritmo o que no mide 8 bytes | un `T_AVISO`, y se ignora | lo enseña en la lista de avisos |
| Una orden a una pieza o un mando que no existen | eco con `RES_PIEZA` o `RES_MANDO`; no se aplica | lo pone en la lista de avisos |
| Una orden fuera de rango | la recorta, la aplica, eco con `RES_RANGO` y un `T_AVISO` detrás | enseña el aviso del modelo, sin repetirlo |
| Un `T_ORDENES` que no es un múltiplo de 16 bytes | un `T_AVISO`, y no aplica ninguna | — |
| `host` no es de bucle local | **avisa por la salida de error** y se conecta igual | — |

Y una regla general que vale para los dos lados: **el modelo nunca se bloquea
esperando a la pantalla.** El socket es no bloqueante en marcha, y la única
lectura bloqueante de todo el protocolo es la del saludo, que ocurre antes de
que exista simulación alguna que se pueda quedar parada.
