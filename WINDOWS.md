# Akaname en Windows: guía para continuar

Escrita para quien lleve el port (persona o Claude) en el PC. La versión de macOS funciona y no debe romperse.

## Reglas que no se negocian

1. **Nada se borra sin una regla con prueba propia.** Cada ruta nueva que se pueda limpiar en Windows lleva su caso en `win_tests.blood`, y otro parecido que no se pueda.
2. **Nunca probar borrados en la carpeta personal real.** Solo en carpetas temporales. La Papelera se prueba con archivos creados por la prueba.
3. Todo lo que destruye algo pasa por `clean.blood`, tras una pregunta que lista rutas y pesos (`question` en `update.blood`).
4. `seal` guarda la identidad de cada ruta al preguntar y `clean` la compara antes de borrar. Si no coincide o falta, no borra.
5. Lo desconocido no se toca: se permite por lista, no se prohíbe por lista.
6. Textos y comentarios en español; nombres en inglés. Sin red, salvo las actualizaciones de `renew.blood`.
7. Tras cada cambio: `blood check` y `blood test`.

## Estado

Las cuatro fases están escritas, con Blood 0.0.25, Clang 23 y Windows 11 (28 de diciembre de 2026).

- `win.blood` habla con Windows; `win_rules.blood` dice qué se puede quitar; `win_tests.blood` lo prueba. El resto se separa con `std.os.windows()`.
- `win.c` solo mira. `win_do.c` es lo único que cambia algo: borrar, Papelera, vaciarla, abrir un desinstalador y cerrar una app. Lo que borra solo se llama desde `clean.blood`.
- Dentro de la app las rutas van con «/» y la raíz es `C:`, sin barra. `slashes` las trae y `native` las enseña.
- Los proyectos se buscan en tu carpeta personal y en carpetas de la raíz con nombre conocido, como `C:\DEV` (`PROJECT_ROOTS`).
- Desinstalar abre el desinstalador que registró el programa. No se borra ni su carpeta ni sus datos.
- `win.c` también define vacías las funciones de macOS: `blood test` compila sin descartar ramas y no enlazaría.

### Pruebas que no corren solas

`blood test` no sale de sus carpetas temporales. Mandar algo a la Papelera de verdad y abrir un desinstalador registrado dejan rastro fuera (dos archivos de un byte en tu Papelera; un programa de prueba en tu registro, que se quita al acabar), así que solo corren si se piden:

    $env:AKANAME_PRUEBAS_REALES = 1; blood test -k Papelera; blood test -k desinstalador; Remove-Item Env:AKANAME_PRUEBAS_REALES

**Todavía no se han ejecutado.** Vaciar la Papelera no tiene prueba automática: se llevaría lo que haya en la tuya.

### Compilar y entregar

- `.\windows\compilar.ps1` revisa, prueba y deja `windows\Akaname.exe`, con icono y descripción. Firma si encuentra un certificado de firma de código.
- `.\windows\icono.ps1` rehace `Akaname.ico` a partir de `Akaname.icns`.
- `windows\Instalar.cmd`, con doble clic, llama a `instalar.ps1` y abre la app. Lo instala solo para tu cuenta, sin administrador, con acceso en el menú Inicio y entrada en Aplicaciones. `-Quitar` lo desinstala.

### Pendiente

- Firmar: hace falta comprar un certificado. Sin él, Windows avisa de «editor desconocido».
- Sin probar: OneDrive con archivos sin descargar, discos exFAT o ReFS, y pantallas con escala distinta del 100 %.
- No se limpia nada de `AppData\Roaming` (Discord, VS Code) ni de `AppData\Local\Microsoft` (Edge): están en la lista de intocables.
- Con Docker instalado, consultarlo puede enseñar una consola un instante.

## Primero, comprobar el terreno

Blood en Windows x64 es experimental. Su guía dice que las apps con `ui` pasaron las pruebas en un compilador anterior y no se han repetido.

1. `blood --version` (el proyecto se hizo con 0.0.25; `package.lock` fija esos paquetes).
2. Hace falta Clang 16+ con `lld-link.exe`, y Visual Studio Build Tools con el SDK de Windows.
3. Un proyecto aparte con `ui` y `ui.app`: ventana, texto, un botón, `v.canvas` y `v.icon`. **Si esto falla, parar y contarlo antes de portar.**

Guía oficial: https://github.com/anomalyco/blood/blob/v0.0.25/docs/windows-bootstrap.md

## Qué hay en cada archivo

