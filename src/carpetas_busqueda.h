// =============================================================================
// carpetas_busqueda.h — Las carpetas en las que se buscan placas y sistemas
//
// Para tener un CATÁLOGO PROPIO de placas y sistemas que nombra las de
// mcu-sim -o las de otro catálogo- por su NOMBRE, sin una ruta en el XML:
//
//   <sistema nombre="mi-montaje">
//     <placa id="N" fichero="nucleo_f446re.xml"/>     sin ruta: se busca
//
// mcu-sim-gui y mcu-sim-build guardan una LISTA ORDENADA de carpetas (cada uno
// en su configuración) y se la pasan a mcu-sim como `--buscar CARPETA`, una
// por carpeta y en su orden. Un `fichero=` relativo se busca:
//
//   1. junto al sistema, como siempre;
//   2. en cada carpeta de la lista, en su orden: con dos ficheros del mismo
//      nombre, vale el de la primera carpeta que lo tenga.
//
// Sin `.xml`, se prueba también con él. Es lo mismo que hace mcu-sim
// (`busca_placa` en parts/netlist_xml.h): las dos copias tienen que decir lo
// mismo, y lo vigila prueba_carpetas.
//
// Sin widgets: QtCore. El editor de la lista, en carpetas_ui.h.
// =============================================================================
#ifndef MCU_SIM_GUI_CARPETAS_BUSQUEDA_H
#define MCU_SIM_GUI_CARPETAS_BUSQUEDA_H

#include <QString>
#include <QStringList>
#include <QVector>

namespace mcusim {

// La ruta del fichero `f` (como va en el XML) buscado junto a `carpeta` y
// luego en las de `lista`, en orden; vacío si no está, y en `buscadas`, dónde
// se miró. Una ruta absoluta va tal cual
QString busca_placa(const QString& f, const QString& carpeta, const QStringList& lista,
                    QStringList* buscadas = nullptr);

// Para mcu-sim: «--buscar C1 --buscar C2…»
QStringList argumentos_buscar(const QStringList& lista);

// Si la placa de `ruta` se encuentra por su solo nombre de fichero desde
// `carpeta` con `lista`, ese nombre («nucleo_f446re.xml»); si no -otra del
// mismo nombre la tapa, o su carpeta no está en la lista-, vacío
QString nombre_si_se_encuentra(const QString& ruta, const QString& carpeta, const QStringList& lista);

// Lo que hay en las carpetas de la lista: cada .xml cuya raíz es <placa> o
// <sistema>, en el orden en que se buscan
struct EntradaCatalogo {
    QString fichero;      // el nombre: nucleo_f446re.xml
    QString ruta;         // absoluta
    QString carpeta;      // la de la lista donde está
    QString nombre;       // el nombre= de su raíz
    bool    sistema = false;
    QString tapada_por;   // si otra de una carpeta anterior se llama igual, su ruta
};
QVector<EntradaCatalogo> catalogo(const QStringList& lista);

// La raíz de un XML -«placa», «sistema»...- y su nombre=, mirando solo el
// principio del fichero. Vacía si no es XML o no se puede leer
QString raiz_xml(const QString& ruta, QString* nombre = nullptr);

// Una ruta relativa de `ruta` vista desde la carpeta `carpeta`, que el
// sistema resuelve igual que se escribió: con las dos como de verdad están en
// el disco (sin enlaces simbólicos: en macOS, /var es /private/var, y un
// «../» tras /var/folders/... sube por /private). Si alguna no existe, como
// QDir::relativeFilePath
QString ruta_relativa(const QString& carpeta, const QString& ruta);
// Lo contrario: `rel` (o una absoluta, tal cual) desde `carpeta`, limpia y
// con `carpeta` como de verdad está en el disco
QString ruta_desde(const QString& carpeta, const QString& rel);

// La lista con que trabaja el programa, para quien no la recibe (lee_sistema
// y texto_sistema de mcu-sim-build): la pone la ventana al leer su
// configuración y al cambiarla
void pon_carpetas_globales(const QStringList& l);
QStringList carpetas_globales();

// La lista por omisión: la carpeta placas/ de mcu-sim, si se encuentra junto
// a su ejecutable (build/mcu-sim -> placas/, o placas/ al lado) o en
// `directorio`
QStringList carpetas_por_omision(const QString& ejecutable, const QString& directorio = QString());

} // namespace mcusim

#endif
