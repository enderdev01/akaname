// Lo que Akaname le pregunta a Windows. Solo lee: lo que borra, mueve o cierra algo está en `win_do.c`.
// Los textos entran y salen en UTF-8, con «/» entre carpetas y sin barra final («C:» es la raíz).

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32

#include "win.h"
#include <winioctl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <psapi.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FILE_ATTRIBUTE_RECALL_ON_OPEN
#define FILE_ATTRIBUTE_RECALL_ON_OPEN 0x00040000
#endif
#ifndef FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
#define FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS 0x00400000
#endif

wchar_t *akaname_wide(const uint8_t *path, size_t len, bool verbatim, size_t extra) {
    if (len == 0 || len > 32000) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path, (int)len, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *out = malloc(((size_t)n + 6 + extra) * sizeof(wchar_t));
    if (!out) return NULL;
    size_t at = 0;
    if (verbatim && len >= 2 && path[1] == ':') { memcpy(out, L"\\\\?\\", 4 * sizeof(wchar_t)); at = 4; }
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)path, (int)len, out + at, n);
    for (size_t i = at; i < at + (size_t)n; i++) {
        if (out[i] == 0) { free(out); return NULL; }
        if (out[i] == L'/') out[i] = L'\\';
    }
    at += (size_t)n;
    // «C:» a secas sería la carpeta actual de esa unidad, no su raíz.
    if (out[at - 1] == L':') out[at++] = L'\\';
    out[at] = 0;
    return out;
}

#define RAW_SIZE 40960

typedef struct OpenFolder {
    HANDLE handle;
    wchar_t *path;
    size_t len;
    uint64_t align; // Windows pide `raw` alineado a 8.
    uint8_t raw[RAW_SIZE];
} OpenFolder;

// Abre una carpeta para leer su lista. Si es un enlace, abre el enlace y no su destino. 0 si Windows no deja.
int64_t akaname_win_open(const uint8_t *path, size_t len) {
    OpenFolder *f = malloc(sizeof(OpenFolder));
    if (!f) return 0;
    // 260: el nombre más largo de un hijo, para `on_disk`.
    f->path = akaname_wide(path, len, true, 260);
    f->handle = f->path ? CreateFileW(f->path, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL)
                        : INVALID_HANDLE_VALUE;
    if (f->handle == INVALID_HANDLE_VALUE) { free(f->path); free(f); return 0; }
    f->len = wcslen(f->path);
    if (f->path[f->len - 1] != L'\\') f->path[f->len++] = L'\\';
    return (int64_t)(intptr_t)f;
}

void akaname_win_close(int64_t folder) {
    OpenFolder *f = (OpenFolder *)(intptr_t)folder;
    CloseHandle(f->handle);
    free(f->path);
    free(f);
}

// Lo que de verdad ocupa un archivo comprimido, disperso o que solo está en la nube. No lo abre ni lo descarga.
static uint64_t on_disk(OpenFolder *f, const wchar_t *name, size_t n, uint64_t fallback) {
    if (n > 255) return fallback;
    memcpy(f->path + f->len, name, n * sizeof(wchar_t));
    f->path[f->len + n] = 0;
    DWORD high = 0;
    DWORD low = GetCompressedFileSizeW(f->path, &high);
    if (low == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) return fallback;
    return ((uint64_t)high << 32) | low;
}

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

