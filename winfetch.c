/*
 * winfetch - neofetch for Windows. Pure C, Win32 only.
 * Build with: install.ps1 -Build
 */

#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00

/* winsock2.h must come before windows.h, and iphlpapi.h after both. */
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define C_ACCENT "\x1b[38;2;167;139;250m"
#define C_VALUE  "\x1b[38;2;210;212;216m"
#define C_DIM    "\x1b[38;2;110;114;122m"
#define C_RED    "\x1b[38;2;237;66;69m"
#define C_GREEN  "\x1b[38;2;123;192;60m"
#define C_BLUE   "\x1b[38;2;0;120;215m"
#define C_YELLOW "\x1b[38;2;255;185;0m"
#define C_RESET  "\x1b[0m"

/* label color, overridden by winfetch.conf */
static const char *g_accent = C_ACCENT;

enum FieldId {
    F_OS, F_CPU, F_GPU, F_RAM, F_DISK, F_DISPLAY, F_UPTIME, F_BATTERY, F_IP, F_COUNT
};
static unsigned g_enabled = (1u << F_COUNT) - 1;
static BOOL g_show_art = TRUE;

#define ART_LINES 16
#define INFO_MAX  13
#define INFO_LEN  192

/* Classic four-color Windows flag (adapted from neofetch, MIT license). */
static const char *const g_art[ART_LINES] = {
    C_RED    "        ,.=:!!t3Z3z.," C_RESET,
    C_RED    "       :tt:::tt333EE3" C_RESET,
    C_RED    "       Et:::ztt33EEEL" C_GREEN " @Ee.,      ..," C_RESET,
    C_RED    "      ;tt:::tt333EE7" C_GREEN " ;EEEEEEttttt33#" C_RESET,
    C_RED    "     :Et:::zt333EEQ." C_GREEN " $EEEEEttttt33QL" C_RESET,
    C_RED    "     it::::tt333EEF" C_GREEN " @EEEEEEttttt33F" C_RESET,
    C_RED    "    ;3=*^```\"*4EEV" C_GREEN " :EEEEEEttttt33@." C_RESET,
    C_BLUE   "    ,.=::::!t=., " C_RED "`" C_GREEN " @EEEEEEtttz33QF" C_RESET,
    C_BLUE   "   ;::::::::zt33)" C_GREEN "   \"4EEEtttji3P*" C_RESET,
    C_BLUE   "  :t::::::::tt33." C_YELLOW ":Z3z.." C_GREEN "  ``" C_YELLOW " ,..g." C_RESET,
    C_BLUE   "  i::::::::zt33F" C_YELLOW " AEEEtttt::::ztF" C_RESET,
    C_BLUE   " ;:::::::::t33V" C_YELLOW " ;EEEttttt::::t3" C_RESET,
    C_BLUE   " E::::::::zt33L" C_YELLOW " @EEEtttt::::z3F" C_RESET,
    C_BLUE   "{3=*^```\"*4E3)" C_YELLOW " ;EEEtttt:::::tZ`" C_RESET,
    C_BLUE   "             `" C_YELLOW " :EEEEtttt::::z7" C_RESET,
    C_YELLOW "                 \"VEzjt:;;z>*`" C_RESET
};

static int g_art_w;

static char g_info[INFO_MAX][INFO_LEN];
static int g_info_count;

static void setup_console(void)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;

    if (out == INVALID_HANDLE_VALUE || out == NULL) {
        return;
    }
    if (GetConsoleMode(out, &mode)) {
        (void)SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        (void)SetConsoleOutputCP(CP_UTF8);
    }
}

static void to_utf8(const wchar_t *in, char *out, int cap)
{
    if (WideCharToMultiByte(CP_UTF8, 0, in, -1, out, cap, NULL, NULL) <= 0) {
        out[0] = 0;
    }
}

static void to_wide(const char *in, wchar_t *out, int cap)
{
    if (MultiByteToWideChar(CP_UTF8, 0, in, -1, out, cap) <= 0) {
        out[0] = 0;
    }
}

static void exe_dir(wchar_t *out, size_t cap)
{
    DWORD n = GetModuleFileNameW(NULL, out, (DWORD)cap);

    if (n == 0 || n >= cap) {
        out[0] = 0;
        return;
    }
    while (n > 0 && out[n - 1] != L'\\') {
        n--;
    }
    out[n] = 0;
}

