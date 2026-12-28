// Lo que comparten `win.c`, que solo mira, y `win_do.c`, que es lo único que cambia algo en Windows.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define COBJMACROS
#include <windows.h>

// Ruta como la espera Windows. `verbatim` le pone «\\?\», que admite rutas de más de 260 letras. Se libera con free.
wchar_t *akaname_wide(const uint8_t *path, size_t len, bool verbatim, size_t extra);

// Una ventana de las que se ven en la barra de tareas: a la vista, con título y sin dueña.
bool akaname_is_app_window(HWND window);

// Abre la clave de un programa instalado: «u/», «m/» o «w/» (tuyo, de todos, de todos en 32 bits) y su nombre.
HKEY akaname_open_program(const uint8_t *id, size_t len);

// Un texto del registro, con sus variables ya resueltas. Falso si no está.
bool akaname_reg_text(HKEY key, const wchar_t *name, wchar_t *out, DWORD cap);

// Separa una orden de desinstalar en programa y argumentos. Falso si no es un `.exe` que exista, con su ruta completa.
bool akaname_split_command(const wchar_t *command, wchar_t *file, size_t cap, const wchar_t **args);