// Siguiente tanda de la lista. Devuelve los bytes escritos, 0 al terminar y -1 si falló.
// Cada registro: u32 largo, u32 marcas (1 carpeta, 2 no entrar), u64 peso en disco, u64 identidad, u32 fecha, u32 largo del nombre, nombre.
int32_t akaname_win_read(int64_t folder, uint8_t *out, size_t cap) {
    OpenFolder *f = (OpenFolder *)(intptr_t)folder;
    // Un nombre crece como mucho de 2 a 3 bytes por letra: con esto siempre cabe.
    if (cap < RAW_SIZE + RAW_SIZE / 2) return -1;
    size_t at = 0;
    while (at == 0) {
        if (!GetFileInformationByHandleEx(f->handle, FileIdBothDirectoryInfo, f->raw, RAW_SIZE)) {
            return GetLastError() == ERROR_NO_MORE_FILES ? 0 : -1;
        }
        const uint8_t *p = f->raw;
        for (;;) {
            const FILE_ID_BOTH_DIR_INFO *e = (const FILE_ID_BOTH_DIR_INFO *)(const void *)p;
            size_t n = e->FileNameLength / sizeof(wchar_t);
            bool dots = (n == 1 && e->FileName[0] == L'.') || (n == 2 && e->FileName[0] == L'.' && e->FileName[1] == L'.');
            if (!dots && n > 0) {
                DWORD a = e->FileAttributes;
                bool dir = (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
                uint32_t flags = dir ? 1u : 0u;
                uint64_t bytes = dir ? 0 : (uint64_t)e->AllocationSize.QuadPart;
                if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
                    // En un punto de análisis, EaSize trae su clase. Solo se entra en las carpetas de OneDrive y similares:
                    // enlaces, junctions, discos montados y lo que no se conoce llevan a otro sitio.
                    bool cloud = (e->EaSize & 0xFFFF0FFFu) == 0x9000001Au;
                    if (dir && !cloud) flags |= 2u;
                }
                // Leer esta carpeta haría que la nube la descargara.
                if (dir && (a & FILE_ATTRIBUTE_RECALL_ON_OPEN)) flags |= 2u;
                if (!dir && (a & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE | FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))) {
                    bytes = on_disk(f, e->FileName, n, bytes);
                }
                int64_t seconds = e->LastWriteTime.QuadPart / 10000000 - 11644473600LL;
                if (seconds < 0) seconds = 0;
                if (seconds > 4294967295LL) seconds = 4294967295LL;
                int name = WideCharToMultiByte(CP_UTF8, 0, e->FileName, (int)n, (char *)out + at + 32, (int)(cap - at - 32), NULL, NULL);
                if (name <= 0) return -1;
                put32(out + at, 32u + (uint32_t)name);
                put32(out + at + 4, flags);
                put64(out + at + 8, bytes);
                put64(out + at + 16, (uint64_t)e->FileId.QuadPart);
                put32(out + at + 24, (uint32_t)seconds);
                put32(out + at + 28, (uint32_t)name);
                at += 32u + (size_t)name;
            }
            if (e->NextEntryOffset == 0) break;
            p += e->NextEntryOffset;
        }
    }
    return (int32_t)at;
}

// `out`: total, libre y cuántos archivos y carpetas hay (0 si no se sabe). Falso si no hay disco.
int32_t akaname_win_capacity(const uint8_t *path, size_t len, uint64_t *out, size_t count) {
    if (count < 3) return 0;
    wchar_t *w = akaname_wide(path, len, false, 0);
    if (!w) return 0;
    ULARGE_INTEGER mine, total, unused;
    BOOL ok = GetDiskFreeSpaceExW(w, &mine, &total, &unused);
    out[0] = ok ? total.QuadPart : 0;
    out[1] = ok ? unused.QuadPart : 0;
    out[2] = 0;
    if (ok && w[1] == L':') {
        // La tabla de archivos de NTFS: un registro por archivo o carpeta. No hace falta ser administrador.
        wchar_t volume[] = L"\\\\.\\C:";
        volume[4] = w[0];
        HANDLE h = CreateFileW(volume, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            NTFS_VOLUME_DATA_BUFFER d;
            DWORD got = 0;
            if (DeviceIoControl(h, FSCTL_GET_NTFS_VOLUME_DATA, NULL, 0, &d, sizeof(d), &got, NULL) && d.BytesPerFileRecordSegment > 0) {
                out[2] = (uint64_t)d.MftValidDataLength.QuadPart / d.BytesPerFileRecordSegment;
            }
            CloseHandle(h);
        }
    }
    free(w);
    return ok ? 1 : 0;
}

// Nombre de la unidad `letter`. -1 si no hay disco fijo ni extraíble en ella: los de red y los CD no se miden.
int32_t akaname_win_drive(uint32_t letter, uint8_t *out, size_t cap) {
    if (letter < 'A' || letter > 'Z' || !(GetLogicalDrives() & (1u << (letter - 'A')))) return -1;
    wchar_t root[] = L"C:\\";
    root[0] = (wchar_t)letter;
    UINT kind = GetDriveTypeW(root);
    if (kind != DRIVE_FIXED && kind != DRIVE_REMOVABLE) return -1;
    // Un lector de tarjetas vacío no debe abrir un aviso pidiendo un disco.
    DWORD before = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &before);
    wchar_t name[MAX_PATH + 1] = L"";
    BOOL ok = GetVolumeInformationW(root, name, MAX_PATH + 1, NULL, NULL, NULL, NULL, 0);
    SetThreadErrorMode(before, NULL);
    if (!ok) return -1;
    size_t n = wcslen(name);
    return n == 0 ? 0 : WideCharToMultiByte(CP_UTF8, 0, name, (int)n, (char *)out, (int)cap, NULL, NULL);
}

