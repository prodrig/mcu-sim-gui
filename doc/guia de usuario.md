# Guía de usuario de mcu-sim-gui

*Lo necesario para usar el programa: elegir el circuito y el firmware, lanzar
la simulación, depurar con GDB y hablar con el puerto serie del MCU; y dibujar
placas y sistemas nuevos con `mcu-sim-build` (§8). Las
opciones de la línea de órdenes están en el [anexo A](#anexo-a-la-línea-de-órdenes),
y el resto de la documentación, en el [anexo B](#anexo-b-el-resto-de-la-documentación).*

---

## 1. Qué es, y qué hace falta

`mcu-sim-gui` es la ventana de **`mcu-sim`**, el simulador de
microcontroladores. Son **dos programas**:

* **`mcu-sim`** simula: el MCU, la placa y lo que lleva conectado, con tu
  firmware dentro;
* **`mcu-sim-gui`** lo lanza, lo enseña —un panel con cada pieza y una
  ilustración de las placas, con los LEDs que se encienden y los botones que
  se pulsan, y si la placa lo declara, una vista 3D— y deja tocarlo.

Hacen falta los dos. Con la ventana viene un tercero, **`mcu-sim-build`**,
para dibujar placas y sistemas nuevos en vez de escribir su XML (§8). Se
descargan de sus propias *Releases* —cada paquete
dice cómo arrancarlo en [`notas_release.md`](notas_release.md)— o se
compilan (el `README.md` de cada uno). Lo cómodo es tenerlos **uno al lado
del otro**:

```
repos/
  mcu-sim/         el simulador: src/build/mcu-sim, src/placas/, src/verif/fw/
  mcu-sim-gui/     esta ventana
```

## 2. Arrancar la ventana

```
mcu-sim-gui
```

La ventana se abre **vacía y escuchando**: espera a que un `mcu-sim` se
conecte. Lo normal es que lo lance ella misma (§3). Con `--lanza` lo lanza
nada más abrir, con lo que se usó la última vez; con `--edit` deja además
colocar las placas en la ilustración (§4.3). Todas las opciones, en el
[anexo A](#anexo-a-la-línea-de-órdenes).

**El menú *Ayuda*** lleva esta guía dentro del programa, sin necesidad de
tener el código a mano. Cada entrada abre su propia ventana, que no bloquea
la principal:

| Entrada | Qué enseña |
| :--- | :--- |
| **Guía rápida** (**F1**) | Lo justo para lanzar una simulación y trabajar con ella: los campos de la vista simplificada del diálogo, los controles, GDB y el puerto serie |
| **Guía de referencia** | Esta guía entera, con un índice a la izquierda |
| **Compilación** | De dónde se obtiene el código de los dos programas, cómo se descarga, qué hace falta y cómo se compila en Windows, Linux y macOS |
| **Acerca de** | Qué es `mcu-sim-gui`, su versión y su licencia |

Si la ventana sabe dónde está `mcu-sim` —el **Ejecutable** del diálogo de
lanzamiento existe—, aparecen cinco entradas más, entre *Compilación* y
*Acerca de*. Lo que enseñan sale del propio `mcu-sim`, así que corresponde
siempre al que se va a lanzar:

| Entrada | Qué enseña |
| :--- | :--- |
| **mcu-sim guía** | Sus opciones, en una tabla por grupo con lo que hace cada una (`--argumentos`), y debajo su `--help` entero |
| **mcu-sim sistemas** y **mcu-sim placas** | Los sistemas o las placas de las **carpetas de búsqueda** (§3.1) y de la carpeta `placas/` de `mcu-sim`. Al elegir uno: su nombre, sus MCUs, sus piezas por tipo —en un sistema, sus placas y sus hilos—, el comentario de cabecera del XML y, debajo, su dibujo. Uno tapado por otro del mismo nombre en una carpeta anterior lo dice |
| **mcu-sim piezas** | Las piezas que `mcu-sim` sabe construir (las que exporta con `--exporta-piezas`). Al elegir una: lo que dice `mcu-sim --help TIPO` —sus terminales, sus atributos y lo que hace— y su dibujo, de la carpeta `biblioteca/piezas` de `mcu-sim` |
| **mcu-sim acerca de** | Qué es `mcu-sim`, su versión (`--version`) y de dónde es su código |

Las listas tienen un filtro arriba. El menú se rehace cada vez que se abre:
si se cambia el ejecutable en el diálogo, la próxima vez ya sale con él.

## 3. Lanzar una simulación

*Simulación ▸ Lanzar mcu-sim...* (**Ctrl+L**) abre el diálogo de lanzamiento.
Arriba dice de dónde salen los valores: el fichero de configuración que se
leyó o, la primera vez, que no había ninguno y dónde se guardará. **Al
lanzar se guarda todo**, y la próxima vez el diálogo sale relleno.

| Campo | Qué poner |
| :--- | :--- |
| **Ejecutable** | La ruta de `mcu-sim` (`mcu-sim.exe` en Windows): `../mcu-sim/src/build/mcu-sim`, por ejemplo. En cuanto se dice, el diálogo le pide sus opciones y se rellena con ellas |
| **Directorio** | Desde dónde se lanza: el `src/` de `mcu-sim`, donde están `placas/` y `verif/`. **La placa y el firmware se buscan aquí** |
| **placa** | El circuito (§3.1) |
| **`--gdb-dap`**, **`--port`**, **`--serie`** | El servidor de GDB directo al núcleo y su puerto (§5), y adónde da cada puente serie (§6) |
| **firmware** *(avanzado)* | Lo que se carga en la Flash (§3.2) |
| **contenido** de cada memoria *(avanzado)* | El fichero de donde se carga y donde se guarda lo que guarda cada memoria no volátil (§3.3) |
| las demás *(avanzado)* | Las otras opciones de `mcu-sim`: `--gdb`, `--ms`, `--mcu`... Cada una explica lo que hace al pasar el ratón por encima. La lista entera, en el [anexo A.2](#a2-las-opciones-de-mcu-sim-en-el-diálogo) |
| **A mano** | Cualquier otro argumento, tal cual, para lo que el diálogo no ofrezca |

**Dos vistas.** El diálogo se abre en la **simplificada**, con lo que se
cambia casi siempre: **Ejecutable**, **Directorio**, **placa**, la casilla
**`--gdb-dap`** —la conexión de GDB más rápida (§5)—, **`--port`**,
**`--serie`** y **A mano**. El botón **Avanzado**, junto a «Lanzar», enseña
todas las demás —el firmware, el contenido de las memorias, `--ms`, `--mcu`,
las otras banderas...— y pasa a llamarse **Simplificado**, que vuelve a la
corta. **Lo que se oculta no se borra**: conserva su valor, se guarda en la
configuración y cuenta igual al lanzar, como se ve en la línea de órdenes de
abajo. Cada vez que se abre, el diálogo sale en la simplificada.

Debajo de todo se ve **la línea de órdenes que va a salir**. «Lanzar» la
ejecuta; abajo, en la pestaña **mcu-sim**, sale todo lo que el simulador
escribe —el arranque, los avisos, un error si algo no le gusta—.

*Simulación ▸ Lanzar otra vez* (**Ctrl+R**) repite el último lanzamiento sin
diálogo, y *Detener mcu-sim* lo para: primero le pide que termine, como
**Parar**, para que guarde sus memorias (§3.3), y si en tres segundos no lo ha
hecho, lo mata.

### 3.1 Elegir el circuito

El circuito es un **fichero XML**: o una **placa** —un MCU con lo que lleva
soldado— o un **sistema** —varias placas enchufadas o cableadas—. Los de
ejemplo están en `placas/` de `mcu-sim`:

| Fichero | Qué es | Firmware de ejemplo |
| :--- | :--- | :--- |
| `discovery_min.xml` | Una Discovery del STM32F407 mínima: sus cuatro LEDs y sus botones | `verif/fw/blinky/blinky.bin` |
| `nucleo_f446re.xml` | La NUCLEO-F446RE: LED, botón y el puerto serie del ST-LINK (§6) | el tuyo |
| `nucleo_f446re_vcp.xml` | La Nucleo para probar el puerto serie (§6) | `verif/fw/vcp_demo/vcp_demo.bin` |
| `nucleo_f446re_tft.xml` | La Nucleo con una pantalla TFT de 1,8" | el que dice el XML |
| `nucleo_f446re_servo.xml` | La Nucleo con un servo, un encoder rotativo y la pantalla | el que dice el XML |
| `nucleo_f446re_barra8ac_azul.xml` | La Nucleo con una barra de 8 LEDs y un adaptador USB-serie | el que dice el XML |
| `nucleo_y_shield.xml` | La Nucleo con un shield de LEDs enchufado | el que dice el XML |
| `stm32f3discovery.xml` | La STM32F3DISCOVERY (revisión E): la rosa de ocho LED, B1 y B2, el puerto serie del ST-LINK, y el giróscopo y la brújula con acelerómetro, que se mueven con los mandos de su **postura** (abajo) | `verif/fw/stm32f3/ejemplos_s4/BSP.bin`, el ejemplo de ST |
| `stm32f3discovery_d.xml` | La misma, de la revisión D: otros sensores, el mismo firmware | el mismo |
| `dos_f3discovery.xml` | Dos F3DISCOVERY cableadas, para los ejemplos de ST de dos placas | el que dice el XML |
| `stm32f3discovery_boot0.xml` | La F3DISCOVERY con BOOT0 a VDD —arranca el cargador de sistema— y un adaptador FT232RL en la USART1, para `stm32flash` | ninguno: se carga por el cargador |
| `msp_exp432p401r.xml` | La LaunchPad MSP-EXP432P401R de Texas Instruments | `verif/fw/msp432p4/p4_demo/p4_demo.out`, el ELF de Code Composer Studio |
| `msp_exp430g2et.xml`, `msp_exp430f5529lp.xml`, `msp_exp430fr2311.xml`, `msp_exp430fr2355.xml`, `msp_exp430fr2433.xml`, `lp_msp430fr2476.xml`, `msp_exp430fr4133.xml`, `msp_exp430fr5969.xml`, `msp_exp430fr5994.xml` y `msp_exp430fr6989.xml` | Las diez LaunchPad de MSP430 de TI, cada una con su dibujo. El vidrio LCD de la FR4133 y de la FR6989 se ve dentro del dibujo, como una pantalla; los puentes del bloque de la eZ-FET (J101) son casillas que se quitan en marcha; y la pieza `u0.CPU` dice si la CPU duerme en un modo de bajo consumo (`lpm`) o la tiene parada el depurador (`depurador`), que no es lo mismo | la demo de fábrica de cada una, en `verif/fw/` de mcu-sim |
| `esp32c3_supermini.xml` | La ESP32-C3 SuperMini: el LED azul de GPIO8, BOOT y RESET, y sus dos tiras de ocho | `verif/fw/esp32c3/blinky.elf`, o una compilación de ESP-IDF por su `flash_args` |
| `esp32c3_devkitm1.xml` | La ESP32-C3-DevKitM-1 de Espressif: el LED RGB direccionable, el puente USB-UART con su auto-reset (esptool por RFC 2217) y las tiras J1 y J3 | una compilación de ESP-IDF por su `flash_args` |
| `esp32c6_devkitc1.xml` | La ESP32-C6-DevKitC-1 de Espressif: sus dos USB (el puente USB-UART y el USB-Serial-JTAG del chip), el LED RGB y las tiras J1 y J3 | una compilación de ESP-IDF por su `flash_args` |
| `esp32c3_y_f407.xml` | Un ESP32-C3 y un STM32F407 hablando por UART: dos arquitecturas en la misma placa | el que dice el XML |
| `msp_exp432p401r_edumkii.xml` y `msp_exp432e401y_edumkii.xml` | Las LaunchPad del MSP432P401R y del MSP432E401Y con la BoosterPack EDUMKII: joystick, pantalla, RGB, zumbador... | el que dice el XML |
| `nucleo_f446re_encoder_lcd_servo_2xmcc.xml` | La Nucleo con el servo, el encoder y la pantalla, y además un L298N con dos motorreductores con su encoder y una fuente de laboratorio, que enseña en su display lo que gastan | el que dice el XML |
| `cnc_3020.xml` | **La fresadora CNC 3020** entera: la Nucleo, la CNC Shield, tres drivers A4988, los motores, los husillos, los carros, el cabezal y la pieza (abajo) | el que dice el XML: `verif/fw/cnc/cnc.bin` |
| `nucleo_ihm07m1_db42.xml` | La Nucleo con la X-NUCLEO-IHM07M1 y un motor BLDC: seis pasos, senoidal o FOC, mandados por el puerto serie | el que dice el XML |
| `eje_canopen.xml` | Un eje de fresadora con su controlador por CANopen, y la Nucleo de maestro | el que dice el XML |

**La postura de la STM32F3DISCOVERY.** La pieza `MOV` es, en el dibujo, la
aguja de rumbo que hay entre U5 y U3 —gira con el rumbo: marca hacia dónde
apunta el borde norte de la placa, el de LD3—, y en el panel lleva tres
deslizadores: **alabeo** (el borde de LD7 hacia abajo), **cabeceo** (el borde
de LD3 hacia arriba) y **rumbo** (hacia dónde mira la placa). Debajo, el mando
de **inclinación**: un círculo con un punto que se arrastra hacia el lado que
baja —a la derecha, el este; arriba, el norte—, con el borde a 90 grados; el
doble clic deja la placa plana. No es un mando nuevo: mueve los deslizadores de
alabeo y cabeceo, y son ellos los que ordenan. Un clic en la aguja abre los tres
deslizadores encima del dibujo. Al moverlos la placa se inclina o gira hasta ahí, a 90 grados
por segundo, y eso es lo que leen el acelerómetro —la gravedad—, la brújula
—el norte— y el giróscopo —mientras gira, y solo mientras gira—. Con el
ejemplo `BSP` de ST: B1 cuando acabe la vuelta de la rosa y, al inclinar la
placa, se enciende el LED del lado que baja; B1 dos veces más, lo mismo con el
giróscopo, mientras se mueve.

**La fresadora 3020** se maneja con **G-code por su puerto serie** (§6): el
firmware de ejemplo habla como un GRBL, así que vale un terminal o un
programa como Candle, UGS o CNCjs. Por ejemplo:
* `$H` lleva los ejes a casa;
* `G0 X50 Y30` va ahí en rápido, y `G1 X80 F600`, a 600 mm/min;
* `M3 S1000` enciende el cabezal y `M5` lo apaga;
* `?` dice el estado.

En la ilustración se ve en planta y en alzado, con los carros que se mueven,
las cotas en sus displays y lo que la fresa va quitando de la pieza; y en tres
dimensiones, en la vista 3D (§4.4). Lo que entiende el firmware, al principio
de `verif/fw/cnc/main.c` de `mcu-sim`.

Para un montaje propio se copia uno parecido y se cambia: el formato está en
`doc/parts.md` de `mcu-sim` ([anexo B](#anexo-b-el-resto-de-la-documentación)).

**Un catálogo propio: las carpetas de búsqueda.** *Simulación ▸ Carpetas de
búsqueda…* guarda una **lista ordenada de carpetas** en las que se buscan las
placas y los sistemas que se nombran **sin ruta**: la placa que se lanza
(`nucleo_f446re_tft`, con o sin `.xml`) y el `fichero=` de cada `<placa>` de un
sistema. Así, un sistema de una carpeta propia puede usar las placas de
`mcu-sim` —o las de otro catálogo— por su nombre:

```xml
<sistema nombre="mi-montaje">
  <placa id="N" fichero="nucleo_f446re.xml"/>     <!-- sin ruta: se busca -->
  <placa id="T" fichero="tft_128x160.xml"/>
</sistema>
```

Se busca **primero junto al sistema** (para la placa que se lanza, en el
directorio de trabajo), como siempre, y luego **en cada carpeta, en el orden
de la lista**: si dos carpetas tienen un fichero con el mismo nombre, vale el
de la primera. En el diálogo se **añaden**, se **modifican**, se **suben**, se
**bajan** (o se arrastran) y se **quitan**; debajo sale el **catálogo** que
resulta —cada placa y cada sistema de esas carpetas, con su nombre— y en gris
los que otro del mismo nombre, en una carpeta anterior, tapa. Junto al campo de
la placa, en el diálogo de lanzamiento, **«Catálogo…»** abre lo mismo para
elegir una: se escribe solo su nombre si así se encuentra, y si no, su ruta.

La lista va en la configuración (`busqueda.carpetas`); sin ella, la carpeta
`placas/` de `mcu-sim`, si está junto a su ejecutable. La ventana se la pasa a
`mcu-sim` como `--buscar CARPETA`, una por carpeta y en su orden (`mcu-sim`
también las lee de la variable de entorno `MCU_SIM_BUSCAR`); mcu-sim-build
tiene la suya (§8.3). Lo que no se busca: el firmware, el contenido de las
memorias y los dibujos siguen siendo rutas (relativas al directorio de
trabajo, o a la placa).

### 3.2 El firmware

Es **la imagen binaria** que el compilador genera para el chip: un `.bin`
—o un Intel HEX, `.hex`— que se carga a partir del principio de la Flash
(0x08000000 en un STM32). También valen el **ELF** que deja el IDE —el `.out`
de Code Composer Studio, el `.elf` de STM32CubeIDE—, que dice él mismo dónde
va cada cosa, y el TI-TXT (`.txt`) de las herramientas de TI. En STM32CubeIDE se genera solo con *Project ▸ Properties ▸
C/C++ Build ▸ Settings ▸ MCU Post build outputs ▸ Convert to binary file*, y
sale junto al `.elf`, en `Debug/`.

El campo **firmware** depende de los MCUs que lleve el circuito; el diálogo
se lo pregunta a `mcu-sim` al escribir la placa:

* **Con un MCU**, la fila dice de cuál es —«firmware de N/u0 (STM32F446RE)»—
  y enseña en gris el que trae el XML, si trae uno. **Vacía, se usa ese.** Al
  lado, la casilla **«sin firmware»** lo lanza sin ninguno, aunque el XML lo
  diga: el núcleo se queda parado sin hacer nada, que es lo que se quiere
  cuando el firmware lo va a cargar el depurador (§5).
* **Con varios MCUs**, una fila **por cada uno**, con lo mismo.

Las rutas son relativas al **Directorio**; el botón «…» las pone así solo.

### 3.3 Lo que guardan las memorias no volátiles

La Flash de un MCU, la EEPROM del MSP432E4, una EEPROM I2C (`I2cEeprom`), una
tarjeta SD (`SdCard`) o una NAND (`ExtNand`) guardan lo que tienen aunque se
quite la alimentación. Para que eso pase también **de una simulación a la
siguiente**, cada una puede tener un fichero **`contenido`**, en **Intel
HEX** (`.hex`): se carga al arrancar y se escribe al acabar. Si el fichero aún
no existe, la memoria arranca como siempre y el fichero se crea al acabar.
Sin fichero, la memoria se pierde al acabar, como siempre.

El diálogo le pregunta a `mcu-sim` qué memorias no volátiles lleva el circuito
y pone, bajo **«El contenido de cada memoria no volátil»**, una fila por cada
una —«N/u0 (STM32F446RE): Flash, OTP y bytes de opcion», «N/U5 (I2cEeprom):
EEPROM de 64 bytes»—,
con su fichero y su botón «…», que deja escribir el nombre de uno que todavía
no existe. **Vacía, se usa el que diga el XML** —el atributo `contenido` del
`<mcu>` o del `<componente>`, y si el sistema lo dice, el del sistema—, que sale
en gris de muestra. **Lo que se ponga aquí manda sobre los dos.**

Con la Flash de un MCU, primero se carga el contenido y **después el
firmware encima**: lo que el programa haya guardado en otras páginas se
conserva. Si no hay firmware, el MCU arranca con lo que traiga el contenido.

Con la memoria de un MCU va todo lo que guarda: en los STM32, también sus
bytes de opción, y en el F4 su OTP; en el MSP432P401R, la Flash de
información con su TLV y su BSL; en el MSP432E401Y, la EEPROM y los registros
que el firmware fija (BOOTCFG, USER_REG, FMPRE y FMPPE). Lo que sigue como de
fábrica no se escribe en el fichero. Si un STM32 queda con la lectura
protegida (RDP en el nivel 1 o 2), la opción `--restore-rdp` del diálogo
la devuelve a la de fábrica al arrancar. Y si un F4 tiene su OTP gastada
—bloques programados o bloqueados—, la opción `--restore-otp` la deja de
fábrica, todo a 0xFF, justo después de cargar su contenido: el chip de verdad
no la borra nunca, así que solo vale con un fichero de contenido (`mcu-sim`,
`doc/parts.md` §2.7).

El contenido **solo se guarda si la simulación acaba bien**: con **Parar**,
con su `--ms`, cerrando la ventana o con *Detener mcu-sim*. Si el proceso
muere de golpe —matado desde fuera—, el fichero se queda como estaba.

## 4. Durante la simulación

Cuando `mcu-sim` se conecta, la ventana **se construye sola** con lo que le
manda: un recuadro por pieza en el **panel** y, si las placas traen dibujo,
la **ilustración**. Nada se mueve hasta pulsar **Arrancar**.

### 4.1 Los controles

| Control | Qué hace |
| :--- | :--- |
| **Ritmo** (antes de arrancar) | *tiempo real*: un segundo simulado por segundo de reloj, el de trabajar; *a la mitad*; *libre*: todo lo deprisa que se pueda; *a demanda*: arranca en pausa y solo avanza con *Paso* |
| **Arrancar** | Empieza la simulación. Lo tocado antes —un botón pulsado— se aplica en t = 0 |
| **Pausa / Sigue** | Para el tiempo simulado y lo reanuda |
| **Paso** | En pausa, avanza los milisegundos de al lado —con cualquier ritmo: a demanda con `T_PASO`, con los demás con `T_AVANZA`— y vuelve a la pausa |
| **Parar** | Termina la simulación |

Arriba van **los dos relojes**, el simulado y el de pared. Abajo, la pestaña
**Avisos** —primero, la versión de `mcu-sim-gui` y la del `mcu-sim` que se
ha conectado; luego los de la placa antes de arrancar, y los del modelo: una
sobrecorriente, una orden que no se pudo aplicar—, la pestaña **mcu-sim** y
una por cada puente serie en memoria (§6.1).

### 4.2 El panel

Una caja por pieza, con lo que deja ver —un LED encendido, una corriente en
mA, una alarma en rojo— y lo que deja tocar: un **botón** se pulsa con el
ratón y, con el «switch» de al lado, se queda hundido hasta volver a tocarlo;
un **encoder** gira; un pulsador **rebota** como uno de verdad, y su rebote se
ajusta en marcha. *Vista ▸ Siempre encima* (**Ctrl+T**) deja la ventana a la
vista mientras se trabaja en el IDE.

### 4.3 La ilustración

*Vista ▸ Ilustración* (**Ctrl+I**) la abre en **su propia ventana**: cada
placa con su dibujo, y sobre él lo que pasa:
* los LEDs que brillan y los botones que se hunden al pulsarlos;
* el mando del encoder, que gira con la rueda del ratón, y el aspa del servo;
* la imagen de la pantalla;
* los displays de los aparatos —lo que gasta la fuente de laboratorio, las
  cotas de la fresadora—, escritos dentro;
* los carros de la fresadora, que se mueven, y la pieza, con lo mecanizado;
* en un chip lógico de la serie 7400 —`placas/logica/74hc00.xml` de
  `mcu-sim`, o el banco `placas/logica_banco.xml`—, el **nivel de cada
  patilla** sobre su hilo: **1** en verde, **0** en azul, **X** en rojo
  (indeterminado: una entrada al aire o entre VIL y VIH), **Z** en gris
  (suelta: deshabilitada o sin alimentación) y **≈** en ámbar (ha cambiado
  más de una vez en el último 1/60 s: un reloj). La leyenda sale arriba.

Ctrl+rueda acerca o aleja, y «Ajustar» vuelve a enseñarlo todo.

En un sistema, las **líneas entre placas** —un conector enchufado, un
hilo— nacen escondidas: el botón **«Conexiones»** de cada placa enseña las
suyas, y **«Todas las conexiones»**, las de todas. Cada hilo va de su color:
negro la masa, rojo la alimentación. Un hilo que llega a un pin dibujado
acaba en un círculo donde se enchufa el cable: en el centro del pin si sale
hacia arriba, y en su codo —el pad, donde entra en la placa— si es acodado y
sale por el borde, como los del FT232RL.

**Colocar las placas** —moverlas, girarlas, escalarlas, el tamaño del
lienzo, llevar las líneas en tramos rectos, guardarlo en el XML— y **abrir
otro dibujo** para una placa solo se puede con la ventana arrancada con
**`--edit`**: entonces aparece el botón **«Edición»**, y lo colocado se
recuerda la próxima vez. Sin `--edit`, la ilustración solo se mira. Cómo se
edita, en `analisis_disposicion_ilustracion.md`
([anexo B](#anexo-b-el-resto-de-la-documentación)).

### 4.4 La vista 3D

Una placa que declara su forma en tres dimensiones —la fresadora 3020 de
`mcu-sim`, `placas/cnc_3020.xml`— enciende *Vista ▸ Vista 3D* (**Ctrl+3**),
que la abre en **su propia ventana**:
* la máquina en cajas y cilindros, con los carros que se mueven y los
  husillos que giran;
* la pieza como una superficie, con lo que la fresa va comiendo, del mismo
  color que en la ilustración.

La cámara se mueve con el ratón:
* arrastrar gira alrededor de adonde se mira;
* la rueda acerca y aleja;
* arrastrar con el botón derecho desplaza.

**«Vista inicial»** vuelve a donde dice la placa. Las alturas de la pieza solo
se piden con la ventana abierta: cerrada, no cuestan nada.

La vista 3D usa **Qt Quick 3D**, y la ventana puede compilarse sin ella
(`MCU_SIM_GUI_3D=OFF`, en el `README.md`): entonces la ventana 3D dice que esa
compilación no la lleva. Dibujarla depende de la tarjeta gráfica de cada
máquina —OpenGL en Linux, Direct3D 11 en Windows, Metal en macOS—: en una sin
nada de eso, la ventana 3D se queda en blanco o, con el Qt 6.4 de Linux, el
programa puede cerrarse al abrirla.

Los paquetes de las *Releases* la llevan, en las tres plataformas, con todo
lo que necesita dentro. `mcu-sim-gui --comprueba-3d` dice si se puede cargar
y de dónde saca sus módulos de QML: es lo primero que mirar si la ventana 3D
dice que no puede cargar su escena.

### 4.5 El analizador lógico

La pestaña **«Analizador»**, abajo junto a *Avisos* y *mcu-sim*, enseña **cada
cambio** de unas señales elegidas, en su instante exacto —no una muestra por
fotograma, como el panel—: para ver un protocolo, medir un PWM o un rebote.

![La pestaña «Analizador» con placas/sondas_demo.xml: un reloj de 100 kHz, el contador que lo divide, el reset que se descarga a escalones y la tensión del condensador, que llega como su curva](img/analizador.png)

**Las sondas** se escriben arriba, como la `--sonda` de `mcu-sim`, y el
autocompletado ofrece las de la placa:
* un **nodo**: `PA5`, o `N/u0.PA5` en un sistema; digital por omisión, con el
  umbral a 1,65 V;
* lo que deja ver una **pieza**: `LD1.encendido`, `C1.tension`;
* detrás, si se quiere, `:digital` o `:analogica`, y el umbral de una digital
  —`PA5:digital:2.5`— o la **banda muerta** de una analógica, lo que se mueve
  menos no se manda —`C1.tension:analogica:0.01`—.

**«Añadir»** y **«Quitar»** (la elegida en las ondas, con un clic en su
nombre). O **con el botón derecho en la ilustración**: sobre una pieza o una
patilla dibujada, el menú trae, en «Sondas del analizador», las que hay en ese
punto —lo que deja ver la pieza (`B1.pulsado`) y el nodo de la patilla
(`PA4`)—, detrás de los mandos si los tiene. Un clic en una la elige y le pone
un **tick** a su izquierda; otro clic sobre ella la quita, y el tick se va. El
menú sigue abierto para verlo, y se cierra con Esc o con un clic fuera. Lo
que se elige ahí sale en la pestaña, y lo que se quita en la pestaña, sin tick
en el menú.

![El menú del botón derecho sobre un botón: sus mandos y, debajo, su sonda elegida con el tick](img/menu_sondas.png)

La lista se recuerda por placa, en la configuración de la ventana
(`analizador.sondas`), y también los decodificadores y el disparo
(`analizador.decodificadores` y `analizador.disparos`). **Una placa puede
traerlos puestos** en su XML, en un `<analizador>` (`doc/parts.md` §2.9 de
`mcu-sim`): si la ventana no tiene nada guardado para ella, se abre con lo que
trae —`placas/sondas_demo.xml` llega con sus cinco sondas y un disparo en la
subida de `qd`; `placas/protocolos_f407.xml`, con sus seis sondas y los tres
decodificadores—. En cuanto se cambia algo, se guarda lo propio; el botón
**«Los de la placa»** (en la fila de los decodificadores, encendido si la placa
trae un `<analizador>`) lo olvida y vuelve a lo de la placa.
**Antes de arrancar se piden solas**, y graban desde el primer instante; con la simulación en marcha, al pulsar
**«Capturar»** —lo de antes se olvida—. El modo dice qué pasa si la ventana no
da abasto: **con huecos**, el modelo tira lo que no cabe y el hueco sale rayado;
**completa**, la simulación espera a la ventana.

**Las ondas**: una digital, alta o baja, y la Z —un nodo al aire— en medio, en
amarillo; donde hay más de un cambio por píxel, una barra llena. Una analógica,
con su escala, como en un osciloscopio: en cada columna de píxeles, del mínimo
al máximo de lo que cae en ella —lo que oscila más deprisa de lo que se ve
sale como una banda, no como un punto suelto—; la tensión de un condensador
llega como su curva, no como sus escalones. Con el ratón:
* la **rueda** acerca y aleja alrededor del puntero; **arrastrar** desplaza;
* un **clic** pone el cursor **A**, y **Mayúsculas+clic** (o el botón derecho)
  el **B**; cerca de un flanco, se pegan a él;
* **«Ajustar»** enseña todo; con **«Seguir»**, lo último a la derecha.

**El disparo**, en su fila, encima de las ondas. **Sin disparo**, la vista
sigue lo último. Con él, se queda quieta alrededor del instante que lo
cumple, marcado con una **línea naranja** y una **T** en el eje:
* **Flanco**: una digital que **sube**, **baja** o cualquiera de las dos; en
  una analógica, que cruza el **nivel** —en su curva, al picosegundo, no en el
  registro de al lado—, y el nivel sale punteado en su fila;
* **Nivel**: que la sonda esté **por encima** o **por debajo** del nivel (una
  digital, alta o baja); si ya lo está, dispara enseguida;
* **Patrón**: varias digitales a la vez, `ck=1 rst=0 dir=X` —X, o no
  nombrarla, es que no importa—; dispara cuando empieza a cumplirse.

El **retardo** (**dly**), en el campo de al lado: el disparo se hace
efectivo ese tiempo después de cumplirse la condición —`1ms`, `250us`,
`40ns`; vacío o `0`, enseguida—. En un patrón también se puede escribir
dentro: `rst=1 dly=1ms` dispara 1 ms después de que `rst` llegue a 1, y ese
dly manda sobre el del campo. La vista se pone alrededor del disparo
efectivo; la condición sale con una línea naranja **a trazos**, unida al
disparo abajo con lo que dura el retardo, y lo que se cumpla entre medias no
cuenta como otra condición. Si lo capturado aún no llega al final del
retardo, espera.

![El patrón rst=1 con dly=1ms: la condición en 2 ms y el disparo en 3 ms](img/analizador_dly.png)

El **modo**: **único**, el primer disparo después de armarlo, y se para;
**normal**, cada adquisición completa —el disparo y lo de después hasta llenar
la vista—, y sin disparo se queda la última; **automático**, como el normal,
pero si pasa una vista entera sin disparo enseña lo último. **«% antes»** es
la parte de la vista antes del disparo (la mitad, si no se cambia); el ancho,
el de la vista, con la rueda. **«En marcha»** busca; **«Parado»** deja la
vista quieta. Cambiar algo del disparo lo arma otra vez, desde lo último que
ha llegado; debajo dice dónde disparó y cuántos ha encontrado.

**«Parar la simulación»**: con la casilla marcada, el disparo va también al
modelo, que se pone **en pausa** en el disparo efectivo —con su dly—, en su
mismo picosegundo: lo capturado acaba justo ahí, y la línea de abajo dice
«simulación parada en …» (con la condición, si hay retardo). Es de un disparo:
«Sigue» continúa sin volver a parar, y **«En marcha»** lo vuelve a armar.
Para avanzar desde la pausa un tiempo exacto está **«Paso»** de la barra, que
ahora vale con cualquier ritmo, no solo a demanda. Si el disparo usa una sonda
que no se captura, lo dice y no arma nada.

![El modelo parado en el patrón qa=1 qd=1 con dly=7us: lo capturado acaba en el disparo](img/analizador_parada.png)

![El disparo en la subida de qd, en modo normal, con la mitad de la vista antes](img/analizador_disparo.png)

**Las medidas**, abajo: los cursores, Δt y 1/Δt, y de la sonda elegida —entre
los cursores, o en lo que se ve— los flancos, el periodo, la frecuencia, el
ciclo de trabajo y los pulsos más corto y más largo. **«Exportar VCD…»** lo
guarda para GTKWave, Surfer o PulseView, con fin de línea LF en todos los
sistemas (como el `--vcd` de `mcu-sim`: el mismo fichero en Windows). Lo guardado ocupa como mucho 64 MB
(`analizador.mb` en la configuración); pasado eso, se olvida lo más viejo.

**Los decodificadores** leen UART, SPI e I²C sobre las sondas digitales y
ponen cada byte en una fila propia, debajo de las ondas. Se escriben en la
línea **«Decodificar»** y se añaden con el botón o con Intro:

| Escribe | Qué lee |
| :--- | :--- |
| `uart rx=PA2 baud=115200 8N1` | Una línea UART: reposo alto, cada bit en su mitad. El formato, `8N1`, `7E1`, `8O2`... (de 5 a 9 bits, paridad N/E/O, 1 o 2 de parada); `inv` si la línea está invertida, `msb` si va primero el bit más alto |
| `spi sclk=PA5 mosi=PA7 miso=PA6 cs=PA4 modo=0` | SPI: el reloj y MOSI y/o MISO, cada uno en su fila; `cs` es opcional (activo bajo; `csalto` si no). `modo` de 0 a 3 (CPOL y CPHA), `bits=8`, `lsb` |
| `i2c scl=PB6 sda=PB7` | I²C: START (S), START repetido (Sr) y STOP (P) como marcas; la dirección de 7 bits con su R/W, en morado; cada byte con su ACK (A) o NACK (N) |

Detrás de cualquiera, `ver=hex` (lo de siempre), `ascii`, `dec` o `bin` dice
cómo se escribe cada byte. Las sondas que use y no estén en la lista se
añaden solas: hay que capturarlas («Capturar», o se piden solas al arrancar).
Cada byte es una caja con su valor si cabe; **roja** si algo no cuadra —la
paridad, un bit de parada a 0 (error de trama), un NACK—; y donde hay más
bytes que píxeles, una barra. Un clic en el nombre de la fila la elige: las
medidas de abajo dicen entonces cuántas tramas hay en lo que se ve (o entre los
cursores) y sus valores, y en un UART con errores, los baudios que dicen sus
pulsos («¿baud=9600?»). Los cursores se pegan al principio y al final de una
trama. **«Quitar»** con la fila de un decodificador elegida lo quita; y
**«Exportar tramas…»** las guarda todas en CSV (fila, instantes, tipo, valor,
texto, error), también con LF. Se recuerdan por placa, como las sondas
(`analizador.decodificadores`).

`placas/protocolos_f407.xml` de `mcu-sim` tiene los tres a la vista, con el
firmware que se elija: `vcp_demo` (UART en PA2), `spi_demo` (SPI en PA5, PA7 y
PA6) o `i2c_demo` (I²C en PB6 y PB7, con una EEPROM).

**Encima de un decodificador, otro.** Cada decodificador se queda con un
**id** —`uart1`, `spi1`, `i2c1`…, el que se escriba con `id=` o uno que pone la
ventana— que sale en el nombre de su fila; y un decodificador **de segundo
nivel** lee los bytes de otro, nombrado con `de=`, y saca **mensajes**: cada
uno una caja con sus **campos** dentro, cada campo bajo los bytes que lo
forman (si no caben, el título del mensaje):

| Escribe | Qué lee |
| :--- | :--- |
| `modbus de=uart1` | Modbus RTU: cada trama, separada por un silencio de 2,5 caracteres (`gap=3.5` para otro), con el esclavo, la función con su nombre, sus parámetros —petición, en azul; respuesta, en ámbar—, las excepciones y el **CRC**, comprobado: «@1 03 Leer registros: 0x006B ×3» |
| `registros de=spi1 dc=PC7` | Las órdenes de un controlador con línea D/C: cada byte con D/C a 0 es una orden y los que siguen, sus datos: «W 0x2A ← 00 00 00 7F» |
| `registros de=spi1` | Un sensor SPI: cada selección de CS es un acceso; el primer byte, el registro, con el bit 7 para leer (`rw=no` si no; `inc=bit6` si el 6 es el autoincremento); los valores por MOSI al escribir y por MISO al leer: «R 0x0F → 33» |
| `registros de=i2c1` | Un dispositivo I²C: la dirección, el registro y los datos, escritos o leídos tras el START repetido: «@0x3C R 0x75 → 9A» |
| `st7735 de=registros1` | El controlador de pantallas TFT **ST7735S**: cada orden con su nombre y lo que dice —«SLPOUT», «COLMOD 16 bits por pixel», «MADCTL 0x60: MX MV RGB», «CASET x 0–127»—, y en cada RAMWR, cuántos píxeles, en qué ventana y de qué color, siguiendo el estado del chip; las lecturas como RDDID, con su ID |

En los de registros, `valor=16` junta los valores de dos en dos (`le` si van
al revés). Hay que añadir antes el de abajo; al quitarlo se van los que leen
de él. Un mensaje que aún puede cambiar —una trama Modbus sin su silencio,
un acceso sin soltar CS— se ve con **borde discontinuo**; uno con error, en
**rojo**. Con la fila elegida, las medidas dicen los títulos de los mensajes
que se ven, o el mensaje entero si se ve uno solo; los cursores se pegan a
los bordes de los mensajes y de los campos; y «Exportar tramas…» pone una
línea por mensaje.

`placas/nucleo_f446re_tft.xml` de `mcu-sim` trae puestos los tres niveles
sobre el SPI de su pantalla —`spi`, `registros` con la D/C y `st7735`—: al
arrancar se ve cómo `tft_demo` lee el ID del chip, lo despierta, elige 16 bits
por píxel y lo gira, y cada rectángulo que dibuja.

![La USART2 de vcp_demo, decodificada en ASCII: «vcp_demo listo»](img/analizador_uart.png)

![El SPI de spi_demo: «SPI-CMSI» por MOSI, y cada byte negado por MISO](img/analizador_spi.png)

![El I²C de i2c_demo: START, la EEPROM 0x50 W, el puntero 0x28 y «I2C!», STOP y la relectura](img/analizador_i2c.png)

## 5. Depurar con GDB o con STM32CubeIDE

`mcu-sim` lleva dentro **un servidor de GDB**: el depurador se conecta a él
como a una sonda ST-LINK, y se pone puntos de ruptura, se ejecuta paso a
paso, se miran variables y se carga el programa con `load`.

1. **En el diálogo**, marca **`--gdb`** —el depurador habla con el núcleo por
   los pines SWD, como una sonda de verdad— o **`--gdb-dap`** —directo al
   núcleo, **mucho más rápido** paso a paso—. **`--port`** es el puerto, 3333
   si no se dice. Si el IDE va a cargar el programa, marca **«sin firmware»**
   en el firmware (§3.2).
2. **Lanzar** y, con el ritmo *tiempo real*, **Arrancar**. En la pestaña
   **mcu-sim** sale `[gdb] escuchando en localhost:3333` —`[gdb-dap]` con
   `--gdb-dap`—.
3. **Conectar el depurador** a `localhost:3333`:
   * con `arm-none-eabi-gdb`: `target extended-remote localhost:3333`,
     `monitor reset`, `monitor halt`, `load`, `break main`, `continue`;
   * con **STM32CubeIDE**: una configuración **GDB Hardware Debugging** —no
     la de ST-LINK—, con *Generic TCP/IP*, `localhost` y `3333`. En `mcu-sim`
     hay una lista para importar, `src/cubeide/simulador.launch`, y su
     `README.md` explica cada casilla y los errores típicos.

**El servidor de GDB vive en el tiempo simulado.** Antes de *Arrancar*, o con
la ventana en *Pausa*, el depurador no recibe respuesta: arranca y no pauses
desde la ventana mientras depuras —la pausa la hace el depurador—.

**Con el núcleo parado, ¿sigue el tiempo?** Por omisión sí, como en una placa:
con el núcleo parado en un punto de ruptura los periféricos siguen —un
temporizador cuenta, la UART recibe, un perro guardián avanza (los servidores
de GDB hacen con él lo mismo que OpenOCD con ese chip)—, y mientras haya un
depurador conectado el modelo no va más deprisa que el reloj de pared. Si
prefieres que **todo se detenga** mientras el núcleo está parado, marca
**`--stopped-core-stops-sim`** en el diálogo: con cualquier núcleo parado por
el depurador —de cualquier MCU de la placa— no avanza nada, ni periféricos ni
piezas, y los relojes de la ventana dicen **«congelada»**. *Parar* sigue funcionando; al continuar desde el depurador,
todo sigue donde estaba.

Un *step over* sobre la línea de un `while (1) { f(); }` no acaba nunca: la
llamada y el salto de vuelta son de la misma línea, y GDB sigue hasta salir
de ella, como con una placa. Desde ahí, *step into* o un punto de ruptura.

## 6. El puerto serie

Un **puente serie** lleva una USART del MCU a **un puerto de red de tu
ordenador**, y un terminal se conecta a él: lo que el firmware manda con
`printf` sale en el terminal, y lo que se teclea le llega. La NUCLEO-F446RE
trae el suyo, como la placa de verdad: el **VCP** del ST-LINK, la **USART2**
(PA2/PA3), en el puerto **3355** con el protocolo RFC 2217.

1. **Lanzar** con una placa que lo tenga —`nucleo_f446re_vcp.xml` con
   `verif/fw/vcp_demo/vcp_demo.bin`, por ejemplo— y **Arrancar**. La pestaña
   **mcu-sim** dice dónde está: `serie VCP: RFC 2217 en localhost:3355,
   115200 8N1` (en un sistema, `serie N/VCP: ...`).
2. **Abrir un terminal**:
   * con Python: `python3 -m serial.tools.miniterm rfc2217://127.0.0.1:3355 115200`
     (en Windows, `py -m ...`); lleva los baudios del terminal al MCU;
   * con PuTTY, CoolTerm o `nc`, que no hablan RFC 2217: en el diálogo,
     **`--serie`** = `VCP=tcp:3355`, y en PuTTY una conexión *Raw* a
     `127.0.0.1`, puerto 3355, con el eco local desactivado.
3. **Para no perder lo primero** que imprime el firmware, marca
   **`--espera-terminal`**: el MCU no arranca hasta que haya un terminal
   conectado a cada puente.

### 6.1 Sin terminal: la pestaña del puente

Con **`--serie VCP=memoria`** el puente no abre ningún puerto, y **la ventana
hace de terminal**. Cada puente en memoria tiene su **pestaña** abajo, con su
nombre (`VCP`, o `N/VCP` en un sistema), junto a *Avisos* y *mcu-sim*:

* **Arriba**, lo que pasa por la línea. Lo que llega del MCU va en **azul** y
  lo que se manda en **verde oliva**. Los dos iconos de la derecha (una flecha
  hacia la izquierda, lo recibido; hacia la derecha, lo enviado) cambian esos
  colores, en todas las pestañas a la vez, y la ventana los recuerda. CR, LF o
  CR+LF son un salto de línea. Un byte suelto que no se imprime sale como
  `\xNN`, y varios seguidos, juntos en un `\x{...}`, aunque lleguen en
  trozos; la barra sale doblada, `\\`. Es la notación de la entrada: lo que
  se ve se puede copiar a ella y sale lo mismo. Cuando
  se pasa de recibir a enviar a media línea, lo nuevo empieza en otra: es solo
  la vista, los bytes son los mismos. *Limpiar* borra lo que se ve.
* **Abajo**, la **entrada**. Se escribe en ASCII, y los bytes que no lo son, en
  hexadecimal, intercalados donde se quiera, de dos maneras:
  * `\xNN` es **un** byte, con dos cifras justas: lo que sigue ya es texto.
    `\x41BC` son tres bytes: 0x41, «B» y «C».
  * `\x{...}` son **varios**, con un número par de cifras entre llaves:
    `\x{41BC}` son dos, 0x41 y 0xBC, y `\x{0D0A}` es lo mismo que `\x0D\x0A`.

  Así, `AT\x0D\x0A` o `\x{0103000A0001}`. Valen también `\r`, `\n`, `\t`,
  `\0` y `\\` para la barra. Debajo se ve lo que saldría, en hexadecimal, o
  por qué no se puede.
* **Las casillas**: *Enviar CR (\r, \x0D)* y *Enviar LF (\n, \x0A)* ponen esos
  bytes al final, primero CR y luego LF. *Enviar CRC* pone el de la lista,
  calculado sobre lo escrito y **delante** de CR y LF, que no entran nunca en
  él:

  | CRC | Qué añade |
  | :--- | :--- |
  | Modbus RTU (CRC-16) | Dos bytes, el bajo primero (polinomio 0xA001, inicial 0xFFFF) |
  | Modbus ASCII (LRC) | Dos caracteres hexadecimales: el LRC de las parejas de cifras que van detrás de `:`. Lo escrito tiene que ser una trama ASCII, como `:1103006B0003` |
  | Suma módulo 256 | Un byte |

* **Enviar**, o Intro, manda. Lo escrito se queda seleccionado: Intro otra vez
  lo repite, y escribir lo sustituye. Solo se puede con la simulación en
  marcha.

Una pestaña que no se está mirando y recibe algo pone su nombre en azul. La
barra entre el panel y las pestañas se arrastra.

**`--serie`** dice adónde da cada puente —`ID=memoria`, `tcp:PUERTO`,
`rfc2217:PUERTO`, o como cliente de un servidor—; en el diálogo, varios
separados por «;». Un **puerto COM** de verdad para otro programa, los
problemas típicos y cómo añadir un puente a una placa propia están en
`doc/puente_serie.md` de `mcu-sim` ([anexo B](#anexo-b-el-resto-de-la-documentación)).

## 7. Si algo no va

| Síntoma | Qué mirar |
| :--- | :--- |
| El diálogo dice «No se pueden leer las opciones de mcu-sim» | La ruta del **Ejecutable**. Se puede lanzar igual con la placa, el firmware y lo escrito a mano |
| La pestaña **mcu-sim** dice `opcion desconocida` | Ese `mcu-sim` es más antiguo que la ventana, que le pasa opciones que no conoce (`--buscar`, por ejemplo). La primera línea de **Avisos** y *Ayuda ▸ mcu-sim acerca de* dicen su versión; *Ayuda ▸ mcu-sim guía*, las opciones que conoce |
| No salen las entradas de `mcu-sim` en el menú *Ayuda* | La ventana no encuentra su **Ejecutable**: ponlo en el diálogo de lanzamiento |
| «mcu-sim ha terminado sin llegar a conectarse» | La pestaña **mcu-sim**: dice el porqué —una placa que no está, un error en el XML, un firmware que no se encuentra—. Las rutas son relativas al **Directorio** |
| No pasa nada en la ilustración ni en el panel | Falta **Arrancar**, o está en **Pausa** |
| El depurador no conecta o no responde | Que la pestaña **mcu-sim** diga `escuchando en localhost:3333`, que la simulación esté arrancada y sin pausa, y en STM32CubeIDE, *GDB Hardware Debugging* con el `arm-none-eabi-gdb` de CubeIDE (§5) |
| Un LED parpadea demasiado deprisa para verlo | El ritmo: *tiempo real* o *a la mitad* |
| El terminal no recibe lo primero que imprime el programa | `--espera-terminal` (§6) |
| No se puede mover ninguna placa en la ilustración | Hay que arrancar la ventana con `--edit` (§4.3) |
| *Vista ▸ Vista 3D* está apagado | La placa no declara su forma en 3D: hoy solo la lleva la fresadora (§4.4) |
| La ventana 3D dice que no puede cargar su escena | `mcu-sim-gui --comprueba-3d` dice qué falta y dónde lo ha buscado (§4.4); o esa compilación no lleva la vista 3D |
| `mcu-sim-build` tiene la biblioteca vacía | *Carpetas…*: la `src/biblioteca` y la `src/placas` de `mcu-sim` (§8.1) |
| `mcu-sim-build` exporta sin validar | *Archivo ▸ Ajustes*: la ruta del ejecutable de `mcu-sim` |

## 8. Dibujar placas y sistemas: mcu-sim-build

`mcu-sim-build` es el **tercer programa**, y va en los mismos paquetes que la
ventana. Sirve para **dibujar** lo que `mcu-sim` simula, en vez de escribir
su XML a mano:

* una **placa**, arrastrando piezas de una biblioteca —LEDs, resistencias,
  motores, MCUs...— a un lienzo y uniendo sus patillas con el ratón;
* un **sistema**, arrastrando placas que ya existen —las *tarjetas*— y
  uniendo los pines de sus conectores con hilos, o enchufándolos enteros.

Al acabar escribe el XML de la placa y su dibujo SVG, o el XML del sistema, y
**`mcu-sim` y esta ventana los usan tal cual**. Antes de escribir, se los
pasa a `mcu-sim --valida`.

```
mcu-sim-build                 # una placa nueva
mcu-sim-build placa.xml       # abrir una placa o un sistema
```

### 8.1 La biblioteca

A la izquierda, en dos pestañas: **Piezas** —las piezas, los MCUs y los
conectores con nombre, como el Arduino o el morpho— y **Tarjetas** —las
placas y los sistemas—. Cada una lleva su miniatura y, al pasar el ratón, su
resumen. El buscador filtra las dos pestañas.

La primera vez, la biblioteca **se importa sola** de `mcu-sim`. Busca su
`src/biblioteca` y su `src/placas` en `MCU_SIM_SRC` o junto al ejecutable de
`mcu-sim` que se le haya dicho en *Archivo ▸ Ajustes*. Si no los encuentra,
se le dicen con **Carpetas…**, y se puede añadir cualquier carpeta propia.
Se acuerda de lo importado: al abrir solo relee lo que ha cambiado, y
**Refrescar** vuelve a mirar; con Mayúsculas, lo relee todo.

### 8.2 Una placa nueva

* **Colocar**: se arrastra una pieza al lienzo, que va en milímetros. Un
  conector con nombre de la biblioteca —el D8..D15 de un Arduino, el J1 de un
  BoosterPack— se escribe con su `perfil=`, y así `mcu-sim` sabe qué es cada
  pin. Al
  soltarla pide su **id**. Tiene que ser único, sin `/` ni `.`, y no puede
  ser `P1` ni `PA`: `P1.1` sería el pad PB1.
* **Mover, girar y borrar**: con el ratón o las flechas (con Mayúsculas,
  1 mm); **R** gira 90° y **Supr** borra. La escala y los atributos —la
  tensión del LED, el valor de la resistencia...— se cambian a la derecha, en
  *Propiedades*, con el valor de siempre en gris. Los **retardos por pin** de
  un chip lógico (`Logica`) se escriben allí también, en el cuadro
  *<retardo>*, uno por línea como en el XML —`<retardo pin="1OE" tpzh="18"/>`—,
  y se aplican con *Aplicar*; si una línea no se entiende, lo dice debajo.
* **Unir**: **Ctrl+clic** en las patillas para elegirlas, que se numeran;
  **Ctrl+U** las une con una curva y **Ctrl+T** con tramos rectos. Con más de
  dos, las une en estrella desde la primera. En una línea de tramos elegida,
  un tramo se arrastra, y un doble clic le añade un codo. **Ctrl+H** oculta una
  conexión, que une igual, y **Ctrl+L** la cambia de curva a tramos.
* **Lo que dice el lienzo**: las patillas obligatorias sin conectar salen en
  rojo; al pasar por una patilla de un MCU, dice sus funciones —en negro las
  que `mcu-sim` simula—; y abajo, en *Mensajes*, los avisos de lo dibujado,
  como dos pads del chip unidos o una salida contra la masa.
* **El marco**: por omisión, lo que ocupan las piezas y 3 mm más. Con *Marco
  a mano*, en las propiedades de la placa, se mueve y se cambia de tamaño.
* **Validar y exportar**: **F5** pregunta a `mcu-sim` si la placa vale, y
  **Ctrl+S** escribe `placa.xml` y `placa.svg`, juntos.

**Una placa hecha así se reabre** para seguir editándola. Todo lo de
`mcu-sim-build` va en un `<build>` al final del XML, que `mcu-sim` comprueba y
no manda nunca a la ventana. Si se ha retocado el XML a mano, al abrirla:

* se conservan el comentario de cabecera y el que esté **justo encima** de un
  `<mcu>`, un `<nodo>`, un `<componente>` o el `<build>`; los demás comentarios
  se avisan y se pierden al exportar;
* un componente añadido a mano aparece a la izquierda, en la **bandeja**, ya
  unido como dice su XML;
* las uniones las manda el XML: lo que el XML une y el dibujo no se añade, y
  al revés se quita;
* los `<retardo>` de un chip lógico se conservan; un elemento que la pieza no
  admite dentro de su `<componente>` se avisa y se pierde al exportar;
* también se conservan las **referencias** entre piezas (`<ref>`: el carro de
  un final de carrera, el hilo de un transceptor CAN), las **cadenas
  mecánicas** (`<transmision>`), la tabla de la **ilustración** y la **vista
  3D**. Las referencias se eligen en las *Propiedades* de la pieza, entre las
  del tipo que pide; las otras tres, en las de la placa (sin nada elegido),
  como XML y con *Aplicar*. Renombrar una pieza las arrastra; borrarla quita
  lo que la nombra.

Las placas que ya traía `mcu-sim` se abren de dos maneras: **como un sistema
de una tarjeta**, para enchufarle otras, o **reconstruidas** con piezas de la
biblioteca, para editarlas —la `fresadora_3020`, por ejemplo—. Reconstruida,
las piezas salen en rejilla, pero conserva sus comentarios y **su dibujo**: la
ventana sigue usando el suyo, y `mcu-sim-build` no escribe otro (la placa lo
nombra con `ilustracion=`). Una pieza nueva no sale en ese dibujo; para verla,
en las *Propiedades* de la placa se desmarca *Dibujo propio* y se compone uno
con los de la biblioteca. Todavía no se reconstruyen las placas con piezas
por revisión (`stm32f3discovery`) ni las que tienen una patilla sola en su
nodo (`banco`).

### 8.3 Un sistema

*Archivo ▸ Nuevo sistema* (Ctrl+Mayúsculas+N), o abrir uno de los de
`mcu-sim`:

* las placas se arrastran desde la pestaña **Tarjetas**, cada una con su
  dibujo y los pines de sus conectores, y se les da un id (`N`, `S`...);
* **Ctrl+clic** en los pines y **Ctrl+U** o **Ctrl+T** los une con **hilos**;
* **Ctrl+K** **acopla** los conectores enteros, eligiendo un pin de cada uno:
  dos conectores enchufados, o tres o más en pila. *En espejo* se marca en las
  propiedades del acople. Dos conectores con nombre —un Arduino, un morpho, un
  BoosterPack— solo se acoplan si sus pines casan: un morpho no entra en un
  Arduino, y `mcu-sim` lo comprueba también al validar. **Dos de distinto
  tamaño** —un chip DIP14 en un zócalo de 20, un IDC20 en un IDC40— se
  acoplan si el pequeño cabe en el grande: los dos pines elegidos dicen
  dónde (el 14 del chip sobre el 17 del zócalo lo pone con su 1 en el 4), y
  eso es el **primer pin**, que se ve y se cambia en las propiedades del
  acople, con los pines del grande que toca. Si con esos pines se sale, no
  se acopla y lo dice. Si una de las dos placas se ve **desde abajo**, se
  marca *Girado 180°* en las propiedades del acople: la unión entre pines va
  girada (el 1 sobre el último). El giro es de las dos placas, así que la
  casilla cambia todos los acoples entre ellas, y uno nuevo toma el de los
  que ya hay;
* en las propiedades de una placa, su giro, su escala y el **firmware de cada
  MCU** (`<mcu ref>`).

**Un sistema que ya existe se edita sin estropearlo**: solo cambia lo que se
ha cambiado, y todo lo demás —los comentarios, las `<memoria>`, los
`<jumper>`, las placas escritas dentro— queda igual. Una placa nueva se
nombra **solo por su nombre** si así se encuentra —junto al sistema o en las
**carpetas de búsqueda**, sin otra del mismo nombre antes (§3.1)— y si no,
con su ruta relativa a la carpeta del sistema (calculada con las carpetas como
están en el disco, sin enlaces simbólicos, como las resuelve `mcu-sim`); una que está en otra unidad de
Windows y no se encuentra por su nombre se ofrece copiar junto a él.
*Archivo ▸ Carpetas de búsqueda…* edita la lista de mcu-sim-build —la misma
idea y el mismo diálogo que en la ventana, en su configuración
(`carpetas_busqueda` de `mcu-sim-build.json`; sin ella, `placas/` de
`mcu-sim`)—, que vale para leer los sistemas y para validarlos con `mcu-sim`;
y *Archivo ▸ Abrir del catálogo…* abre una placa o un sistema de esas
carpetas. Conviene que las dos listas sean la misma: un sistema guardado con
las placas por su nombre se abre en la ventana si ella las encuentra. Lo que se dibuje en tramos y la posición
de cada placa son los mismos que usa esta ventana en su ilustración.

---

## Anexo A. La línea de órdenes

### A.1 Las opciones de mcu-sim-gui

```
mcu-sim-gui [--config FICHERO] [--puerto N] [--lanza] [--edit]
mcu-sim-gui --comprueba-3d
```

| Opción | Qué hace |
| :--- | :--- |
| `--config FICHERO` | La configuración, en JSON (la plantilla es [`config.ejemplo.json`](../config.ejemplo.json)). Por omisión, `config.json` en el directorio actual si lo hay, y si no, en el de configuración del usuario. Si no existe, se crea al lanzar por primera vez |
| `--puerto N` | Dónde escucha la ventana, por encima de la configuración; 3344 por omisión. Si está cogido, escucha en otro sin decir nada y se lo pasa a `mcu-sim` |
| `--lanza` | Lanza `mcu-sim` nada más abrir, con la configuración, sin diálogo |
| `--edit` | Deja **editar la ilustración**: colocar, girar y escalar las placas, el lienzo, las líneas en tramos rectos, guardarlo en el XML y abrir otro dibujo. Sin ella, solo se enseñan y se esconden las conexiones |
| `--comprueba-3d` | Carga la vista 3D, sin abrir la ventana, dice si se puede y de dónde saca sus módulos de QML, y sale: 0 si se carga, 1 si no, 3 si esta compilación no la lleva (§4.4) |
| `-h`, `--help` | La ayuda; `--help-all`, también las opciones de Qt |
| `-v`, `--version` | La versión |

`mcu-sim` también se puede lanzar a mano desde otra consola, y se conecta a
una ventana que esté escuchando:

```
mcu-sim placa.xml firmware.bin --gui            # o --gui localhost:N
```

### A.2 Las opciones de mcu-sim en el diálogo

El diálogo **no lleva una lista escrita**: se la pide al propio `mcu-sim`
(`mcu-sim --argumentos`), así que ofrece exactamente las de la versión que
se use. Las de hoy:

| Opción | Qué hace |
| :--- | :--- |
| `placa` | El circuito, en XML (§3.1). Obligatoria |
| `firmware` | La imagen para la Flash (§3.2) |
| `--firmware ID=FICHERO` | El firmware de un MCU concreto —`N/u0`—, también con varios; lo escriben las filas del firmware |
| `--sin-firmware[=ID]` | Ese MCU —sin ID, todos— sin firmware; lo escribe la casilla «sin firmware» |
| `--contenido ID=FICHERO` | El fichero Intel HEX de la memoria no volátil `ID` —`N/u0`, `N/U5`—; lo escriben las filas del contenido (§3.3) |
| `--restore-otp[=ID]` | La OTP de ese STM32F4 —sin ID, de todos los que tienen contenido— a la de fábrica, bloqueos incluidos, tras cargar su contenido. Sin contenido es un error (§3.3) |
| `--restore-rdp[=ID]` | El RDP de ese STM32 —sin ID, de todos— a su valor de fábrica tras cargar su contenido, aunque esté en el nivel 2 (§3.3) |
| `--ms` | Cuánto tiempo simular, en ms. Con la ventana, sin decirlo no hay fin: se para con **Parar** |
| `--mcu TIPO` | El MCU, si la placa no lo dice; si lo dice, manda sobre él |
| `--gdb` | El servidor de GDB, por los pines SWD (§5) |
| `--gdb-dap` | El servidor de GDB, directo al núcleo: más rápido (§5) |
| `--openocd` | Una sonda SWD para OpenOCD (`remote_bitbang`) en los pines; puerto 3335 si no se dice `--port` |
| `--cmsis-dap` | Una sonda CMSIS-DAP por TCP para OpenOCD (`cmsis-dap tcp`); puerto 4441 si no se dice `--port` |
| `--port N` | El puerto del servidor de GDB o de la sonda; 3333 por omisión |
| `--traza-gdb` | Escribe cada paquete que llega del depurador: para ver qué pasa cuando no conecta |
| `--stopped-core-stops-sim` | Con un núcleo parado por el depurador —de cualquier MCU de la placa—, el tiempo simulado se detiene: ni periféricos ni piezas avanzan hasta que siga. La ventana lo dice en los relojes: «congelada» (§5) |
| `--serie ID=DESTINO` | Adónde da cada puente serie (§6); varios, separados por «;» |
| `--espera-terminal` | No arranca el MCU hasta que haya un terminal en cada puente serie por red |
| `--usb [ID=]DESTINO` | El USB de un MSP432E4 o de un STM32F303 como dispositivo: un PC que enumera el puerto serie USB del firmware y lo lleva a un puerto, como `--serie` |
| `--swo DESTINO` y `--swo-bitrate N` | Adónde va la traza SWO de la sonda XDS110 de la placa, y a cuántos bit/s |
| `--rom [ID=]VALOR` | La ROM de DriverLib de un MSP432: la sustituta (`r1`, por omisión), `ninguna`, o la de TI de un fichero |
| `--bsl [ID=]VALOR` | El cargador de arranque de un MSP432P4: el sustituto, ninguno o el de TI |
| `--tlv [ID=]FICHERO` | La tabla TLV de calibración de un MSP432P4, volcada de una placa |
| `--eth [ID=]DESTINO` | El Ethernet de un MSP432E4: en memoria, o hacia un servidor con el protocolo de red de QEMU |
| `--valida` | Solo comprueba el circuito, sin simular |
| `--ondas` | Con la onda cuadrada de los relojes internos |

Con la ventana no se ofrecen `--gui` —la pone ella—, `--buscar` —la pone ella
también, una por cada carpeta de búsqueda (§3.1)— ni `--tiempo-real` —el
ritmo lo dice ella—. En la vista simplificada (§3) solo salen `placa`,
`--gdb-dap`, `--port` y `--serie`; las demás, con **Avanzado**. Lo que no
esté, en **A mano**. La referencia completa:
`mcu-sim --help`, y `mcu-sim --help COMPONENTE` para una pieza.

## Anexo B. El resto de la documentación

**De esta ventana**, en este repositorio:

* [`README.md`](../README.md): qué es, por qué son dos programas, cómo se
  compila —también en Windows con MSYS2— y la configuración;
* [`notas_release.md`](notas_release.md): los paquetes, y cómo se arrancan
  en cada sistema;
* [`config.ejemplo.json`](../config.ejemplo.json): la configuración,
  comentada;
* [`plan_dos_procesos.md`](plan_dos_procesos.md): el plan, fase a fase, con
  el detalle de cada cosa que hace la ventana;
* [`analisis-uso-ilustraciones.md`](analisis-uso-ilustraciones.md): la
  ilustración, los dibujos de las placas y cómo se hacen;
* [`analisis_disposicion_ilustracion.md`](analisis_disposicion_ilustracion.md):
  colocar las placas, el lienzo, las líneas y guardarlo (`--edit`);
* [`protocolo.md`](protocolo.md): cómo hablan la ventana y el simulador.
* [`analisis_build.md`](analisis_build.md): `mcu-sim-build`, decisión a
  decisión y fase a fase.

**Del simulador**, en el repositorio de [`mcu-sim`](../../mcu-sim):

* [`README.md`](../../mcu-sim/README.md) y [`src/README.md`](../../mcu-sim/src/README.md):
  qué simula, las placas de ejemplo y la línea de órdenes;
* [`doc/parts.md`](../../mcu-sim/doc/parts.md): el formato de las placas y
  los sistemas, y el catálogo de piezas;
* [`doc/puente_serie.md`](../../mcu-sim/doc/puente_serie.md): el puerto serie,
  los terminales y los puertos COM;
* [`src/cubeide/README.md`](../../mcu-sim/src/cubeide/README.md): depurar con
  STM32CubeIDE, paso a paso y error a error;
* [`doc/multi_mcu.md`](../../mcu-sim/doc/multi_mcu.md): placas con varios MCUs;
* [`doc/analisis_cnc.md`](../../mcu-sim/doc/analisis_cnc.md): la fresadora
  CNC, fase a fase: los motores, sus drivers, la mecánica, el firmware, la
  pieza y la vista 3D;
* [`doc/compilacion.md`](../../mcu-sim/doc/compilacion.md) y
  [`doc/ejecutables.md`](../../mcu-sim/doc/ejecutables.md): compilarlo y sus
  paquetes.
