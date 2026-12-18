# Compilación

*Cómo obtener el código de mcu-sim y de mcu-sim-gui, qué hace falta y cómo
compilarlos en Windows, Linux y macOS. Para solo usarlos no hace falta
compilar nada: los dos se publican ya hechos.*

## Sin compilar: los paquetes publicados

Cada programa publica sus ejecutables en la página de **Releases** de su
repositorio. Los construye la integración continua a partir de una versión
etiquetada, y solo se publican si las pruebas pasaron en esa plataforma.

| Programa | Dónde | Qué descargar |
| :--- | :--- | :--- |
| mcu-sim | <https://github.com/prodrig/mcu-sim/releases> | `mcu-sim-windows-x86_64.zip`, `mcu-sim-linux-x86_64.tar.gz`, `mcu-sim-macos-arm64.tar.gz` o `mcu-sim-macos-x86_64.tar.gz` |
| mcu-sim-gui y mcu-sim-build | <https://github.com/prodrig/mcu-sim-gui/releases> | `mcu-sim-gui-windows-x86_64.zip`, `mcu-sim-gui-linux-x86_64.tar.gz` (un AppImage), `mcu-sim-gui-macos-arm64.zip` o `mcu-sim-gui-macos-x86_64.zip`. Cada uno tiene una variante `-sin-3d`, sin la vista 3D y algo más pequeña |

Los paquetes de mcu-sim-gui llevan Qt dentro. El de mcu-sim para Mac con
Apple Silicon necesita `brew install systemc`; los demás no necesitan nada.

## El código fuente

Los dos son software libre, con licencia **AGPLv3**, y están en GitHub:

* mcu-sim: <https://github.com/prodrig/mcu-sim>
* mcu-sim-gui (con mcu-sim-build): <https://github.com/prodrig/mcu-sim-gui>

Se descargan con **git**. Lo cómodo es tener los dos uno al lado del otro:

```bash
mkdir repos && cd repos
git clone https://github.com/prodrig/mcu-sim.git
git clone https://github.com/prodrig/mcu-sim-gui.git
```

Sin git, cada página de GitHub tiene **Code ▸ Download ZIP**, y cada *Release*
trae el código de esa versión en `.zip` y `.tar.gz`. Para ponerse al día
después: `git pull` en cada carpeta.

## Qué hace falta

| Para | Hace falta |
| :--- | :--- |
| mcu-sim | Un compilador de C++17 (GCC o clang), `make` y **SystemC** 2.3.4 o 3.0. Para las pruebas, Python 3; para compilar los firmwares de ejemplo, el compilador de ARM `arm-none-eabi-gcc` |
| mcu-sim-gui | Un compilador de C++17, **CMake** 3.19 o posterior, Ninja o make, y **Qt 6.3 o posterior** con `Widgets`, `Network`, `Svg` y `SvgWidgets`. Para la vista 3D, además, Qt Quick 3D. No necesita SystemC ni nada de mcu-sim |

## Windows: MSYS2, entorno UCRT64

Todo se hace en la consola **MSYS2 UCRT64**, no en `cmd`, ni en PowerShell, ni
en la consola MSYS o MINGW64 de MSYS2. Lo que no vale es mezclar entornos: el
compilador, SystemC, Qt y los programas, todos de UCRT64.

1. Instala MSYS2 desde <https://www.msys2.org> y abre **MSYS2 UCRT64**.
2. Instala las herramientas, SystemC aparte, y Qt:

   ```bash
   pacman -S --needed git make \
     mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake \
     mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-python \
     mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-qt6-svg
   # para la vista 3D, además:
   pacman -S --needed mingw-w64-ucrt-x86_64-qt6-declarative \
     mingw-w64-ucrt-x86_64-qt6-quick3d mingw-w64-ucrt-x86_64-qt6-shadertools
   ```

3. Comprueba que el compilador es el de UCRT64:

   ```bash
   echo $MSYSTEM        # UCRT64
   which g++ cmake      # /ucrt64/bin/...
   ```

4. Construye SystemC, una vez, con la receta de mcu-sim:

   ```bash
   cd repos/mcu-sim
   sh ci/construye_systemc.sh /opt/systemc-ucrt64 -G Ninja -DCMAKE_ASM_FLAGS="-x assembler-with-cpp"
   ```