/* Width in terminal columns: ANSI escapes and UTF-8 continuation bytes
 * do not count. */
static int visible_width(const char *s)
{
    int width = 0;

    while (*s != 0) {
        if (*s == '\x1b') {
            while (*s != 0 && *s != 'm') {
                s++;
            }
            if (*s != 0) {
                s++;
            }
        } else if (((unsigned char)*s & 0xC0) != 0x80) {
            width++;
            s++;
        } else {
            s++;
        }
    }
    return width;
}

static void add_info(enum FieldId id, const char *label, const char *value)
{
    if ((g_enabled & (1u << id)) != 0 && g_info_count < INFO_MAX) {
        snprintf(g_info[g_info_count++], INFO_LEN, "%s%-9s%s%s",
                 g_accent, label, C_VALUE, value);
    }
}

static void reg_string(const wchar_t *key, const wchar_t *value, wchar_t *out, DWORD cap)
{
    DWORD size = cap * (DWORD)sizeof(wchar_t);

    out[0] = 0;
    RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ,
                 NULL, out, &size);
}

static void trim(wchar_t *s)
{
    wchar_t *start = s;
    size_t len;

    while (*start == L' ') {
        start++;
    }
    if (start != s) {
        memmove(s, start, (wcslen(start) + 1) * sizeof(wchar_t));
    }

    len = wcslen(s);
    while (len > 0 && s[len - 1] == L' ') {
        s[--len] = 0;
    }
}

static void init_art(void)
{
    int i;

    for (i = 0; i < ART_LINES; i++) {
        const int w = visible_width(g_art[i]);

        if (w > g_art_w) {
            g_art_w = w;
        }
    }
}

typedef struct ColorChoice {
    const wchar_t *name;
    const char *code;
} ColorChoice;

typedef struct FieldChoice {
    const wchar_t *name;
    enum FieldId id;
} FieldChoice;

static const ColorChoice colors[] = {
    {L"violet", C_ACCENT},
    {L"blue",   "\x1b[38;2;90;160;255m"},
    {L"green",  "\x1b[38;2;110;200;120m"},
    {L"red",    "\x1b[38;2;237;90;90m"},
    {L"orange", "\x1b[38;2;255;160;70m"},
    {L"yellow", "\x1b[38;2;230;200;80m"},
    {L"gray",   "\x1b[38;2;180;184;190m"},
    {L"grey",   "\x1b[38;2;180;184;190m"}
};

static const FieldChoice fields[] = {
    {L"os", F_OS}, {L"cpu", F_CPU}, {L"gpu", F_GPU}, {L"ram", F_RAM},
    {L"disk", F_DISK}, {L"display", F_DISPLAY}, {L"uptime", F_UPTIME},
    {L"battery", F_BATTERY}, {L"ip", F_IP}
};

