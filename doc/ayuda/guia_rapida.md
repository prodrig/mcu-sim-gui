# Guía rápida

*Lo justo para lanzar una simulación y trabajar con ella. Todo lo demás está
en **Ayuda ▸ Guía de referencia**.*

## Qué es

**mcu-sim-gui** es la ventana de **mcu-sim**, un simulador de
microcontroladores (STM32, MSP430 y MSP432 de Texas Instruments, ESP32-C3 y
ESP32-C6) y de las placas en las que van montados. Son dos programas:

* **mcu-sim** simula el MCU, la placa y lo que lleva conectado, con tu
  firmware dentro: LEDs, botones, pantallas, motores, puertos serie...
* **mcu-sim-gui** lo lanza, lo enseña y deja tocarlo: un panel con cada pieza,
  la ilustración de la placa con los LEDs que se encienden y los botones que
  se pulsan, una vista 3D si la placa la declara, un analizador lógico y una
  pestaña por cada puerto serie.

Hacen falta los dos. Con la ventana viene un tercero, **mcu-sim-build**, para
dibujar placas y sistemas nuevos.

## Lanzar una simulación en cuatro pasos

1. **Simulación ▸ Lanzar mcu-sim...** (**Ctrl+L**) abre el diálogo de
   lanzamiento.
2. Rellena los campos de la vista **simplificada** (la tabla de abajo). La
   primera vez basta con el **Ejecutable**, el **Directorio** y la **placa**.
3. Pulsa **Lanzar**. Abajo, la pestaña **mcu-sim** enseña lo que el simulador
   escribe, y la ventana se construye sola con lo que lleva la placa.
4. Elige el **Ritmo** y pulsa **Arrancar**. Nada se mueve hasta entonces.

Al lanzar se guarda todo: la próxima vez el diálogo sale relleno, y
**Simulación ▸ Lanzar otra vez** (**Ctrl+R**) repite sin diálogo.

## Los campos de la vista simplificada

| Campo | Qué poner |
| :--- | :--- |
| **Ejecutable** | La ruta de `mcu-sim` (`mcu-sim.exe` en Windows). En cuanto se dice, el diálogo le pregunta sus opciones y se rellena con ellas |
| **Directorio** | Desde dónde se lanza: la carpeta de mcu-sim que tiene `placas/` y `verif/`. La placa y el firmware se buscan aquí |
| **placa** | El circuito: el XML de una placa o de un sistema de varias placas. **Catálogo...** enseña las que hay en las carpetas de búsqueda |
| **`--gdb-dap`** | Un servidor de GDB conectado directamente al núcleo: la forma **más rápida** de depurar paso a paso |
| **`--port`** | El puerto de ese servidor de GDB: 3333 si no se dice |
| **`--serie`** | Adónde va cada puerto serie de la placa: `VCP=memoria` lo enseña en una pestaña de la ventana; `VCP=tcp:3355`, en un puerto de red para un terminal como PuTTY |
| **A mano** | Cualquier otro argumento de mcu-sim, tal cual |

El botón **Avanzado** enseña todas las demás opciones: el firmware de cada
MCU, el contenido de las memorias no volátiles, `--ms`, `--mcu`... y pasa a
llamarse **Simplificado**. Lo que se oculta no se borra: sigue contando al
lanzar, como se ve en la línea de órdenes que sale debajo.

## Durante la simulación

| Control | Qué hace |
| :--- | :--- |
| **Ritmo** | *Tiempo real*, *a la mitad*, *libre* (todo lo deprisa que se pueda) o *a demanda* (solo avanza con **Paso**). Se elige antes de arrancar |
| **Arrancar** | Empieza. Lo tocado antes, como un botón pulsado, se aplica en t = 0 |
| **Pausa / Sigue** | Para el tiempo simulado y lo reanuda |
| **Paso** | En pausa, avanza los milisegundos de al lado |
| **Parar** | Termina la simulación. mcu-sim guarda antes sus memorias no volátiles |

Arriba van los dos relojes, el simulado y el de pared. Abajo están las
pestañas:

* **Avisos**: al conectarse, la versión de mcu-sim-gui y la de mcu-sim, y
  luego los avisos de la placa y del modelo;
* **mcu-sim**: lo que escribe el simulador;
* **Analizador**: el analizador lógico, con sondas en los pines,
  decodificadores de UART, SPI e I²C y disparo;
* una por cada puerto serie en memoria (`--serie VCP=memoria`).

En el **panel**, cada pieza tiene su recuadro: los LEDs se encienden, los
botones se pulsan con el ratón y los mandos se giran. **Vista ▸ Ilustración**
(**Ctrl+I**) abre el dibujo de las placas, que también se toca, y **Vista ▸
Siempre encima** (**Ctrl+T**) deja la ventana a la vista mientras se trabaja
en el IDE.

## Depurar con GDB

1. En el diálogo, marca **`--gdb-dap`** y deja **`--port`** en 3333.
2. **Lanzar**, ritmo *tiempo real* y **Arrancar**. La pestaña **mcu-sim**
   dice `[gdb-dap] escuchando en localhost:3333`.
3. Conecta el depurador a `localhost:3333`. Con `arm-none-eabi-gdb`:
   `target extended-remote localhost:3333`, `load`, `break main`,
   `continue`. En STM32CubeIDE, una configuración *GDB Hardware Debugging*
   con *Generic TCP/IP*.

No pongas la ventana en pausa mientras depuras: la pausa la hace el
depurador.

## El puerto serie

* **Sin terminal**: `--serie VCP=memoria`. Lo que el firmware imprime sale en
  una pestaña de la ventana, y lo que se escribe en ella le llega al MCU.
* **Con un terminal**: `--serie VCP=tcp:3355` y, en PuTTY, una conexión *Raw*
  a `127.0.0.1`, puerto 3355. Con Python, la placa por omisión habla RFC 2217:
  `python -m serial.tools.miniterm rfc2217://127.0.0.1:3355 115200`.

## Si algo no va

| Síntoma | Qué mirar |
| :--- | :--- |
| El diálogo no se rellena con las opciones | La ruta del **Ejecutable** |
| «mcu-sim ha terminado sin llegar a conectarse» | La pestaña **mcu-sim**: dice el porqué. Las rutas son relativas al **Directorio** |
| `opcion desconocida` en la pestaña **mcu-sim** | El ejecutable es más antiguo que la ventana: compara las dos versiones en **Avisos** o en **Ayuda ▸ mcu-sim acerca de** |
| No se mueve nada | Falta **Arrancar**, o está en **Pausa** |
| Windows dice que faltan DLL de Qt | Abre la ventana desde la consola de MSYS2 UCRT64, o usa un paquete de las *Releases* |

## Más ayuda

* **Ayuda ▸ Guía de referencia**: todo, con detalle.
* **Ayuda ▸ Compilación**: cómo obtener el código y compilarlo.
* **Ayuda ▸ mcu-sim guía / sistemas / placas / piezas**: lo que dice el propio
  mcu-sim configurado. Estas entradas solo aparecen cuando la ventana sabe
  dónde está su ejecutable.
