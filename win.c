// Lo que Akaname le pregunta a Windows. Solo lee: aquí no hay ninguna llamada que borre, mueva o escriba.
// Los textos entran y salen en UTF-8, con «/» entre carpetas y sin barra final («C:» es la raíz).

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#include <shlobj.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifndef FILE_ATTRIBUTE_RECALL_ON_OPEN
#define FILE_ATTRIBUTE_RECALL_ON_OPEN 0x00040000
#endif
#ifndef FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS
#define FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS 0x00400000
#endif

// Ruta como la espera Windows. `verbatim` le pone «\\?\», que admite rutas de más de 260 letras. Se libera con free.
static wchar_t *wide(const uint8_t *path, size_t len, bool verbatim, size_t extra) {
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
    f->path = wide(path, len, true, 260);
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
    wchar_t *w = wide(path, len, false, 0);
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
    wchar_t *w = wide(path, len, false, 0);
    if (!w) return 0;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    PIDLIST_ABSOLUTE item = NULL;
    HRESULT got = SHParseDisplayName(w, NULL, &item, 0, NULL);
    if (SUCCEEDED(got)) { got = SHOpenFolderAndSelectItems(item, 0, NULL, 0); CoTaskMemFree((void *)item); }
    if (SUCCEEDED(com)) CoUninitialize();
    free(w);
    return SUCCEEDED(got);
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

#endif