int32_t akaname_win_dark(void) {
    DWORD light = 1, size = sizeof(light);
    LSTATUS got = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                               RRF_RT_REG_DWORD, NULL, &light, &size);
    return got == ERROR_SUCCESS && light == 0;
}

// Ajuste «Efectos de animación» apagado.
int32_t akaname_win_still(void) {
    BOOL moving = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &moving, 0) && !moving;
}

// Abre el Explorador con esa ruta elegida.
int32_t akaname_win_reveal(const uint8_t *path, size_t len) {
    wchar_t *w = akaname_wide(path, len, false, 0);
    if (!w) return 0;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    PIDLIST_ABSOLUTE item = NULL;
    HRESULT got = SHParseDisplayName(w, NULL, &item, 0, NULL);
    if (SUCCEEDED(got)) { got = SHOpenFolderAndSelectItems(item, 0, NULL, 0); CoTaskMemFree((void *)item); }
    if (SUCCEEDED(com)) CoUninitialize();
    free(w);
    return SUCCEEDED(got);
}

// UTF-8 con «/» y sin barra final. Devuelve los bytes, o 0 si no cabe.
static size_t put_path(const wchar_t *w, size_t n, uint8_t *out, size_t cap) {
    if (n == 0) return 0;
    int got = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, (char *)out, (int)(cap > 1000000 ? 1000000 : cap), NULL, NULL);
    if (got <= 0) return 0;
    for (int i = 0; i < got; i++) if (out[i] == '\\') out[i] = '/';
    while (got > 1 && out[got - 1] == '/') got--;
    return (size_t)got;
}

// La ruta verdadera, con las mayúsculas del disco y sin enlaces. Devuelve su largo, o 0 si no existe o está en otro equipo.
int32_t akaname_win_canonical(const uint8_t *path, size_t len, uint8_t *out, size_t cap) {
    wchar_t *w = akaname_wide(path, len, true, 0);
    if (!w) return 0;
    // Sin permiso de lectura: basta para preguntar el nombre y no descarga nada de la nube.
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return 0;
    wchar_t *real = malloc(33000 * sizeof(wchar_t));
    DWORD n = real ? GetFinalPathNameByHandleW(h, real, 33000, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS) : 0;
    CloseHandle(h);
    size_t got = 0;
    if (n > 6 && n < 33000 && wcsncmp(real, L"\\\\?\\", 4) == 0 && real[5] == L':') got = put_path(real + 4, n - 4, out, cap);
    free(real);
    return (int32_t)got;
}

// Bytes en la Papelera de una unidad. -1 si no se sabe.
int64_t akaname_win_bin(uint32_t letter) {
    wchar_t root[] = L"C:\\";
    root[0] = (wchar_t)letter;
    SHQUERYRBINFO info = {.cbSize = sizeof(info)};
    return SUCCEEDED(SHQueryRecycleBinW(root, &info)) ? info.i64Size : -1;
}

// ---- Procesos

bool akaname_is_app_window(HWND window) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || GetWindowTextLengthW(window) == 0) return false;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    // Las apps de la Tienda suspendidas conservan una ventana que no se ve.
    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked == 0;
}

typedef struct Windows { DWORD pids[1024]; size_t count; } Windows;

static BOOL CALLBACK note_window(HWND window, LPARAM data) {
    Windows *all = (Windows *)data;
    DWORD pid = 0;
    if (all->count < 1024 && akaname_is_app_window(window) && GetWindowThreadProcessId(window, &pid)) all->pids[all->count++] = pid;
    return TRUE;
}

typedef LONG(NTAPI *QueryProcess)(HANDLE, ULONG, void *, ULONG, ULONG *);
typedef LONG(NTAPI *QuerySystem)(ULONG, void *, ULONG, ULONG *);
typedef struct Text { USHORT bytes, cap; wchar_t *text; } Text;

static FARPROC from_ntdll(const char *name) { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name); }