/* key=value lines, UTF-8.  Unknown keys and values are ignored. */
static void load_config(void)
{
    static char bytes[16 * 1024];
    static wchar_t wide[16 * 1024];
    wchar_t path[MAX_PATH];
    wchar_t dir[MAX_PATH];
    HANDLE file;
    DWORD len = 0;
    wchar_t *line;

    /* Installed config first (%LOCALAPPDATA%\winfetch), then the portable
     * one next to the exe. */
    path[0] = 0;
    {
        wchar_t *local = _wgetenv(L"LOCALAPPDATA");

        if (local != NULL && *local != 0) {
            wsprintfW(path, L"%s\\winfetch\\winfetch.conf", local);
        }
    }
    file = path[0] != 0
        ? CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL)
        : INVALID_HANDLE_VALUE;
    if (file == INVALID_HANDLE_VALUE) {
        exe_dir(dir, MAX_PATH);
        wsprintfW(path, L"%swinfetch.conf", dir);
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (file == INVALID_HANDLE_VALUE) {
        return; /* defaults */
    }
    if (!ReadFile(file, bytes, sizeof(bytes) - 1, &len, NULL)) {
        CloseHandle(file);
        return;
    }
    CloseHandle(file);
    bytes[len] = 0;
    to_wide(bytes, wide, 16 * 1024);

    line = wide;
    while (*line != 0) {
        wchar_t *nl = wcschr(line, L'\n');
        wchar_t *eq;
        wchar_t *key;
        wchar_t *value;
        int i;

        if (nl != NULL) {
            *nl = 0;
        }
        key = line;
        while (*key == L' ' || *key == L'\t') {
            key++;
        }
        eq = wcschr(key, L'=');
        if (*key != 0 && *key != L'#' && eq != NULL) {
            *eq = 0;
            value = eq + 1;
            while (*value == L' ' || *value == L'\t') {
                value++;
            }
            {
                wchar_t *hash = wcschr(value, L'#');
                size_t vl;

                if (hash != NULL) {
                    *hash = 0;
                }
                vl = wcslen(value);
                while (vl > 0 && (value[vl - 1] == L' ' || value[vl - 1] == L'\t' || value[vl - 1] == L'\r')) {
                    value[--vl] = 0;
                }
            }

            if (wcscmp(key, L"art") == 0) {
                g_show_art = wcscmp(value, L"off") != 0;
            } else if (wcscmp(key, L"color") == 0) {
                for (i = 0; i < (int)(sizeof(colors) / sizeof(colors[0])); i++) {
                    if (wcscmp(value, colors[i].name) == 0) {
                        g_accent = colors[i].code;
                        break;
                    }
                }
            } else if (wcscmp(key, L"hide") == 0) {
                wchar_t *token = value;

                while (*token != 0) {
                    wchar_t *comma = wcschr(token, L',');
                    wchar_t *end;

                    if (comma != NULL) {
                        *comma = 0;
                    }
                    end = token + wcslen(token);
                    while (end > token && end[-1] == L' ') {
                        *--end = 0;
                    }
                    for (i = 0; i < (int)(sizeof(fields) / sizeof(fields[0])); i++) {
                        if (wcscmp(token, fields[i].name) == 0) {
                            g_enabled &= ~(1u << fields[i].id);
                            break;
                        }
                    }
                    if (comma == NULL) {
                        break;
                    }
                    token = comma + 1;
                    while (*token == L' ') {
                        token++;
                    }
                }
            }
        }

        if (nl == NULL) {
            break;
        }
        line = nl + 1;
    }
}

static void collect_identity(void)
{
    wchar_t user[64] = L"user";
    wchar_t host[64] = L"windows";
    DWORD cap = 64;
    char u[128];
    char h[128];

    GetUserNameW(user, &cap);
    cap = 64;
    GetComputerNameW(host, &cap);

    to_utf8(user, u, sizeof(u));
    to_utf8(host, h, sizeof(h));
    snprintf(g_info[g_info_count++], INFO_LEN,
             "%s\x1b[1m%s@%s" C_RESET, g_accent, u, h);

    {
        char dashes[INFO_LEN] = "";
        const int n = visible_width(g_info[0]);
        int i;
        int len = 0;

        for (i = 0; i < n && len + 4 < INFO_LEN; i++) {
            memcpy(dashes + len, "─", 3);
            len += 3;
        }
        dashes[len] = 0;
        snprintf(g_info[g_info_count++], INFO_LEN, C_DIM "%s" C_RESET, dashes);
    }
}

static void collect_os(void)
{
    wchar_t product[128] = L"Windows";
    wchar_t version[64] = L"";
    wchar_t build[32] = L"";
    wchar_t arch[16] = L"";
    SYSTEM_INFO si;
    char value[256];

    reg_string(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
               L"ProductName", product, 128);
    reg_string(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
               L"DisplayVersion", version, 64);
    reg_string(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
               L"CurrentBuild", build, 32);

    /* ProductName still reports "Windows 10" on Windows 11. */
    if (_wtoi(build) >= 22000 && wcsstr(product, L"Windows 10") != NULL) {
        wchar_t fixed[128];

        swprintf(fixed, 128, L"Windows 11%s", product + wcslen(L"Windows 10"));
        wcscpy_s(product, 128, fixed);
    }

    GetNativeSystemInfo(&si);
    wcscpy_s(arch, 16, si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? L"x64" :
                      si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? L"ARM64" :
                      L"x86");

    {
        char prod[256];
        char ver[128];
        char bld[64];
        char arc[32];

        to_utf8(product, prod, sizeof(prod));
        to_utf8(version, ver, sizeof(ver));
        to_utf8(build, bld, sizeof(bld));
        to_utf8(arch, arc, sizeof(arc));

        if (ver[0] != 0) {
            snprintf(value, sizeof(value), "%s %s (%s) %s", prod, ver, bld, arc);
        } else {
            snprintf(value, sizeof(value), "%s (%s) %s", prod, bld, arc);
        }
    }

    add_info(F_OS, "OS", value);
}

