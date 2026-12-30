# Akaname

Un limpiador de disco gratuito para Mac y Windows, pensado para quienes programan. Te enseña en qué se va el espacio y borra solo lo que se puede volver a generar.

El *akaname* es un espíritu de los cuentos japoneses que sale de noche a lamer la mugre. Este se ocupa de tu `node_modules`.

https://github.com/user-attachments/assets/78e4f4ea-6802-4785-a227-8c75671758a5

[Descarga el tráiler en mejor calidad](https://github.com/enderdev01/akaname/releases/download/v0.1.1/Akaname-trailer-1080p.mp4) (44 segundos, 30 MB).

![Mapa del disco por carpetas](docs/inicio.png)

## Qué hace

- **Desarrollo:** `node_modules`, `target`, `.next` y cachés de herramientas. Propone los proyectos que llevas tiempo sin tocar.
- **Basura:** cachés de apps, registros, instaladores usados y la Papelera.
- **Apps:** desinstala cualquiera junto con las cachés, los temporales y los datos que deja.
- **Categorías:** cuánto ocupan tus vídeos, imágenes, juegos, documentos y demás, con buscador.
- **Mapa del disco** que se va llenando mientras analiza, con un color por carpeta.
- **Recursos:** qué programas usan más procesador y memoria.
- **Siempre al día:** mientras está abierta vuelve a medir cada 30 minutos, despacio para que no se note.
- **Actualizaciones:** avisa con un botón cuando hay una versión nueva, comprueba su firma y se cambia sola. Si la hay al abrir, se actualiza antes de empezar.

![Limpieza de proyectos](docs/desarrollo.png)

## Antes de borrar

- Siempre pregunta, y muestra qué va a borrar y cuánto pesa.
- **Lo que se vuelve a generar** (dependencias, compilaciones, cachés) se borra para siempre.
- **Apps, instaladores y lo que elijas en el mapa** van a la Papelera, y puedes recuperarlos hasta que la vacíes.
- Si algo cambió después de preguntarte, o la app está abierta, no lo toca.
- Solo se conecta a GitHub para buscar versiones nuevas y descargarlas. No envía nada de tu disco ni de ti; GitHub ve tu dirección IP, como en cualquier descarga.

Es una versión temprana y se ofrece sin garantías. Ten una copia de seguridad de lo importante.

## Instalar en Mac

Necesitas un Mac con Apple Silicon (M1 o posterior) y macOS 15 o más nuevo.

1. Descarga el `.dmg` de la [última versión](https://github.com/enderdev01/akaname/releases/latest) y arrastra Akaname a **Aplicaciones**. No la abras desde el `.dmg`: el permiso del disco no funcionaría bien.
2. Ábrela. macOS avisará de que no puede verificarla, porque **no está firmada con una cuenta de pago de Apple**. Cierra el aviso.
3. Ve a **Ajustes del Sistema › Privacidad y seguridad**, baja hasta el final, pulsa **Abrir igualmente** y confirma. [Así lo explica Apple](https://support.apple.com/en-us/102445).
4. Pulsa **Dar acceso** y arrastra el icono a la lista. Sin ese permiso también funciona, pero no ve todas las carpetas.

Al instalar una versión nueva, macOS puede volver a pedirte el permiso. Si Akaname ya sale en la lista y no funciona, quítala con «−» y arrástrala otra vez.

Para comprobar la descarga, compara el resultado de `shasum -a 256` con la huella SHA-256 que GitHub muestra junto a cada archivo.

## Instalar en Windows

Necesitas Windows 11 de 64 bits. No pide ser administrador ni hay permisos que dar. Unas pocas carpetas de Windows y de otras cuentas no se pueden leer, y salen como «Sin acceso».

- **Sin instalar:** descarga el `.exe` de la [última versión](https://github.com/enderdev01/akaname/releases/latest) y ábrelo.
- **Instalado para tu cuenta:** descarga el `.zip` de Windows, descomprímelo entero y haz doble clic en `Instalar.cmd`. Al terminar se abre sola. Sale en el menú Inicio y se quita desde **Configuración › Aplicaciones**.

El `.exe` no está firmado: la primera vez Windows avisa de «editor desconocido».

![Confirmación antes de limpiar, en Windows](docs/windows.png)

En Windows, desinstalar abre el desinstalador del propio programa. No se tocan `AppData\Roaming`, los datos de Microsoft ni lo que esté en OneDrive.

## Ideas y fallos

Abre un [issue](https://github.com/enderdev01/akaname/issues). Di qué versión y qué sistema usas, y qué esperabas que pasara. No se aceptan pull requests: los cambios los hago yo.

## Compilarla

Está escrita en [Blood](https://github.com/anomalyco/blood) 0.0.25.

```sh
./check.sh     # revisa el código y pasa las pruebas
./build.sh     # deja la app en build/Akaname.app
./release.sh   # arma y firma lo que se publica
```

En Windows: `.\windows\compilar.ps1`. Los detalles están en [WINDOWS.md](WINDOWS.md).

## Licencia

Akaname es gratis, pero no es de código abierto. Puedes usarla y leer su código; no puedes redistribuirla ni publicar versiones derivadas. Los detalles están en [LICENSE](LICENSE), y las licencias de terceros en [AVISOS.txt](AVISOS.txt).