// Carpeta de trabajo. Windows no la ofrece: se lee del bloque que cada proceso guarda sobre sí mismo.
// Las posiciones son las de 64 bits. Si algo no cuadra, no se sabe y ya.
static size_t folder_of(HANDLE p, QueryProcess query, wchar_t *out, size_t cap) {
    struct { LONG status; uint8_t *peb; ULONG_PTR rest[4]; } basic;
    uint8_t *params = NULL;
    Text t;
    SIZE_T got;
    if (query(p, 0, &basic, sizeof(basic), NULL) != 0 || !basic.peb) return 0;
    if (!ReadProcessMemory(p, basic.peb + 0x20, &params, sizeof(params), &got) || !params) return 0;
    if (!ReadProcessMemory(p, params + 0x38, &t, sizeof(t), &got) || !t.text || t.bytes == 0 || t.bytes / 2 > cap) return 0;
    return ReadProcessMemory(p, t.text, out, t.bytes, &got) ? t.bytes / 2 : 0;
}

static uint64_t ticks(FILETIME t) { return ((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime; }

// Los procesos de tu sesión. Con `details`, también su carpeta de trabajo y su orden, que cuestan más.
// Cada registro: u32 largo, i32 pid, u64 CPU en ns, u64 memoria, u64 arranque, u64 escrito, u32 marcas (1 con ventana),
// u32 largo de la ruta, de la carpeta y de la orden, y los tres textos. Devuelve los bytes, o -1 si no caben.
int32_t akaname_win_processes(int32_t details, uint8_t *out, size_t cap) {
    static const size_t HEAD = 56;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    DWORD pids[8192], bytes = 0;
    if (!K32EnumProcesses(pids, sizeof(pids), &bytes)) return 0;
    Windows *windows = calloc(1, sizeof(Windows));
    wchar_t *text = malloc(33000 * sizeof(wchar_t));
    uint8_t *raw = malloc(70000);
    QueryProcess query = (QueryProcess)(void *)from_ntdll("NtQueryInformationProcess");
    int32_t result = -1;
    size_t at = 0;
    if (!windows || !text || !raw || !query) goto done;
    EnumWindows(note_window, (LPARAM)windows);
    for (DWORD i = 0; i < bytes / sizeof(DWORD); i++) {
        DWORD theirs = 0;
        if (pids[i] == 0 || !ProcessIdToSessionId(pids[i], &theirs) || theirs != session) continue;
        HANDLE p = details ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pids[i]) : NULL;
        bool deep = p != NULL;
        if (!p) p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i]);
        if (!p) continue;
        FILETIME made, ended, kernel, user;
        DWORD n = 33000;
        if (!GetProcessTimes(p, &made, &ended, &kernel, &user) || !QueryFullProcessImageNameW(p, 0, text, &n)) { CloseHandle(p); continue; }
        // Tres letras de UTF-16 caben siempre en nueve bytes: con esto no hay textos cortados.
        if (at + HEAD + 3 * (size_t)n + (details ? 200000 : 0) > cap) { CloseHandle(p); goto done; }
        uint8_t *r = out + at;
        size_t used = HEAD;
        uint32_t path = (uint32_t)put_path(text, n, r + used, cap - at - used);
        used += path;
        uint32_t folder = 0, order = 0;
        if (deep) {
            size_t got = folder_of(p, query, text, 33000);
            folder = (uint32_t)put_path(text, got, r + used, cap - at - used);
            used += folder;
        }
        // ProcessCommandLineInformation
        if (details && query(p, 60, raw, 70000, NULL) == 0) {
            const Text *t = (const Text *)(const void *)raw;
            if (t->text) order = (uint32_t)put_path(t->text, t->bytes / 2, r + used, cap - at - used);
            used += order;
        }
        // Memoria propia, como el Administrador de tareas. Los Windows anteriores solo dan la total.
        struct { PROCESS_MEMORY_COUNTERS_EX base; SIZE_T own; ULONG64 shared; } memory = {0};
        uint64_t mine = 0;
        if (K32GetProcessMemoryInfo(p, (PROCESS_MEMORY_COUNTERS *)&memory, sizeof(memory))) mine = memory.own;
        else if (K32GetProcessMemoryInfo(p, (PROCESS_MEMORY_COUNTERS *)&memory, sizeof(memory.base))) mine = memory.base.WorkingSetSize;
        IO_COUNTERS io = {0};
        GetProcessIoCounters(p, &io);
        CloseHandle(p);
        uint32_t flags = 0;
        for (size_t k = 0; k < windows->count; k++) if (windows->pids[k] == pids[i]) flags = 1;
        uint64_t born = ticks(made) / 10000000;
        put32(r, (uint32_t)used);
        put32(r + 4, pids[i]);
        put64(r + 8, (ticks(kernel) + ticks(user)) * 100);
        put64(r + 16, mine);
        put64(r + 24, born > 11644473600ULL ? born - 11644473600ULL : 0);
        put64(r + 32, io.WriteTransferCount);
        put32(r + 40, flags);
        put32(r + 44, path);
        put32(r + 48, folder);
        put32(r + 52, order);
        at += used;
    }
    result = (int32_t)at;
