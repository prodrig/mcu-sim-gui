#!/usr/bin/env bash
# =============================================================================
# ci/empaqueta-linux.sh — mcu-sim-gui y mcu-sim-build, cada uno en un AppImage, y
# los dos en un .tar.gz
#
#   ci/empaqueta-linux.sh [BUILD] [SALIDA]
#
# BUILD es el arbol de compilacion (por omision `build`) y SALIDA el .tar.gz
# (por omision `mcu-sim-gui-linux-x86_64.tar.gz`). Se ejecuta desde la raiz.
#
# UN APPIMAGE, Y NO EL EJECUTABLE A SECAS, porque el ejecutable a secas pide el
# Qt 6 del sistema, en una version que la distribucion del alumno puede no
# tener. El AppImage lleva Qt dentro -lo mete `linuxdeploy` con su complemento
# de Qt- y es UN fichero. Va dentro de un .tar.gz por la misma razon que en
# mcu-sim: el zip de upload-artifact, y muchas descargas, PIERDEN EL BIT DE
# EJECUCION, y un AppImage sin el no arranca.
#
# LA VISTA 3D, si el ejecutable la lleva (Qt Quick 3D, MCU_SIM_GUI_3D): el
# complemento de Qt mete sus bibliotecas al ver que el ejecutable las usa, pero
# los MODULOS DE QML -QtQuick3D, QtQuick3D.Helpers y los de QtQuick que piden-
# solo si se le dice donde estan los .qml, con QML_SOURCES_PATHS: entonces
# pasa `qmlimportscanner` por ellos. Sin eso el AppImage arranca, y la ventana
# 3D dice que no puede cargar su escena. Se COMPRUEBA con `--comprueba-3d`.
#
# Lo que NO lleva es glibc: un binario de Linux funciona hacia adelante, no
# hacia atras, y el suelo es la distribucion donde se construye. Este script
# lo dice al final.
# =============================================================================
set -euo pipefail

BUILD=${1:-build}
SALIDA=${2:-mcu-sim-gui-linux-x86_64.tar.gz}
HERR=${HERRAMIENTAS:-$PWD/.herramientas}
APPIMAGE=mcu-sim-gui-x86_64.AppImage

[ -x "$BUILD/mcu-sim-gui" ] || { echo "  [FALLO] no hay $BUILD/mcu-sim-gui"; exit 1; }

# --- linuxdeploy y su complemento de Qt ---------------------------------------
# Son AppImages ellos mismos. APPIMAGE_EXTRACT_AND_RUN hace que se desempaqueten
# en vez de montarse, que es lo que permite usarlos sin FUSE -en un contenedor o
# en un runner donde FUSE no esta-.
export APPIMAGE_EXTRACT_AND_RUN=1
mkdir -p "$HERR"
for h in linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
         linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage; do
    f="$HERR/$(basename "$h")"
    [ -s "$f" ] || curl -fsSL -o "$f" "https://github.com/$h"
    chmod +x "$f"
    sha256sum "$f"
done
export PATH="$HERR:$PATH"

# El qmake de Qt 6 es lo que el complemento usa para saber DONDE esta Qt
export QMAKE=${QMAKE:-$(command -v qmake6 || command -v qmake)}
"$QMAKE" -query QT_VERSION
# xcb es el que usa casi todo el mundo y el que el complemento mete solo; con
# wayland arranca de forma nativa en un escritorio Wayland, y offscreen es para
# poder comprobar aqui, sin pantalla, que el AppImage arranca.
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so;libqoffscreen.so"
# En Wayland, el OpenGL -el de la vista 3D, el de QQuickWidget- va por el
# complemento wayland-egl de wayland-graphics-integration-client, que el
# complemento de Qt solo mete con el modulo waylandcompositor
export EXTRA_QT_MODULES="waylandcompositor" EXTRA_QT_PLUGINS="waylandcompositor"
export OUTPUT=$APPIMAGE LDAI_OUTPUT=$APPIMAGE

# La vista 3D: los modulos de QML que importa src/escena3d.qml. El complemento
# busca `qmlimportscanner` en el PATH: en Ubuntu esta en libexec
# (qt6-declarative-dev-tools)
CON_3D=0
if ldd "$BUILD/mcu-sim-gui" | grep -q 'libQt6Quick3D'; then
    CON_3D=1
    export QML_SOURCES_PATHS="$PWD/src"
    LIBEXEC=$("$QMAKE" -query QT_INSTALL_LIBEXECS)
    [ -x "$LIBEXEC/qmlimportscanner" ] && export PATH="$PATH:$LIBEXEC"
    command -v qmlimportscanner >/dev/null ||
        { echo "  [FALLO] no hay qmlimportscanner (qt6-declarative-dev-tools)"; exit 1; }
    echo "  con la vista 3D: los modulos de QML de src/*.qml, con $(command -v qmlimportscanner)"
fi