static void collect_cpu(void)
{
    wchar_t name[256] = L"unknown CPU";
    SYSTEM_INFO si;
    char utf8[512];
    char value[512];

    reg_string(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
               L"ProcessorNameString", name, 256);
    trim(name);
    GetNativeSystemInfo(&si);

    to_utf8(name, utf8, sizeof(utf8));
    snprintf(value, sizeof(value), "%s " C_DIM "· %lu threads" C_RESET,
             utf8, (unsigned long)si.dwNumberOfProcessors);
    add_info(F_CPU, "CPU", value);
}

static void collect_gpu(void)
{
    DISPLAY_DEVICEW device = {0};
    DWORD i = 0;
    char utf8[256];

    device.cb = sizeof(device);
    while (EnumDisplayDevicesW(NULL, i, &device, 0)) {
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0 &&
            (device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) == 0) {
            to_utf8(device.DeviceString, utf8, sizeof(utf8));
            add_info(F_GPU, "GPU", utf8);
            return;
        }
        i++;
    }
}

static void collect_ram(void)
{
    MEMORYSTATUSEX status = {0};
    char value[128];

    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        snprintf(value, sizeof(value), "%.1f GiB " C_DIM "· %.1f GiB used" C_RESET,
                 status.ullTotalPhys / (1024.0 * 1024.0 * 1024.0),
                 (status.ullTotalPhys - status.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0));
        add_info(F_RAM, "RAM", value);
    }
}

static void collect_disk(void)
{
    ULARGE_INTEGER free_bytes;
    ULARGE_INTEGER total_bytes;
    char value[128];

    if (GetDiskFreeSpaceExW(L"C:\\", &free_bytes, &total_bytes, NULL)) {
        snprintf(value, sizeof(value), "C: %.0f GiB free / %.0f GiB",
                 free_bytes.QuadPart / (1024.0 * 1024.0 * 1024.0),
                 total_bytes.QuadPart / (1024.0 * 1024.0 * 1024.0));
        add_info(F_DISK, "Disk", value);
    }
}

static int edid_name(const BYTE *edid, DWORD size, wchar_t *out, int cap)
{
    int d, j;

    if (size < 128) {
        return 0;
    }
    for (d = 0; d < 4; d++) {
        const BYTE *desc = edid + 54 + d * 18;

        if (desc[0] == 0 && desc[1] == 0 && desc[2] == 0 && desc[3] == 0xFC) {
            for (j = 0; j < 13 && j < cap - 1; j++) {
                const BYTE c = desc[5 + j];

                if (c == 0x0A || c == 0x00) {
                    break;
                }
                out[j] = (wchar_t)c;
            }
            while (j > 0 && out[j - 1] == L' ') {
                j--;
            }
            out[j] = 0;
            return 1;
        }
    }
    return 0;
}

/* Reads the EDID of the primary monitor from the registry and extracts its
 * model name (0xFC descriptor). */
static int monitor_name(wchar_t *out, int cap)
{
    DISPLAY_DEVICEW adapter = {0};
    DISPLAY_DEVICEW monitor = {0};
    wchar_t key[512];
    wchar_t *p;
    BYTE edid[256];
    DWORD size = sizeof(edid);

    adapter.cb = sizeof(adapter);
    if (!EnumDisplayDevicesW(NULL, 0, &adapter, 0)) {
        return 0;
    }
    monitor.cb = sizeof(monitor);
    if (!EnumDisplayDevicesW(adapter.DeviceName, 0, &monitor,
                             EDD_GET_DEVICE_INTERFACE_NAME)) {
        return 0;
    }
    if (wcsncmp(monitor.DeviceID, L"\\\\?\\", 4) != 0) {
        return 0;
    }

    if (swprintf(key, 512, L"SYSTEM\\CurrentControlSet\\Enum\\%s",
                 monitor.DeviceID + 4) < 0) {
        return 0;
    }
    p = wcschr(key, L'{');
    if (p != NULL) {
        *p = 0;
    }
    for (p = key; *p != 0; p++) {
        if (*p == L'#') {
            *p = L'\\';
        }
    }
    wcscat(key, L"\\Device Parameters");

    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"EDID",
                     RRF_RT_REG_BINARY, NULL, edid, &size) != ERROR_SUCCESS) {
        return 0;
    }
    return edid_name(edid, size, out, cap);
}