done:
    free(windows);
    free(text);
    free(raw);
    return result;
}

// `out`: memoria física y cuánta pasó al disco.
int32_t akaname_win_memory(uint64_t *out, size_t count) {
    if (count < 2) return 0;
    MEMORYSTATUSEX m = {.dwLength = sizeof(m)};
    out[0] = GlobalMemoryStatusEx(&m) ? m.ullTotalPhys : 0;
    out[1] = 0;
    // SystemPageFileInformation: un registro por archivo de paginación.
    struct { ULONG next, total, used, peak; Text name; } file[16];
    QuerySystem query = (QuerySystem)(void *)from_ntdll("NtQuerySystemInformation");
    ULONG got = 0;
    if (query && query(18, file, sizeof(file), &got) == 0 && got > 0) {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const uint8_t *p = (const uint8_t *)file;
        for (;;) {
            ULONG next, used;
            memcpy(&next, p, 4);
            memcpy(&used, p + 8, 4);
            out[1] += (uint64_t)used * info.dwPageSize;
            if (next == 0) break;
            p += next;
        }
    }
    return 1;
}

// El nombre con el que se presenta un `.exe`. 0 si no lo dice.
int32_t akaname_win_app_name(const uint8_t *path, size_t len, uint8_t *out, size_t cap) {
    wchar_t *w = akaname_wide(path, len, false, 0);
    if (!w) return 0;
    int32_t got = 0;
    DWORD size = GetFileVersionInfoSizeW(w, NULL);
    void *data = size ? malloc(size) : NULL;
    if (data && GetFileVersionInfoW(w, 0, size, data)) {
        struct { WORD language, page; } *langs = NULL;
        UINT n = 0;
        if (VerQueryValueW(data, L"\\VarFileInfo\\Translation", (void **)&langs, &n) && n >= sizeof(*langs)) {
            wchar_t key[64];
            wchar_t *name = NULL;
            swprintf(key, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", langs[0].language, langs[0].page);
            if (VerQueryValueW(data, key, (void **)&name, &n) && n > 1) got = WideCharToMultiByte(CP_UTF8, 0, name, (int)wcsnlen(name, n), (char *)out, (int)cap, NULL, NULL);
        }
    }
    free(data);
    free(w);
    return got;
}

// ---- Programas instalados

static const wchar_t UNINSTALL[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

static HKEY open_list(char from) {
    HKEY key = NULL;
    REGSAM view = from == 'w' ? KEY_WOW64_32KEY : KEY_WOW64_64KEY;
    return RegOpenKeyExW(from == 'u' ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE, UNINSTALL, 0, KEY_READ | view, &key) == ERROR_SUCCESS ? key : NULL;
}

HKEY akaname_open_program(const uint8_t *id, size_t len) {
    if (len < 3 || len > 1000 || id[1] != '/' || (id[0] != 'u' && id[0] != 'm' && id[0] != 'w')) return NULL;
    wchar_t name[1024];
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)id + 2, (int)len - 2, name, 1023);
    if (n <= 0) return NULL;
    name[n] = 0;
    // Una barra entraría en otra clave.
    if (wcslen(name) != (size_t)n || wcschr(name, L'\\')) return NULL;
    HKEY list = open_list((char)id[0]), key = NULL;
    if (!list) return NULL;
    if (RegOpenKeyExW(list, name, 0, KEY_READ, &key) != ERROR_SUCCESS) key = NULL;
    RegCloseKey(list);
    return key;
}

bool akaname_reg_text(HKEY key, const wchar_t *name, wchar_t *out, DWORD cap) {
    DWORD size = cap * sizeof(wchar_t);
    return RegGetValueW(key, NULL, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, NULL, out, &size) == ERROR_SUCCESS && out[0] != 0;
}