| Archivos | Estado |
|---|---|
| `theme` `widgets` `treemap` `format` | Sin nada de macOS |
| `screens` `state` `update` `saved` `work` | Casi todo sirve; cambian rutas, textos («Ajustes», «Library») y carpetas de datos |
| `window` | Sirve el bucle; cambian `system_look`, `has_full_access`, `guide` y `stay_awake` |
| `scan` | Sirve el reparto entre hilos y el progreso; cambia cómo se lee una carpeta |
| `rules` `find` `apps` `clean` | Mismas funciones; en Windows responden `win_rules` y `win` |
| `mac` `appkit` `usage` `guide.m` | macOS; en Windows, `win.c` y `win_do.c` |
| `icon.swift` `build.sh` `shots.sh` | Solo macOS; en Windows, la carpeta `windows` |

`mac.blood` (18 funciones) y `appkit.blood` son `extern service`: con sus símbolos no enlaza en Windows. El sistema se consulta con `std.os.target()`. En `package.blood`, `Ffi` separa `macos: Link` y `windows: Link` (`c_sources`, `libs`); el paquete `ui` es buen ejemplo.

## Equivalencias por investigar y verificar

| macOS | Windows |
|---|---|
| `getattrlistbulk` (tamaño real en disco) | `GetFileInformationByHandleEx` o `FindFirstFileEx`; cuidado con enlaces duros, archivos dispersos y OneDrive sin descargar |
| Enlaces simbólicos | También *junctions* y otros *reparse points*: no seguirlos nunca, ni al medir ni al borrar |
| `realpath` en `is_canonical` | `GetFinalPathNameByHandle`; comparar sin distinguir mayúsculas; nombres cortos 8.3 |
| `trashItemAtURL` | `IFileOperation` con `FOFX_RECYCLEONDELETE`, comprobando que **no** borre de forma permanente si no cabe en la Papelera |
| `statfs` | `GetDiskFreeSpaceEx`, una unidad por letra |
| App en la Papelera y sus datos | El desinstalador registrado en `...\CurrentVersion\Uninstall` (HKLM, HKCU y WOW6432Node). No borrar la carpeta a mano |
| Acceso total al disco | No existe. No pedir administrador para funcionar |
| `proc_*` en Recursos | `EnumProcesses`, `GetProcessTimes`, `GetProcessMemoryInfo` |
| `defaults AppleInterfaceStyle` | `AppsUseLightTheme` en el registro |
| Iconos SF Symbols (`v.icon`) | Comprobar si `ui` los dibuja en Windows; si no, dibujarlos con `v.canvas` |
| `Library/Caches` | `%LOCALAPPDATA%`, con lista de cachés conocidas |

## Intocable en Windows (punto de partida)

`Windows`, `Program Files`, `Program Files (x86)`, `ProgramData`, `Recovery`, `System Volume Information`, `$Recycle.Bin` (solo vaciarla con su API), `pagefile.sys`, `hiberfil.sys`, la raíz de cada unidad y de cada usuario, `NTUSER.DAT*`, `AppData\Roaming`, `AppData\Local\Microsoft`, `AppData\Local\Packages`, OneDrive, `.ssh` y los demás secretos de `rules.blood`.

## Fases

1. **Ver:** ventana, bienvenida sin permisos, análisis, mapa y Explorar. Sin borrar. Comparar totales con el Explorador de Windows.
2. **Limpiar:** `node_modules`, `target` y demás artefactos, cachés conocidas y Papelera, con pruebas.
3. **Desinstalar y Recursos.**
4. **Entregar:** `Akaname-<versión>-windows-x64.exe` con icono (`windows: Windows { icon: ... }`, a partir del mismo dibujo) y su `.sha256`. Sin firmar, como la de Mac: el README debe explicar el aviso de SmartScreen. Se publica en el mismo release que el `.dmg` (`release.sh`), y solo si la fase 2 tiene sus pruebas de borrado pasando.

## Detalles de Blood que ya costaron tiempo

- En Windows `text_box` no centra varias líneas (`centered` lo hace a mano) y los iconos que `ui` no conoce salen como un punto (`icon` los cambia).
- Un `canvas` guarda 256 trazos y descarta el resto sin avisar; las curvas gastan varios.
- Una closure que captura no se puede guardar en una variable: usar una función.
- El elemento de un `for` es prestado: `clone()` para guardarlo.
- Cada símbolo externo nuevo va en `ffi.symbols` de `package.blood`.
- `blood check` a secas rechaza código sin usar del paquete `objc`; `check.sh` revisa archivo por archivo.
