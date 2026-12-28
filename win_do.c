// Lo único que cambia algo en Windows: borrar, mandar a la Papelera, vaciarla, abrir un desinstalador y cerrar una app.
// Quién puede pedirlo y con qué comprobaciones lo decide `clean.blood`. Aquí solo hay seguros de más.

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32

#include "win.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdlib.h>
#include <string.h>

// ---- Borrar para siempre

typedef struct Path { wchar_t *text; size_t len, cap; } Path;

static bool grow(Path *p, size_t extra) {
    if (p->len + extra + 2 <= p->cap) return true;
    size_t cap = (p->len + extra + 2) * 2;
    wchar_t *text = realloc(p->text, cap * sizeof(wchar_t));
    if (!text) return false;
    p->text = text;
    p->cap = cap;
    return true;
}

typedef struct Names { uint8_t *data; size_t len, cap; } Names;

// La lista entera antes de tocar nada: borrar mientras se lee se salta archivos. Cada uno: u32 letras, u32 si es carpeta, nombre.
static DWORD list(HANDLE h, Names *names) {
    uint64_t *raw = malloc(65536);
    if (!raw) return ERROR_OUTOFMEMORY;
    DWORD why = 0;
    while (why == 0) {
        if (!GetFileInformationByHandleEx(h, FileIdBothDirectoryInfo, raw, 65536)) {
            why = GetLastError();
            break;
        }
        const uint8_t *at = (const uint8_t *)raw;
        for (;;) {
            const FILE_ID_BOTH_DIR_INFO *e = (const FILE_ID_BOTH_DIR_INFO *)(const void *)at;
            uint32_t n = e->FileNameLength / sizeof(wchar_t), dir = (e->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            bool dots = e->FileName[0] == L'.' && (n == 1 || (n == 2 && e->FileName[1] == L'.'));
            if (!dots && n > 0) {
                size_t need = 8 + (size_t)e->FileNameLength;
                if (names->len + need > names->cap) {
                    size_t cap = (names->len + need) * 2;
                    uint8_t *data = realloc(names->data, cap);
                    if (!data) { why = ERROR_OUTOFMEMORY; break; }
                    names->data = data;
                    names->cap = cap;
                }
                memcpy(names->data + names->len, &n, 4);
                memcpy(names->data + names->len + 4, &dir, 4);
                memcpy(names->data + names->len + 8, e->FileName, e->FileNameLength);
                names->len += need;
            }
            if (e->NextEntryOffset == 0) break;
            at += e->NextEntryOffset;
        }
    }
    free(raw);
    return why == ERROR_NO_MORE_FILES ? 0 : why;
}

// Borra por el asa ya abierta: es seguro que se va lo que se miró, aunque alguien cambie la ruta.
static DWORD drop(HANDLE h) {
    // Borrar, liberar el nombre al momento y sin que importe «solo lectura».
    FILE_DISPOSITION_INFO_EX modern = {.Flags = FILE_DISPOSITION_FLAG_DELETE | FILE_DISPOSITION_FLAG_POSIX_SEMANTICS | FILE_DISPOSITION_FLAG_IGNORE_READONLY_ATTRIBUTE};
    if (SetFileInformationByHandle(h, FileDispositionInfoEx, &modern, sizeof(modern))) return 0;
    DWORD why = GetLastError();
    if (why != ERROR_INVALID_PARAMETER && why != ERROR_INVALID_FUNCTION && why != ERROR_NOT_SUPPORTED) return why;
    // exFAT y similares no lo entienden.
    FILE_DISPOSITION_INFO plain = {.DeleteFile = TRUE};
    return SetFileInformationByHandle(h, FileDispositionInfo, &plain, sizeof(plain)) ? 0 : GetLastError();
}

// Un enlace se borra a sí mismo: nunca se entra en él. Si algo no se deja, sigue con lo demás y devuelve el primer motivo.
static DWORD erase(Path *p, bool dir, int depth) {
    if (depth > 1000) return ERROR_FILENAME_EXCED_RANGE;
    // Sin FILE_SHARE_DELETE: mientras se vacía, nadie puede cambiar esta carpeta por un enlace a otro sitio.
    HANDLE h = CreateFileW(p->text, DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE | (dir ? FILE_LIST_DIRECTORY : 0), FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : GetLastError();
    FILE_ATTRIBUTE_TAG_INFO info;
    DWORD first = 0;
    if (!GetFileInformationByHandleEx(h, FileAttributeTagInfo, &info, sizeof(info))) first = GetLastError();
    // Borrar aquí lo de OneDrive y similares lo borraría también en la nube.
    else if ((info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (info.ReparseTag & 0xFFFF0FFFu) == IO_REPARSE_TAG_CLOUD) first = ERROR_NOT_SUPPORTED;
    // Cambió entre la lista y ahora.
    else if (((info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) != dir) first = ERROR_DIRECTORY;
    else if (dir && !(info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        Names names = {0};
        first = list(h, &names);
        size_t len = p->len;
        for (size_t at = 0; at < names.len;) {
            uint32_t n, child;
            memcpy(&n, names.data + at, 4);
            memcpy(&child, names.data + at + 4, 4);
            DWORD why = ERROR_OUTOFMEMORY;
            if (grow(p, n + 1)) {
                p->text[len] = L'\\';
                memcpy(p->text + len + 1, names.data + at + 8, n * sizeof(wchar_t));
                p->len = len + 1 + n;
                p->text[p->len] = 0;
                why = erase(p, child != 0, depth + 1);
            }
            if (why && !first) first = why;
            p->len = len;
            p->text[len] = 0;
            at += 8 + (size_t)n * sizeof(wchar_t);
        }
        free(names.data);
    }
    if (!first) first = drop(h);
    CloseHandle(h);
    return first;
}

// 0 si se borró todo; si no, el error de Windows. Ni raíces ni enlaces: eso nunca es lo que se confirmó.
int32_t akaname_win_remove(const uint8_t *path, size_t len) {
    if (len < 6 || path[1] != ':' || path[2] != '/') return ERROR_BAD_PATHNAME;
    // Nunca una carpeta de la raíz, ni nada con «..», ni dentro de Windows o de los programas.
    int slashes = 0;
    for (size_t i = 0; i < len; i++) {
        if (path[i] == '/') slashes++;
        if (path[i] == '\\' || (path[i] == '.' && i + 1 < len && path[i + 1] == '.' && path[i - 1] == '/')) return ERROR_BAD_PATHNAME;
    }
    if (slashes < 2 || path[len - 1] == '/') return ERROR_BAD_PATHNAME;
    static const char *const NEVER[] = {"windows/", "program files", "programdata/", "$recycle.bin/", "system volume information/", "recovery/"};
    for (size_t i = 0; i < sizeof(NEVER) / sizeof(*NEVER); i++) {
        size_t n = strlen(NEVER[i]);
        if (len - 3 >= n && _strnicmp((const char *)path + 3, NEVER[i], n) == 0) return ERROR_ACCESS_DENIED;
    }
    Path p = {.text = akaname_wide(path, len, true, 0)};
    if (!p.text) return ERROR_BAD_PATHNAME;
    p.len = wcslen(p.text);
    p.cap = p.len + 1;
    DWORD a = GetFileAttributesW(p.text), why;
    if (a == INVALID_FILE_ATTRIBUTES) why = GetLastError();
    else if (a & FILE_ATTRIBUTE_REPARSE_POINT) why = ERROR_NOT_SUPPORTED;
    else why = erase(&p, (a & FILE_ATTRIBUTE_DIRECTORY) != 0, 0);
    free(p.text);
    return (int32_t)why;
}

// ---- Papelera

enum { RECYCLED = 0, FAILED_TO = 1, TOO_BIG = 2, NO_BIN = 3 };

// Vigila que cada cosa vaya de verdad a la Papelera. Windows, si no puede, la borraría para siempre.
typedef struct Watch { IFileOperationProgressSink sink; bool refused, recycled; } Watch;

static HRESULT STDMETHODCALLTYPE watch_query(IFileOperationProgressSink *s, REFIID id, void **out) {
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IFileOperationProgressSink)) { *out = NULL; return E_NOINTERFACE; }
    *out = s;
    return S_OK;
}
// Vive en la pila de `recycle`, más que la operación.
static ULONG STDMETHODCALLTYPE watch_ref(IFileOperationProgressSink *s) { (void)s; return 1; }
static HRESULT STDMETHODCALLTYPE watch_start(IFileOperationProgressSink *s) { (void)s; return S_OK; }
static HRESULT STDMETHODCALLTYPE watch_finish(IFileOperationProgressSink *s, HRESULT r) { (void)s; (void)r; return S_OK; }
static HRESULT STDMETHODCALLTYPE watch_pre_rename(IFileOperationProgressSink *s, DWORD f, IShellItem *a, LPCWSTR n) { (void)s; (void)f; (void)a; (void)n; return E_ABORT; }
static HRESULT STDMETHODCALLTYPE watch_post_rename(IFileOperationProgressSink *s, DWORD f, IShellItem *a, LPCWSTR n, HRESULT r, IShellItem *b) { (void)s; (void)f; (void)a; (void)n; (void)r; (void)b; return S_OK; }
static HRESULT STDMETHODCALLTYPE watch_pre_copy(IFileOperationProgressSink *s, DWORD f, IShellItem *a, IShellItem *b, LPCWSTR n) { (void)s; (void)f; (void)a; (void)b; (void)n; return E_ABORT; }
static HRESULT STDMETHODCALLTYPE watch_post_copy(IFileOperationProgressSink *s, DWORD f, IShellItem *a, IShellItem *b, LPCWSTR n, HRESULT r, IShellItem *c) { (void)s; (void)f; (void)a; (void)b; (void)n; (void)r; (void)c; return S_OK; }
static HRESULT STDMETHODCALLTYPE watch_pre_delete(IFileOperationProgressSink *s, DWORD flags, IShellItem *item) {
    (void)item;
    if (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) return S_OK;
    ((Watch *)s)->refused = true;
    return E_ABORT;
}
static HRESULT STDMETHODCALLTYPE watch_post_delete(IFileOperationProgressSink *s, DWORD f, IShellItem *a, HRESULT r, IShellItem *made) {
    (void)f; (void)a;
    // `made` es lo que quedó en la Papelera. Sin ello no hay nada que recuperar.
    ((Watch *)s)->recycled = SUCCEEDED(r) && made != NULL;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE watch_pre_new(IFileOperationProgressSink *s, DWORD f, IShellItem *a, LPCWSTR n) { (void)s; (void)f; (void)a; (void)n; return E_ABORT; }
static HRESULT STDMETHODCALLTYPE watch_post_new(IFileOperationProgressSink *s, DWORD f, IShellItem *a, LPCWSTR n, LPCWSTR t, DWORD w, HRESULT r, IShellItem *b) { (void)s; (void)f; (void)a; (void)n; (void)t; (void)w; (void)r; (void)b; return S_OK; }
static HRESULT STDMETHODCALLTYPE watch_progress(IFileOperationProgressSink *s, UINT t, UINT d) { (void)s; (void)t; (void)d; return S_OK; }

static IFileOperationProgressSinkVtbl WATCH = {
    watch_query, watch_ref, watch_ref, watch_start, watch_finish, watch_pre_rename, watch_post_rename, watch_pre_copy, watch_post_copy,
    watch_pre_copy, watch_post_copy, watch_pre_delete, watch_post_delete, watch_pre_new, watch_post_new, watch_progress, watch_start, watch_start, watch_start,
};

// Tamaño de lo que se va a mover, sin entrar en enlaces. Deja de contar al pasar de `limit`.
static uint64_t weigh(Path *p, uint64_t limit, int depth) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (depth > 1000 || !GetFileAttributesExW(p->text, GetFileExInfoStandard, &a)) return 0;
    if (!(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return ((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    if (a.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) return 0;
    size_t len = p->len;
    if (!grow(p, 2)) return UINT64_MAX;
    wcscpy_s(p->text + len, p->cap - len, L"\\*");
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW(p->text, FindExInfoBasic, &f, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
    p->text[len] = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    uint64_t sum = 0;
    do {
        if (wcscmp(f.cFileName, L".") == 0 || wcscmp(f.cFileName, L"..") == 0) continue;
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { sum += ((uint64_t)f.nFileSizeHigh << 32) | f.nFileSizeLow; continue; }
        size_t n = wcslen(f.cFileName);
        if (!grow(p, n + 1)) { sum = UINT64_MAX; break; }
        p->text[len] = L'\\';
        wmemcpy(p->text + len + 1, f.cFileName, n + 1);
        p->len = len + 1 + n;
        uint64_t inside = weigh(p, limit, depth + 1);
        sum = inside == UINT64_MAX ? UINT64_MAX : sum + inside;
        p->len = len;
        p->text[len] = 0;
    } while (sum <= limit && FindNextFileW(h, &f));
    FindClose(h);
    return sum;
}

// Cuánto admite la Papelera de esa unidad. 0 si no tiene o si está puesta para borrar al momento.
static uint64_t bin_room(const wchar_t *path) {
    wchar_t root[MAX_PATH], volume[64], key[256];
    if (!GetVolumePathNameW(path, root, MAX_PATH) || GetDriveTypeW(root) != DRIVE_FIXED) return 0;
    ULARGE_INTEGER total = {0};
    if (!GetDiskFreeSpaceExW(root, NULL, &total, NULL)) return 0;
    // Nadie ha abierto aún esa Papelera: se supone la vigésima parte, menos de lo que Windows da.
    uint64_t room = total.QuadPart / 20;
    if (GetVolumeNameForVolumeMountPointW(root, volume, 64)) {
        const wchar_t *id = wcschr(volume, L'{');
        if (id) {
            wcscpy_s(key, 256, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\BitBucket\\Volume\\");
            wcsncat_s(key, 256, id, 38);
            DWORD value = 0, size = sizeof(value);
            if (RegGetValueW(HKEY_CURRENT_USER, key, L"NukeOnDelete", RRF_RT_REG_DWORD, NULL, &value, &size) == ERROR_SUCCESS && value != 0) return 0;
            size = sizeof(value);
            if (RegGetValueW(HKEY_CURRENT_USER, key, L"MaxCapacity", RRF_RT_REG_DWORD, NULL, &value, &size) == ERROR_SUCCESS) room = (uint64_t)value << 20;
        }
    }
    return room;
}

static int32_t recycle(const wchar_t *path) {
    uint64_t room = bin_room(path);
    if (room == 0) return NO_BIN;
    Path p = {.text = _wcsdup(path), .len = wcslen(path)};
    if (!p.text) return FAILED_TO;
    p.cap = p.len + 1;
    uint64_t bytes = weigh(&p, room, 0);
    free(p.text);
    if (bytes >= room) return TOO_BIG;

    IFileOperation *op = NULL;
    IShellItem *item = NULL;
    Watch watch = {.sink = {.lpVtbl = &WATCH}};
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_ALL, &IID_IFileOperation, (void **)&op))) {
        // Sin FOF_NO_CONNECTED_ELEMENTS, «foto.htm» se llevaría también «foto_files».
        DWORD flags = FOF_ALLOWUNDO | FOF_NO_UI | FOF_NO_CONNECTED_ELEMENTS | FOFX_RECYCLEONDELETE | FOFX_ADDUNDORECORD | FOFX_EARLYFAILURE;
        if (SUCCEEDED(IFileOperation_SetOperationFlags(op, flags)) && SUCCEEDED(SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&item)) &&
            SUCCEEDED(IFileOperation_DeleteItem(op, item, &watch.sink))) IFileOperation_PerformOperations(op);
    }
    if (item) IShellItem_Release(item);
    if (op) IFileOperation_Release(op);
    if (watch.recycled) return RECYCLED;
    return watch.refused ? NO_BIN : FAILED_TO;
}

// ---- Órdenes que Windows quiere en un hilo propio

typedef struct Order { int kind; const wchar_t *text, *args; int32_t result; } Order;
enum { RECYCLE, EMPTY, LAUNCH };

static DWORD WINAPI obey(void *data) {
    Order *o = data;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (SUCCEEDED(com)) {
        if (o->kind == RECYCLE) o->result = recycle(o->text);
        if (o->kind == EMPTY) o->result = SUCCEEDED(SHEmptyRecycleBinW(NULL, o->text, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND)) ? 0 : 1;
        if (o->kind == LAUNCH) {
            // Si hace falta permiso de administrador, lo pide Windows en nombre del desinstalador.
            SHELLEXECUTEINFOW run = {.cbSize = sizeof(run), .fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI, .lpFile = o->text, .lpParameters = o->args, .nShow = SW_SHOWNORMAL};
            o->result = ShellExecuteExW(&run) ? 0 : (int32_t)GetLastError();
        }
        CoUninitialize();
    }
    return 0;
}

static int32_t give(Order o) {
    o.result = 1;
    HANDLE t = CreateThread(NULL, 0, obey, &o, 0, NULL);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    return o.result;
}

// 0 si está en la Papelera, 1 si no se pudo, 2 si no cabe y 3 si esa unidad no tiene.
int32_t akaname_win_trash(const uint8_t *path, size_t len) {
    if (len < 4 || path[1] != ':' || path[2] != '/') return FAILED_TO;
    wchar_t *w = akaname_wide(path, len, false, 0);
    if (!w) return FAILED_TO;
    int32_t r = give((Order){.kind = RECYCLE, .text = w});
    free(w);
    return r;
}

// Vacía la Papelera de una sola unidad.
int32_t akaname_win_empty(uint32_t letter) {
    if (letter < 'A' || letter > 'Z') return 1;
    wchar_t root[] = L"C:\\";
    root[0] = (wchar_t)letter;
    return give((Order){.kind = EMPTY, .text = root});
}

// Abre el desinstalador que el propio programa registró. 0 si se abrió.
int32_t akaname_win_uninstall(const uint8_t *id, size_t len) {
    HKEY key = akaname_open_program(id, len);
    if (!key) return ERROR_FILE_NOT_FOUND;
    wchar_t command[4096], file[2048], text[4096];
    const wchar_t *args = L"";
    bool ok = akaname_reg_text(key, L"UninstallString", command, 4096);
    RegCloseKey(key);
    if (!ok || !akaname_split_command(command, file, 2048, &args)) return ERROR_FILE_NOT_FOUND;
    wcscpy_s(text, 4096, args);
    // Muchos MSI registran «/I», que abre su menú de cambiar o reparar. «/X» es quitar.
    size_t n = wcslen(file);
    if (n > 12 && _wcsicmp(file + n - 12, L"\\msiexec.exe") == 0 && _wcsnicmp(text, L"/I", 2) == 0) text[1] = L'X';
    return give((Order){.kind = LAUNCH, .text = file, .args = text});
}

// ---- Cerrar una app

typedef struct Closing { DWORD pid; int32_t count; } Closing;

static BOOL CALLBACK close_window(HWND window, LPARAM data) {
    Closing *c = (Closing *)data;
    DWORD pid = 0;
    if (GetWindowThreadProcessId(window, &pid) && pid == c->pid && akaname_is_app_window(window) && PostMessageW(window, WM_CLOSE, 0, 0)) c->count++;
    return TRUE;
}

// Como pulsar la X de cada ventana: la app puede preguntar si guardar. Devuelve a cuántas se lo pidió.
int32_t akaname_win_quit(int32_t pid) {
    Closing c = {.pid = (DWORD)pid};
    if (pid > 0) EnumWindows(close_window, (LPARAM)&c);
    return c.count;
}

#else

// En macOS nadie las llama: existen para que enlace aunque el compilador no descarte esas ramas.
int32_t akaname_win_remove(const uint8_t *path, size_t len) { (void)path; (void)len; return 1; }
int32_t akaname_win_trash(const uint8_t *path, size_t len) { (void)path; (void)len; return 1; }
int32_t akaname_win_empty(uint32_t letter) { (void)letter; return 1; }
int32_t akaname_win_uninstall(const uint8_t *id, size_t len) { (void)id; (void)len; return 1; }
int32_t akaname_win_quit(int32_t pid) { (void)pid; return 0; }

#endif