static bool is_exe(const wchar_t *path) {
    if (!path[0] || path[1] != L':' || path[2] != L'\\') return false;
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool akaname_split_command(const wchar_t *command, wchar_t *file, size_t cap, const wchar_t **args) {
    while (*command == L' ') command++;
    if (*command == L'"') {
        const wchar_t *end = wcschr(++command, L'"');
        if (!end || (size_t)(end - command) >= cap) return false;
        wmemcpy(file, command, (size_t)(end - command));
        file[end - command] = 0;
        *args = end + 1;
        while (**args == L' ') (*args)++;
        return is_exe(file);
    }
    if (_wcsnicmp(command, L"msiexec", 7) == 0) {
        const wchar_t *rest = command + 7;
        if (_wcsnicmp(rest, L".exe", 4) == 0) rest += 4;
        if (*rest != L' ') return false;
        UINT n = GetSystemDirectoryW(file, (UINT)cap);
        if (n == 0 || n + 13 >= cap) return false;
        wcscpy_s(file + n, cap - n, L"\\msiexec.exe");
        while (*rest == L' ') rest++;
        *args = rest;
        return is_exe(file);
    }
    // Sin comillas, «C:\Program Files\X\quitar.exe /S» es ambigua: vale el primer corte que sea un archivo de verdad.
    for (const wchar_t *p = command; *p; p++) {
        if (_wcsnicmp(p, L".exe", 4) != 0 || (p[4] != 0 && p[4] != L' ')) continue;
        size_t n = (size_t)(p + 4 - command);
        if (n >= cap) return false;
        wmemcpy(file, command, n);
        file[n] = 0;
        if (!is_exe(file)) continue;
        *args = p + 4;
        while (**args == L' ') (*args)++;
        return true;
    }
    return false;
}

// Carpeta de un programa: la que declara o, si no la dice, la de su icono o la de su desinstalador.
static bool program_folder(HKEY key, wchar_t *out, DWORD cap) {
    if (akaname_reg_text(key, L"InstallLocation", out, cap)) {
        size_t n = wcslen(out);
        if (n >= 2 && out[0] == L'"' && out[n - 1] == L'"') { wmemmove(out, out + 1, n - 2); out[n - 2] = 0; }
        return out[0] != 0;
    }
    wchar_t text[2048];
    const wchar_t *args;
    if (akaname_reg_text(key, L"DisplayIcon", text, 2048)) {
        wchar_t *comma = wcsrchr(text, L',');
        if (comma) *comma = 0;
        if (!akaname_split_command(text, out, cap, &args)) out[0] = 0;
    }
    if (!out[0] && !(akaname_reg_text(key, L"UninstallString", text, 2048) && akaname_split_command(text, out, cap, &args))) return false;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash) return false;
    *slash = 0;
    // Copias del instalador guardadas aparte: no son la carpeta del programa.
    wchar_t windows[MAX_PATH];
    UINT n = GetWindowsDirectoryW(windows, MAX_PATH);
    return _wcsnicmp(out, windows, n) != 0 && !StrStrIW(out, L"\\Package Cache\\") && !StrStrIW(out, L"\\InstallShield Installation Information");
}

