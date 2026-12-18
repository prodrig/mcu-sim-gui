# =============================================================================
# mcu-sim-gui — la contraparte de visualización de mcu-sim
#
# Qt 6 y CMake. Nada más: ni SystemC, ni una cabecera de mcu-sim. Lo único que
# los dos programas comparten es `src/protocolo.h` y `src/proto_io.h`, y lo
# comparten por copia —`make gui-proto` en mcu-sim exige que las dos copias
# sean idénticas byte a byte— y no por inclusión cruzada de árboles.
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ctest --test-dir build --output-on-failure      # las pruebas, sin ventana
#
# Si CMake no encuentra Qt, se le dice dónde está:
#   cmake -B build -DCMAKE_PREFIX_PATH=/ruta/a/Qt/6.7.0/gcc_64
# =============================================================================
cmake_minimum_required(VERSION 3.19)

project(mcu-sim-gui
        VERSION 0.8.0
        DESCRIPTION "Contraparte de visualizacion grafica de mcu-sim"
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Dos avisos que ahorran una tarde ---------------------------------------
#
# 1. COMPILAR DENTRO DE UNA CARPETA SINCRONIZADA (Dropbox, OneDrive, Drive) es
#    mala idea: se sincronizan miles de ficheros objeto que no le importan a
#    nadie, y el cliente de sincronizacion abre cada fichero recien creado, lo
#    que puede dar bloqueos esporadicos. No es fatal -hay quien compila ahi
#    todos los dias- pero no cuesta nada evitarlo:
#
#      cmake -G Ninja -B C:/build/mcu-sim-gui -S .
#
# 2. Y SI EL SINTOMA ES "Permission denied" SOBRE UN .exe RECIEN CREADO, o un
#    ejecutable que aparece y luego DESAPARECE, no es la carpeta: es el
#    ANTIVIRUS poniendo en cuarentena binarios recien compilados, que es
#    exactamente la pinta que tiene lo que un antivirus heuristico busca. Un
#    compilador produce ficheros nuevos, sin firmar y desconocidos. El README
#    lo cuenta, con las exclusiones concretas.
#
#    Eso paso de verdad en este proyecto, con ESET, y costo dos diagnosticos
#    equivocados -este aviso era el primero de ellos-. Por eso sigue aqui, pero
#    diciendo lo que es: una molestia, no la causa de esa clase de error.
foreach(_carpeta_nube "Dropbox" "OneDrive" "Google Drive" "GoogleDrive" "iCloud")
    string(FIND "${CMAKE_BINARY_DIR}" "${_carpeta_nube}" _pos_nube)
    if(NOT _pos_nube EQUAL -1)
        message(WARNING
            "El arbol de compilacion esta dentro de una carpeta de ${_carpeta_nube}:\n"
            "  ${CMAKE_BINARY_DIR}\n"
            "Se van a sincronizar miles de ficheros objeto, y el cliente puede "
            "bloquear ficheros recien creados. Mejor fuera:\n"
            "  cmake -G Ninja -B C:/build/mcu-sim-gui -S .\n"
            "Y si ves 'Permission denied' sobre un .exe recien creado, o un "
            "ejecutable que desaparece, eso NO es esto: es el antivirus. "
            "Vease el apartado de Windows del README.")
    endif()
endforeach()

# Svg y SvgWidgets, desde las ilustraciones: QSvgRenderer para leer el
# dibujo de una placa y QGraphicsSvgItem para pintar cada pieza encima
find_package(Qt6 6.3 REQUIRED COMPONENTS Core Gui Widgets Network Svg SvgWidgets)

# LA VISTA 3D (F8 de la CNC de mcu-sim), con Qt Quick 3D, si esta: Quick,
# QuickWidgets y Quick3D, que no son de qtbase. AUTO -lo de omision- la
# construye si los encuentra; ON exige que esten -la integracion continua de
# las tres plataformas, cuyos paquetes llevan sus modulos de QML-; OFF no la
# construye. Sin ella, la ventana dice que no la lleva.
set(MCU_SIM_GUI_3D "AUTO" CACHE STRING "Vista 3D con Qt Quick 3D: AUTO, ON u OFF")
set_property(CACHE MCU_SIM_GUI_3D PROPERTY STRINGS AUTO ON OFF)
set(CON_3D OFF)
if(NOT MCU_SIM_GUI_3D STREQUAL "OFF")
    if(MCU_SIM_GUI_3D STREQUAL "ON")
        find_package(Qt6 REQUIRED COMPONENTS Quick QuickWidgets Quick3D)
    else()
        find_package(Qt6 QUIET COMPONENTS Quick QuickWidgets Quick3D)
    endif()
    if(TARGET Qt6::Quick3D AND TARGET Qt6::QuickWidgets)
        set(CON_3D ON)
    endif()
endif()
message(STATUS "mcu-sim-gui: vista 3D ${CON_3D}")

# La version que dice `mcu-sim-gui --version`. La de `project()` con
# «-desarrollo» detras, salvo que alguien diga otra: la integracion continua,
# al construir una etiqueta `v1.2.3`, pasa -DMCU_SIM_GUI_VERSION=1.2.3. Asi un
# ejecutable de una Release dice de cual sale, y uno compilado a mano no se
# hace pasar por ella.
#
# La de omision NO se guarda en la cache: si se guardara, un directorio de
# construccion ya configurado seguiria diciendo la version de cuando se
# configuro por primera vez -«0.1.0-desarrollo» con project() en 0.2.0-, y
# `cmake --build` no la cambiaria nunca. En la cache solo va la que se dice
# con -D; y una «-desarrollo» que quedo de antes se olvida.
set(MCU_SIM_GUI_VERSION "" CACHE STRING
    "Version que anuncia el ejecutable; vacia, la de project() con -desarrollo")
if(MCU_SIM_GUI_VERSION MATCHES "-desarrollo$")
    set(MCU_SIM_GUI_VERSION "" CACHE STRING
        "Version que anuncia el ejecutable; vacia, la de project() con -desarrollo" FORCE)
endif()
if(MCU_SIM_GUI_VERSION)
    set(VERSION_ANUNCIADA "${MCU_SIM_GUI_VERSION}")
else()
    set(VERSION_ANUNCIADA "${PROJECT_VERSION}-desarrollo")
endif()
message(STATUS "mcu-sim-gui ${VERSION_ANUNCIADA}")

qt_standard_project_setup()

# Tres capas, de abajo arriba, y solo la ultima necesita pantalla:
#
#   transporte   mover bytes: el marco y el socket (fase 2)
#   sesion       el significado: el saludo y los dos XML de la placa (fase 3);
#                y desde la fase 7, lanzar mcu-sim, su lista de opciones y la
#                configuracion
#   pantalla     construir los widgets a partir de esos XML (fase 3), y el
#                dialogo de lanzamiento (fase 7)
#
# Las pruebas enlazan la capa que prueban, y las dos primeras corren sin
# pantalla ninguna.
qt_add_library(transporte STATIC
    src/conexion.h
    src/conexion.cpp
    src/proto_io.h
    src/protocolo.h
)
target_include_directories(transporte PUBLIC src)
target_link_libraries(transporte PUBLIC Qt6::Core Qt6::Network)

qt_add_library(sesion STATIC
    src/placa.h
    src/placa.cpp
    src/sesion.h
    src/sesion.cpp
    src/argumentos.h
    src/argumentos.cpp
    src/configuracion.h
    src/configuracion.cpp
    src/lanzador.h
    src/lanzador.cpp
    src/disposicion_xml.h
    src/disposicion_xml.cpp
    src/trama_serie.h
    src/trama_serie.cpp
    src/escena3d.h
    src/escena3d.cpp
    src/historia_ondas.h
    src/historia_ondas.cpp
    src/disparo.h
    src/disparo.cpp
    src/decodificadores.h
    src/decodificadores.cpp
    src/decodificadores_superiores.cpp
    src/ayuda.h
    src/ayuda.cpp
)
target_link_libraries(sesion PUBLIC transporte trazado)

# La geometria de las lineas -curvas y tramos rectos- (G8 de
# doc/analisis_build.md, D7): la comparten mcu-sim-gui y mcu-sim-build. Solo
# QtGui: puntos, cajas y caminos, sin widgets
qt_add_library(trazado STATIC
    src/trazado.h
    src/trazado.cpp
    src/carpetas_busqueda.h
    src/carpetas_busqueda.cpp
)
target_include_directories(trazado PUBLIC src)
target_link_libraries(trazado PUBLIC Qt6::Gui)

# Las carpetas de busqueda de placas y sistemas: el dialogo, el mismo en las dos
qt_add_library(carpetas_ui STATIC
    src/carpetas_ui.h
    src/carpetas_ui.cpp
)
target_link_libraries(carpetas_ui PUBLIC trazado Qt6::Widgets)

# mcu-sim-build (G9 y G10 de doc/analisis_build.md): lo que no pinta -la
# biblioteca y su cache, las fichas, el documento, las redes, la exportacion y
# la validacion con mcu-sim- va aparte y se prueba sin pantalla
qt_add_library(construccion STATIC
    src/construccion/ficha.h
    src/construccion/ficha.cpp
    src/construccion/biblioteca.h
    src/construccion/biblioteca.cpp
    src/construccion/documento.h
    src/construccion/documento.cpp
    src/construccion/catalogo.h
    src/construccion/catalogo.cpp
    src/construccion/redes.h
    src/construccion/redes.cpp
    src/construccion/exporta_placa.h
    src/construccion/exporta_placa.cpp
    src/construccion/importa.h
    src/construccion/importa.cpp
    src/construccion/valida.h
    src/construccion/valida.cpp
    src/construccion/abre.h
    src/construccion/abre.cpp
    src/construccion/sistema.h
    src/construccion/sistema.cpp
)
target_include_directories(construccion PUBLIC src/construccion)
target_link_libraries(construccion PUBLIC trazado Qt6::Core Qt6::Gui Qt6::Svg)

# La interfaz de mcu-sim-build (G9, G10): el lienzo, los paneles y la ventana
qt_add_library(construccion_ui STATIC
    src/construccion/lienzo.h
    src/construccion/lienzo.cpp
    src/construccion/lienzo_sistema.h
    src/construccion/lienzo_sistema.cpp
    src/construccion/panel_sistema.h
    src/construccion/panel_sistema.cpp
    src/construccion/panel_biblioteca.h
    src/construccion/panel_biblioteca.cpp
    src/construccion/panel_propiedades.h
    src/construccion/panel_propiedades.cpp
    src/construccion/ventana_build.h
    src/construccion/ventana_build.cpp
)
target_link_libraries(construccion_ui PUBLIC construccion carpetas_ui Qt6::Widgets Qt6::Svg)

qt_add_library(pantalla STATIC
    src/panel.h
    src/panel.cpp
    src/ventana_principal.h
    src/ventana_principal.cpp
    src/dialogo_lanzamiento.h
    src/dialogo_lanzamiento.cpp
    src/dibujo.h
    src/dibujo.cpp
    src/generado.h
    src/generado.cpp
    src/ilustracion.h
    src/ilustracion.cpp
    src/consola_serie.h
    src/consola_serie.cpp
    src/visor_ondas.h
    src/visor_ondas.cpp
    src/analizador.h
    src/analizador.cpp
    src/ventana_ayuda.h
    src/ventana_ayuda.cpp
)
target_link_libraries(pantalla PUBLIC sesion trazado carpetas_ui Qt6::Widgets Qt6::Svg Qt6::SvgWidgets)

# La ayuda (plan §57): los documentos van DENTRO del ejecutable, en qrc:/ayuda.
# La guia de referencia es doc/guia de usuario.md, con las imagenes que usa y
# las notas de los paquetes, a las que enlaza
set(AYUDA_IMAGENES
    doc/img/analizador.png doc/img/analizador_disparo.png doc/img/analizador_dly.png
    doc/img/analizador_i2c.png doc/img/analizador_parada.png doc/img/analizador_spi.png
    doc/img/analizador_uart.png doc/img/menu_sondas.png)
set_source_files_properties("doc/guia de usuario.md" PROPERTIES QT_RESOURCE_ALIAS guia_de_usuario.md)
set_source_files_properties(doc/ayuda/guia_rapida.md PROPERTIES QT_RESOURCE_ALIAS guia_rapida.md)
set_source_files_properties(doc/ayuda/compilacion.md PROPERTIES QT_RESOURCE_ALIAS compilacion.md)
qt_add_resources(pantalla "ayuda" PREFIX "/ayuda" BASE doc FILES
    doc/ayuda/guia_rapida.md
    doc/ayuda/compilacion.md
    "doc/guia de usuario.md"
    doc/notas_release.md
    ${AYUDA_IMAGENES})
# La version, para «Acerca de» cuando no la ha puesto main (las pruebas)
target_compile_definitions(sesion PRIVATE MCU_SIM_GUI_VERSION="${VERSION_ANUNCIADA}")

# La vista 3D, aparte: solo con Qt Quick 3D
if(CON_3D)
    qt_add_library(tresd STATIC
        src/vista3d.h
        src/vista3d.cpp
    )
    qt_add_resources(tresd "escena3d" PREFIX "/mcu-sim-gui" BASE src FILES src/escena3d.qml)
    target_link_libraries(tresd PUBLIC sesion Qt6::Widgets Qt6::Quick Qt6::QuickWidgets
                          Qt6::Quick3D)
    target_link_libraries(pantalla PUBLIC tresd)
    target_compile_definitions(pantalla PUBLIC MCU_SIM_GUI_3D=1)
endif()

qt_add_executable(mcu-sim-gui
    src/main.cpp
)

target_link_libraries(mcu-sim-gui PRIVATE pantalla)
target_compile_definitions(mcu-sim-gui PRIVATE
    MCU_SIM_GUI_VERSION="${VERSION_ANUNCIADA}")

# En Windows, sin consola detrás de la ventana. En macOS, una .app.
#
# Lo de macOS hay que decirlo: `qt_standard_project_setup()` NO lo hace. El
# parche de los ejecutables dio por hecho que si, y el primer CI con el lo
# desmintio en los dos Mac: «no hay build/mcu-sim-gui.app». Sin .app,
# macdeployqt no tiene donde meter Qt. Los MACOSX_BUNDLE_* rellenan el
# Info.plist que CMake trae de plantilla: el nombre que enseña el Finder, el
# identificador y la version -la de project(), que es la que el Info.plist
# admite: numeros y puntos-.
set_target_properties(mcu-sim-gui PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "mcu-sim-gui"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.prodrig.mcu-sim-gui"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "AGPLv3")

# mcu-sim-build: dibujar placas (doc/analisis_build.md de mcu-sim)
option(MCU_SIM_BUILD "Compila mcu-sim-build, el editor de placas" ON)
if(MCU_SIM_BUILD)
    qt_add_executable(mcu-sim-build src/construccion/main_build.cpp)
    target_link_libraries(mcu-sim-build PRIVATE construccion_ui)
    target_compile_definitions(mcu-sim-build PRIVATE MCU_SIM_GUI_VERSION="${VERSION_ANUNCIADA}")
    set_target_properties(mcu-sim-build PROPERTIES
        WIN32_EXECUTABLE ON
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_BUNDLE_NAME "mcu-sim-build"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.prodrig.mcu-sim-build"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_COPYRIGHT "AGPLv3")
    install(TARGETS mcu-sim-build BUNDLE DESTINATION . RUNTIME DESTINATION bin)
endif()

install(TARGETS mcu-sim-gui
        BUNDLE  DESTINATION .
        RUNTIME DESTINATION bin)

# --- Las pruebas -------------------------------------------------------------
# Sin ventana: QtCore y QtNetwork. `ctest --test-dir build` las ejecuta.
# `cruzada` necesita un mcu-sim de verdad: MCU_SIM=ejecutable y
# MCU_SIM_SRC=su directorio src/. Sin ellas se salta (codigo 77).
include(CTest)
if(BUILD_TESTING)
    function(prueba nombre fuente capa)
        qt_add_executable(${nombre} ${fuente} tests/comun.h)
        target_link_libraries(${nombre} PRIVATE ${capa})
        target_include_directories(${nombre} PRIVATE tests)
        set_target_properties(${nombre} PROPERTIES WIN32_EXECUTABLE OFF MACOSX_BUNDLE OFF)
    endfunction()

    prueba(prueba_conexion tests/prueba_conexion.cpp transporte)
    prueba(prueba_sesion   tests/prueba_sesion.cpp   sesion)
    prueba(prueba_ventana  tests/prueba_ventana.cpp  pantalla)
    prueba(prueba_cruzada  tests/prueba_cruzada.cpp  sesion)
    prueba(prueba_argumentos  tests/prueba_argumentos.cpp  pantalla)
    prueba(prueba_lanzamiento tests/prueba_lanzamiento.cpp pantalla)
    prueba(prueba_ilustracion tests/prueba_ilustracion.cpp pantalla)
    prueba(prueba_serie       tests/prueba_serie.cpp       pantalla)
    prueba(prueba_analizador  tests/prueba_analizador.cpp  pantalla)
    prueba(prueba_decodificadores tests/prueba_decodificadores.cpp pantalla)
    prueba(prueba_superiores tests/prueba_superiores.cpp pantalla)
    prueba(prueba_vista3d tests/prueba_vista3d.cpp pantalla)
    prueba(prueba_ayuda tests/prueba_ayuda.cpp pantalla)
    prueba(prueba_biblioteca tests/prueba_biblioteca.cpp construccion)
    prueba(prueba_redes      tests/prueba_redes.cpp      construccion)
    prueba(prueba_exporta    tests/prueba_exporta.cpp    construccion)
    # (comun.h trae el modelo falso de las otras pruebas, que usa QtNetwork)
    prueba(prueba_build      tests/prueba_build.cpp      construccion_ui)
    prueba(prueba_reabre     tests/prueba_reabre.cpp     construccion)
    prueba(prueba_sistema    tests/prueba_sistema.cpp    construccion)
    # Las carpetas de busqueda: las dos ventanas
    prueba(prueba_carpetas   tests/prueba_carpetas.cpp   pantalla)
    target_link_libraries(prueba_carpetas PRIVATE construccion_ui)
    foreach(_p prueba_biblioteca prueba_redes prueba_exporta prueba_build prueba_reabre prueba_sistema)
        target_link_libraries(${_p} PRIVATE Qt6::Network)
    endforeach()
    # La plantilla de configuracion se lee de las fuentes
    target_compile_definitions(prueba_argumentos PRIVATE FUENTES="${CMAKE_SOURCE_DIR}")

    add_test(NAME conexion COMMAND prueba_conexion)
    add_test(NAME sesion   COMMAND prueba_sesion)
    add_test(NAME ventana  COMMAND prueba_ventana)
    set_tests_properties(ventana PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME cruzada  COMMAND prueba_cruzada)
    set_tests_properties(cruzada PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME argumentos COMMAND prueba_argumentos)
    set_tests_properties(argumentos PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # Como `cruzada`: con MCU_SIM y MCU_SIM_SRC, contra el mcu-sim de verdad
    add_test(NAME lanzamiento COMMAND prueba_lanzamiento)
    set_tests_properties(lanzamiento PROPERTIES SKIP_RETURN_CODE 77
                         ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME ilustracion COMMAND prueba_ilustracion)
    set_tests_properties(ilustracion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # Las tramas de la pestaña de un puente serie -los escapes y los CRC-, la
    # pestaña sola, y la ventana con un modelo falso que anuncia un puente
    add_test(NAME serie COMMAND prueba_serie)
    set_tests_properties(serie PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME analizador COMMAND prueba_analizador)
    set_tests_properties(analizador PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME decodificadores COMMAND prueba_decodificadores)
    set_tests_properties(decodificadores PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # El segundo nivel: Modbus, registros y ST7735S; con MCU_SIM, la TFT de verdad
    add_test(NAME superiores COMMAND prueba_superiores)
    set_tests_properties(superiores PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # Las carpetas de busqueda de placas y sistemas; con MCU_SIM, contra mcu-sim
    add_test(NAME carpetas COMMAND prueba_carpetas)
    set_tests_properties(carpetas PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # La vista 3D: sin Qt Quick 3D, o sin con qué dibujar, se salta el dibujo;
    # con MCU_SIM y MCU_SIM_SRC, además, la fresadora 3020 de verdad
    # mcu-sim-build: con MCU_SIM_SRC (la biblioteca y las placas de mcu-sim);
    # con MCU_SIM, ademas, cada placa exportada se valida con mcu-sim
    add_test(NAME biblioteca COMMAND prueba_biblioteca)
    set_tests_properties(biblioteca PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME redes COMMAND prueba_redes)
    set_tests_properties(redes PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME exporta COMMAND prueba_exporta)
    set_tests_properties(exporta PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    add_test(NAME reabre COMMAND prueba_reabre)
    set_tests_properties(reabre PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
    add_test(NAME sistema COMMAND prueba_sistema)
    set_tests_properties(sistema PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
                         SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME build COMMAND prueba_build)
    set_tests_properties(build PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
                         SKIP_RETURN_CODE 77 TIMEOUT 900)
    # La ayuda (plan §57): las versiones en los avisos, el menu, los documentos
    # y el resumen de las placas; con MCU_SIM y MCU_SIM_SRC, las entradas de
    # mcu-sim contra el de verdad
    add_test(NAME ayuda COMMAND prueba_ayuda)
    set_tests_properties(ayuda PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    add_test(NAME vista3d COMMAND prueba_vista3d)
    set_tests_properties(vista3d PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 900)
endif()