static void collect_display(void)
{
    DEVMODEW mode = {0};
    wchar_t name[64];
    char name_utf8[64];
    char value[128];

    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode)) {
        snprintf(value, sizeof(value), "%lux%lu @ %lu Hz",
                 mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency);
        if (monitor_name(name, 64)) {
            const size_t len = strlen(value);

            to_utf8(name, name_utf8, sizeof(name_utf8));
            if (name_utf8[0] != 0) {
                snprintf(value + len, sizeof(value) - len,
                         " " C_DIM "· %s" C_RESET, name_utf8);
            }
        }
        add_info(F_DISPLAY, "Display", value);
    }
}

static void collect_uptime(void)
{
    unsigned long long seconds = GetTickCount64() / 1000;
    const unsigned long long days = seconds / 86400;
    const unsigned long long hours = (seconds % 86400) / 3600;
    const unsigned long long minutes = (seconds % 3600) / 60;
    char value[64];

    if (days > 0) {
        snprintf(value, sizeof(value), "%llud %lluh %llum", days, hours, minutes);
    } else {
        snprintf(value, sizeof(value), "%lluh %llum", hours, minutes);
    }
    add_info(F_UPTIME, "Uptime", value);
}

static void collect_battery(void)
{
    SYSTEM_POWER_STATUS status = {0};

    if (GetSystemPowerStatus(&status) && status.BatteryLifePercent != 255) {
        char value[64];

        snprintf(value, sizeof(value), "%u%%%s",
                 (unsigned)status.BatteryLifePercent,
                 status.ACLineStatus == 1 ? " " C_DIM "· AC" C_RESET : "");
        add_info(F_BATTERY, "Battery", value);
    }
}

static void collect_ip(void)
{
    ULONG size = 0;
    static char buffer[32 * 1024];
    IP_ADAPTER_ADDRESSES *adapters;

    if (GetAdaptersAddresses(AF_UNSPEC,
                             GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                             GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, NULL, &size) != ERROR_BUFFER_OVERFLOW ||
        size > sizeof(buffer)) {
        return;
    }

    adapters = (IP_ADAPTER_ADDRESSES *)buffer;
    if (GetAdaptersAddresses(AF_UNSPEC,
                             GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                             GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, adapters, &size) != NO_ERROR) {
        return;
    }

    for (; adapters != NULL; adapters = adapters->Next) {
        PIP_ADAPTER_UNICAST_ADDRESS unicast;

        if (adapters->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
            adapters->OperStatus != IfOperStatusUp) {
            continue;
        }

        for (unicast = adapters->FirstUnicastAddress;
             unicast != NULL; unicast = unicast->Next) {
            const SOCKADDR *addr = unicast->Address.lpSockaddr;

            if (addr != NULL && addr->sa_family == AF_INET) {
                const unsigned char *b = (const unsigned char *)&((const SOCKADDR_IN *)addr)->sin_addr;
                char value[32];

                if (b[0] == 169 && b[1] == 254) {
                    continue; /* APIPA: interface without a real address */
                }

                snprintf(value, sizeof(value), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                add_info(F_IP, "IP", value);
                return;
            }
        }
    }
}

int main(void)
{
    int lines;
    int i;

    setup_console();
    load_config();
    init_art();

    collect_identity();
    collect_os();
    collect_cpu();
    collect_gpu();
    collect_ram();
    collect_disk();
    collect_display();
    collect_uptime();
    collect_battery();
    collect_ip();

    lines = g_info_count;
    if (g_show_art && ART_LINES > lines) {
        lines = ART_LINES;
    }

    putchar('\n'); /* keep the art clear of the command prompt line */

    for (i = 0; i < lines; i++) {
        const char *art = i < ART_LINES ? g_art[i] : "";
        const char *info = i < g_info_count ? g_info[i] : "";
        int j;

        if (g_show_art) {
            const int pad = g_art_w - visible_width(art);

            fputs(art, stdout);
            for (j = 0; j < pad + 3; j++) {
                putchar(' ');
            }
        }
        printf("%s\n", info);
    }

    putchar('\n');
    return 0;
}