// Una línea por programa: identificador, nombre y carpeta, separados por tabuladores. Devuelve los bytes, o -1 si no caben.
int32_t akaname_win_programs(uint8_t *out, size_t cap) {
    size_t at = 0;
    for (const char *from = "umw"; *from; from++) {
        HKEY list = open_list(*from);
        if (!list) continue;
        for (DWORD i = 0;; i++) {
            wchar_t name[256], title[512], folder[2048] = L"";
            DWORD n = 256;
            if (RegEnumKeyExW(list, i, name, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            HKEY key;
            if (RegOpenKeyExW(list, name, 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
            DWORD hidden = 0, size = sizeof(hidden);
            RegGetValueW(key, NULL, L"SystemComponent", RRF_RT_REG_DWORD, NULL, &hidden, &size);
            wchar_t part_of[8];
            bool ok = hidden != 1 && !akaname_reg_text(key, L"ParentKeyName", part_of, 8) && akaname_reg_text(key, L"DisplayName", title, 512) && program_folder(key, folder, 2048);
            RegCloseKey(key);
            if (!ok || wcspbrk(name, L"\t\n") || wcspbrk(title, L"\t\n") || wcspbrk(folder, L"\t\n")) continue;
            if (at + 3 * (wcslen(name) + wcslen(title) + wcslen(folder)) + 8 > cap) { RegCloseKey(list); return -1; }
            out[at++] = (uint8_t)*from;
            out[at++] = '/';
            at += (size_t)WideCharToMultiByte(CP_UTF8, 0, name, -1, (char *)out + at, (int)(cap - at), NULL, NULL);
            out[at - 1] = '\t';
            at += (size_t)WideCharToMultiByte(CP_UTF8, 0, title, -1, (char *)out + at, (int)(cap - at), NULL, NULL);
            out[at - 1] = '\t';
            at += put_path(folder, wcslen(folder), out + at, cap - at);
            out[at++] = '\n';
        }
        RegCloseKey(list);
    }
    return (int32_t)at;
}

// Al revés: en Windows nadie llama a estas de macOS. Existen porque las pruebas se compilan sin descartar esas ramas.
// Todas responden que no se pudo.
int32_t getattrlistbulk(int32_t fd, uint32_t *wanted, uint8_t *buf, size_t size, uint64_t options) { (void)fd; (void)wanted; (void)buf; (void)size; (void)options; return -1; }
uint8_t *realpath(const uint8_t *path, uint8_t *out) { (void)path; (void)out; return NULL; }
int32_t statfs(const uint8_t *path, uint8_t *out) { (void)path; (void)out; return -1; }
int32_t proc_listallpids(uint8_t *buf, int32_t size) { (void)buf; (void)size; return -1; }
int32_t proc_pidinfo(int32_t pid, int32_t flavor, uint64_t arg, uint8_t *buf, int32_t size) { (void)pid; (void)flavor; (void)arg; (void)buf; (void)size; return -1; }
int32_t proc_pid_rusage(int32_t pid, int32_t flavor, uint8_t *buf) { (void)pid; (void)flavor; (void)buf; return -1; }
int32_t proc_pidpath(int32_t pid, uint8_t *buf, uint32_t size) { (void)pid; (void)buf; (void)size; return -1; }
uint32_t getuid(void) { return UINT32_MAX; }
int32_t mach_timebase_info(uint32_t *info) { (void)info; return -1; }
int32_t sysctlbyname(const uint8_t *name, uint8_t *out, uint64_t *size, const uint8_t *value, uint64_t value_size) { (void)name; (void)out; (void)size; (void)value; (void)value_size; return -1; }
int32_t setiopolicy_np(int32_t kind, int32_t scope, int32_t policy) { (void)kind; (void)scope; (void)policy; return -1; }
int32_t setpriority(int32_t which, uint32_t who, int32_t priority) { (void)which; (void)who; (void)priority; return -1; }
void akaname_guide_show(void) {}
void akaname_guide_hide(void) {}
int32_t akaname_guide_state(void) { return 3; }

#else

// En macOS nadie las llama: existen para que enlace aunque el compilador no descarte esas ramas.
int64_t akaname_win_open(const uint8_t *path, size_t len) { (void)path; (void)len; return 0; }
void akaname_win_close(int64_t folder) { (void)folder; }
int32_t akaname_win_read(int64_t folder, uint8_t *out, size_t cap) { (void)folder; (void)out; (void)cap; return -1; }
int32_t akaname_win_capacity(const uint8_t *path, size_t len, uint64_t *out, size_t count) { (void)path; (void)len; (void)out; (void)count; return 0; }
int32_t akaname_win_drive(uint32_t letter, uint8_t *out, size_t cap) { (void)letter; (void)out; (void)cap; return -1; }
int32_t akaname_win_dark(void) { return 0; }
int32_t akaname_win_still(void) { return 0; }
int32_t akaname_win_reveal(const uint8_t *path, size_t len) { (void)path; (void)len; return 0; }
int32_t akaname_win_canonical(const uint8_t *path, size_t len, uint8_t *out, size_t cap) { (void)path; (void)len; (void)out; (void)cap; return 0; }
int64_t akaname_win_bin(uint32_t letter) { (void)letter; return -1; }
int32_t akaname_win_processes(int32_t details, uint8_t *out, size_t cap) { (void)details; (void)out; (void)cap; return 0; }
int32_t akaname_win_memory(uint64_t *out, size_t count) { (void)out; (void)count; return 0; }
int32_t akaname_win_app_name(const uint8_t *path, size_t len, uint8_t *out, size_t cap) { (void)path; (void)len; (void)out; (void)cap; return 0; }
int32_t akaname_win_programs(uint8_t *out, size_t cap) { (void)out; (void)cap; return 0; }

#endif