5. Compila mcu-sim. `B=` dice dónde dejar el ejecutable (por omisión,
   `src/build/`); la ruta no puede tener espacios:

   ```bash
   cd src
   make -f Makefile.mcu-sim enlaza                 # una vez por copia
   make SYSTEMC_HOME=/opt/systemc-ucrt64           # deja build/mcu-sim.exe
   ```

6. Compila mcu-sim-gui, fuera de su carpeta:

   ```bash
   cd ../../mcu-sim-gui
   cmake -G Ninja -S . -B ../build-gui -DCMAKE_BUILD_TYPE=Release
   cmake --build ../build-gui
   ```

**Antivirus.** Algunos, como ESET, ponen en cuarentena los ejecutables recién
compilados, y el fallo parece del código. Excluye la carpeta de MSYS2 y la de
compilación.

**Las DLL de Qt.** Un `mcu-sim-gui.exe` compilado así necesita las DLL de
`ucrt64/bin` de MSYS2. Se encuentran si se abre desde la consola UCRT64; desde
el Explorador, no. Para usarlo fuera de ella, lo limpio es un paquete de las
*Releases*.

## Linux (Ubuntu 24.04)

```bash
sudo apt install build-essential git cmake ninja-build libsystemc-dev \
     qt6-base-dev qt6-svg-dev
# para la vista 3D, además:
sudo apt install qt6-declarative-dev qt6-quick3d-dev qt6-shadertools-dev \
     qml6-module-quick3d qml6-module-quick3d-helpers qml6-module-qtquick \
     qml6-module-qtquick-window

cd repos/mcu-sim/src
make -f Makefile.mcu-sim enlaza
make                                         # deja build/mcu-sim

cd ../../mcu-sim-gui
cmake -G Ninja -S . -B ../build-gui -DCMAKE_BUILD_TYPE=Release
cmake --build ../build-gui
```

## macOS

```bash
brew install git cmake ninja systemc qt

cd repos/mcu-sim/src
make -f Makefile.mcu-sim enlaza
make                                         # SystemC se encuentra sola

cd ../../mcu-sim-gui
cmake -G Ninja -S . -B ../build-gui -DCMAKE_BUILD_TYPE=Release
cmake --build ../build-gui                   # deja mcu-sim-gui.app
```

En un Mac con Intel, Homebrew ya no da SystemC compilada. La receta de mcu-sim
la construye: `SYSTEMC_VER=3.0.3 sh ci/construye_systemc.sh $HOME/systemc`, y
luego `make SYSTEMC_HOME=$HOME/systemc`.

## Opciones que conviene conocer

| Dónde | Opción | Qué hace |
| :--- | :--- | :--- |
| mcu-sim (`make`) | `SYSTEMC_HOME=...` | Dónde está SystemC |
| mcu-sim (`make`) | `B=...` | Dónde se compila y queda el ejecutable |
| mcu-sim (`make`) | `make plataforma` | Dice qué ha detectado: sistema, compilador y SystemC |
| mcu-sim-gui (`cmake`) | `-DCMAKE_BUILD_TYPE=Release` | Optimizado. Sin ella se compila sin optimizar |
| mcu-sim-gui (`cmake`) | `-DMCU_SIM_GUI_3D=OFF` | Sin la vista 3D (por omisión, `AUTO`: con ella si encuentra Qt Quick 3D) |
| mcu-sim-gui (`cmake`) | `-DCMAKE_PREFIX_PATH=...` | Dónde está Qt, si CMake no lo encuentra |

## Comprobar que ha salido bien

```bash
../build-gui/mcu-sim-gui --version
ctest --test-dir ../build-gui --output-on-failure     # las pruebas de la ventana
```

Las pruebas que necesitan un mcu-sim de verdad se saltan si no se les dice
dónde está: `MCU_SIM` (el ejecutable) y `MCU_SIM_SRC` (su carpeta `src`).

```bash
export MCU_SIM=$PWD/../mcu-sim/src/build/mcu-sim
export MCU_SIM_SRC=$PWD/../mcu-sim/src
ctest --test-dir ../build-gui --output-on-failure
```

Más detalle, con un catálogo de errores por síntoma: `doc/compilacion.md` de
mcu-sim, y el apartado «Compilar» del `README.md` de mcu-sim-gui.