rm -rf AppDir "$APPIMAGE"
linuxdeploy-x86_64.AppImage --appdir AppDir \
    --executable "$BUILD/mcu-sim-gui" \
    --desktop-file empaquetado/mcu-sim-gui.desktop \
    --icon-file empaquetado/mcu-sim-gui.svg \
    --plugin qt --output appimage
[ -f "$APPIMAGE" ] || { echo "  [FALLO] linuxdeploy no ha dejado $APPIMAGE"; exit 1; }
chmod +x "$APPIMAGE"

# --- Que lleva Qt dentro, y que arranca ---------------------------------------
n=$(find AppDir -name 'libQt6*.so*' | wc -l)
[ "$n" -ge 4 ] || { echo "  [FALLO] el AppImage lleva $n bibliotecas de Qt"; exit 1; }
echo "  [OK  ] el AppImage lleva $n bibliotecas de Qt 6"
# Tres segundos con la plataforma `offscreen`: si sale antes es que se ha
# caido; `timeout` devuelve 124 solo si tuvo que matarlo.
rc=0
QT_QPA_PLATFORM=offscreen timeout 3 "./$APPIMAGE" || rc=$?
[ "$rc" = 124 ] || { echo "  [FALLO] el AppImage termino solo con codigo $rc"; exit 1; }
echo "  [OK  ] el AppImage arranca y sigue abierto"

# La vista 3D, con lo que lleva DENTRO: QML2_IMPORT_PATH y QML_IMPORT_PATH
# vacios, para que no valga el Qt del sistema
if [ "$CON_3D" = 1 ]; then
    for m in QtQuick3D QtQuick3D/Helpers QtQuick; do
        [ -f "AppDir/usr/qml/$m/qmldir" ] ||
            { echo "  [FALLO] el AppImage no lleva el modulo de QML $m"; exit 1; }
    done
    rc=0
    out=$(env -u QML2_IMPORT_PATH -u QML_IMPORT_PATH QT_QPA_PLATFORM=offscreen \
          timeout 30 "./$APPIMAGE" --comprueba-3d 2>&1) || rc=$?
    echo "$out"
    [ "$rc" = 0 ] || { echo "  [FALLO] la vista 3D no se carga desde el AppImage ($rc)"; exit 1; }
    if echo "$out" | grep '^rutas de QML' | grep -q '/usr/lib'; then
        echo "  [FALLO] la vista 3D busca modulos de QML fuera del AppImage"
        exit 1
    fi
    echo "  [OK  ] la vista 3D se carga con los modulos de QML del AppImage"
fi

# --- mcu-sim-build: su propio AppImage ----------------------------------------
# Un AppImage arranca UN programa, así que el editor de placas
# (doc/analisis_build.md, G13) va en otro, con su .desktop y su icono. No usa
# la vista 3D: con el complemento de Qt basta
APPIMAGE_BUILD=mcu-sim-build-x86_64.AppImage
if [ -x "$BUILD/mcu-sim-build" ]; then
    rm -rf AppDirBuild "$APPIMAGE_BUILD"
    env -u QML_SOURCES_PATHS OUTPUT=$APPIMAGE_BUILD LDAI_OUTPUT=$APPIMAGE_BUILD \
        linuxdeploy-x86_64.AppImage --appdir AppDirBuild \
        --executable "$BUILD/mcu-sim-build" \
        --desktop-file empaquetado/mcu-sim-build.desktop \
        --icon-file empaquetado/mcu-sim-build.svg \
        --plugin qt --output appimage
    [ -f "$APPIMAGE_BUILD" ] || { echo "  [FALLO] linuxdeploy no ha dejado $APPIMAGE_BUILD"; exit 1; }
    chmod +x "$APPIMAGE_BUILD"
    rc=0
    QT_QPA_PLATFORM=offscreen timeout 3 "./$APPIMAGE_BUILD" || rc=$?
    [ "$rc" = 124 ] || { echo "  [FALLO] mcu-sim-build termino solo con codigo $rc"; exit 1; }
    echo "  [OK  ] el AppImage de mcu-sim-build arranca y sigue abierto"
else
    echo "  [FALLO] no hay $BUILD/mcu-sim-build (MCU_SIM_BUILD=OFF?)"
    exit 1
fi

# --- El suelo de glibc ----------------------------------------------------------
# `|| true`: con pipefail, un fichero que objdump no entiende tumbaria el paso
suelo=$( (find AppDir -type f \( -name '*.so*' -o -path '*/bin/*' \) \
              -exec objdump -T {} + 2>/dev/null || true) |
        grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
echo "  glibc minima: $suelo (la de la distribucion donde se ha construido)"

# --- El paquete -------------------------------------------------------------------
rm -rf paquete
mkdir -p paquete
cp "$APPIMAGE" "$APPIMAGE_BUILD" paquete/
cp README.md LICENSE TERCEROS.md config.ejemplo.json paquete/
cp -r empaquetado/licencias paquete/
tar czf "$SALIDA" -C paquete .
tar tzvf "$SALIDA"
