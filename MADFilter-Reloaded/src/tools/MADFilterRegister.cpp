// MADFilterRegister.cpp — Registration utility for MADFilter Reloaded
//
// Standalone tool for registering and unregistering the DirectShow filter.
// Requires MADFilterReloaded.ax beside this executable for registration and
// unregistration via system regsvr32; /status is read-only.
//
// Usage:
//   MADFilterRegister.exe /register     Register the filter (normal merit)
//   MADFilterRegister.exe /unregister   Unregister the filter
//   MADFilterRegister.exe /fallout3     Register with elevated merit for Fallout 3
//   MADFilterRegister.exe /launch <exe> [args...]
//                                        Register, run the game, unregister
//   MADFilterRegister.exe /status       Show current registration status
//   MADFilterRegister.exe /help         Show help
//
// Note: The /fallout3 mode uses MERIT_PREFERRED+1 to ensure Fallout 3
// selects this decoder without overriding the system default MP3 decoder.
// This is MUCH lower than the original filter's MERIT_PREFERRED+0x2E90000.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <strsafe.h>

// DirectShow merit values (from strmif.h / DirectShow SDK)
// Defined here so the utility can compile without the full DirectShow SDK.
#ifndef MERIT_NORMAL
#define MERIT_NORMAL        0x00600000
#endif
#ifndef MERIT_PREFERRED
#define MERIT_PREFERRED     0x00800000
#endif

#ifdef _MSC_VER
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#endif

// ── Filter identity ───────────────────────────────────────────────────
// Must match CLSIDs.h in src/filter/

static const WCHAR* FILTER_DLL = L"MADFilterReloaded.ax";

// ── Registry paths ────────────────────────────────────────────────────

static const WCHAR* CLSID_KEY_FMT =
    L"CLSID\\{4FAC742E-1B8B-4DE8-AD7B-D0158F7C2448}";
static const WCHAR* CLSID_INPROC_KEY_FMT =
    L"CLSID\\{4FAC742E-1B8B-4DE8-AD7B-D0158F7C2448}\\InprocServer32";
static const WCHAR* DSHOW_INSTANCE_KEY_FMT =
    L"CLSID\\{083863F1-70DE-11d0-BD40-00A0C911CE86}\\Instance\\"
    L"{4FAC742E-1B8B-4DE8-AD7B-D0158F7C2448}";

// ── Helpers ───────────────────────────────────────────────────────────

static void print_usage() {
    fprintf(stdout,
        "MADFilter Reloaded - Registration Utility v2.1.1\n"
        "\n"
        "Usage:\n"
        "  MADFilterRegister.exe /register      Register filter (MERIT_NORMAL)\n"
        "  MADFilterRegister.exe /unregister    Unregister filter\n"
        "  MADFilterRegister.exe /fallout3      Register with elevated merit for Fallout 3\n"
        "  MADFilterRegister.exe /launch <exe> [args...]\n"
        "                                       Register, run, then unregister\n"
        "  MADFilterRegister.exe /status        Show registration status\n"
        "  MADFilterRegister.exe /help          Show this help\n"
        "\n"
        "Modes:\n"
        "  /register   - Normal registration.  The filter will be available\n"
        "                to DirectShow applications but will NOT override\n"
        "                the system default MP3 decoder.\n"
        "\n"
        "  /fallout3   - Compatibility mode for Fallout 3.  Uses elevated\n"
        "                merit (MERIT_PREFERRED+1) to ensure Fallout 3\n"
        "                selects this decoder for its radio streams.\n"
        "                WARNING: This may affect other 32-bit applications\n"
        "                that use DirectShow for MP3 playback.\n"
        "\n"
        "  /launch     - Registers with elevated merit, starts the specified\n"
        "                executable with optional arguments, waits for it to\n"
        "                exit, then unregisters.  Requires Administrator.\n"
        "                Use this to scope compatibility mode to one session.\n"
        "\n"
        "  /unregister - Removes all registration entries.  Run this before\n"
        "                deleting the .ax file.\n"
        "\n"
        "  /status     - Checks whether the filter is currently registered\n"
        "                and shows its file path and merit level.\n"
        "\n"
        "Fallout 3 notes:\n"
        "  The filter target is 32-bit x86.  On 64-bit Windows, the 32-bit\n"
        "  registration hive is used automatically by 32-bit regsvr32.\n"
        "  Make sure to use the 32-bit version of this utility or regsvr32.\n"
    );
}

// Convert wide text safely using the active Windows code page so non-ASCII
// paths never abort fprintf formatting in the default "C" locale.
static void print_wide_line(FILE* stream, const char* prefix,
                            const WCHAR* value, const char* suffix = "\n") {
    if (!stream) return;
    if (prefix) fputs(prefix, stream);
    if (value && *value) {
        const int needed = WideCharToMultiByte(
            CP_ACP, 0, value, -1, nullptr, 0, "?", nullptr);
        if (needed > 1) {
            std::vector<char> narrow(static_cast<size_t>(needed), '\0');
            if (WideCharToMultiByte(
                    CP_ACP, 0, value, -1,
                    narrow.data(), needed, "?", nullptr) > 0) {
                fputs(narrow.data(), stream);
            }
        }
    }
    if (suffix) fputs(suffix, stream);
}

static const char* merit_description(DWORD merit) {
    if (merit == MERIT_NORMAL) {
        return "MERIT_NORMAL";
    }
    if (merit == (MERIT_PREFERRED + 1)) {
        return "MERIT_PREFERRED+1 (Fallout 3)";
    }
    return "Custom";
}

static bool is_admin() {
    SID_IDENTIFIER_AUTHORITY nt_authority = SECURITY_NT_AUTHORITY;
    PSID administrators_group = nullptr;
    if (!AllocateAndInitializeSid(
            &nt_authority, 2,
            SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS,
            0, 0, 0, 0, 0, 0,
            &administrators_group)) {
        return false;
    }

    BOOL is_member = FALSE;
    const BOOL checked =
        CheckTokenMembership(nullptr, administrators_group, &is_member);
    FreeSid(administrators_group);
    return checked != FALSE && is_member != FALSE;
}

static bool is_running_under_wow64() {
    using IsWow64ProcessFn = BOOL (WINAPI*)(HANDLE, PBOOL);
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!kernel32) return false;

    auto fn = reinterpret_cast<IsWow64ProcessFn>(
        GetProcAddress(kernel32, "IsWow64Process"));
    if (!fn) return false;

    BOOL wow64 = FALSE;
    return fn(GetCurrentProcess(), &wow64) != FALSE && wow64 != FALSE;
}

static bool get_filter_dll_path(WCHAR dll_path[MAX_PATH]) {
    DWORD length = GetModuleFileNameW(nullptr, dll_path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        fprintf(stderr, "ERROR: Cannot determine utility path (error %lu)\n",
                GetLastError());
        return false;
    }

    WCHAR* last_slash = wcsrchr(dll_path, L'\\');
    if (!last_slash) {
        fprintf(stderr, "ERROR: Utility path has no directory component.\n");
        return false;
    }

    *(last_slash + 1) = L'\0';
    if (FAILED(StringCchCatW(dll_path, MAX_PATH, FILTER_DLL))) {
        fprintf(stderr, "ERROR: Filter DLL path exceeds MAX_PATH.\n");
        return false;
    }

    return true;
}

static const WCHAR* find_last_path_separator(const WCHAR* path) {
    if (!path) return nullptr;
    const WCHAR* backslash = wcsrchr(path, L'\\');
    const WCHAR* slash = wcsrchr(path, L'/');
    if (backslash && slash) {
        return (backslash > slash) ? backslash : slash;
    }
    return backslash ? backslash : slash;
}

static bool resolve_working_directory(const WCHAR* exe_path,
                                      WCHAR* out_dir, size_t out_chars) {
    if (!exe_path || !out_dir || out_chars == 0) {
        return false;
    }
    out_dir[0] = L'\0';

    const WCHAR* last_sep = find_last_path_separator(exe_path);
    if (!last_sep) {
        return true;
    }

    const size_t dir_len = static_cast<size_t>((last_sep - exe_path) + 1);
    if (dir_len >= out_chars) {
        return false;
    }
    std::memcpy(out_dir, exe_path, dir_len * sizeof(WCHAR));
    out_dir[dir_len] = L'\0';
    return true;
}

static bool query_reg_string(HKEY hkey, const WCHAR* value_name,
                             WCHAR* out, size_t out_chars) {
    if (!hkey || !out || out_chars < 2) {
        return false;
    }

    DWORD type = 0;
    DWORD bytes = static_cast<DWORD>((out_chars - 1) * sizeof(WCHAR));
    const LONG result = RegQueryValueExW(
        hkey, value_name, nullptr, &type,
        reinterpret_cast<LPBYTE>(out), &bytes);
    if (result != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ)) {
        out[0] = L'\0';
        return false;
    }

    const size_t chars = bytes / sizeof(WCHAR);
    out[(chars < out_chars) ? chars : (out_chars - 1)] = L'\0';
    return true;
}

static bool parse_filter_merit(const uint8_t* data, size_t length,
                               DWORD* merit) {
    if (!data || !merit || length < 8) {
        return false;
    }

    const uint32_t version =
        static_cast<uint32_t>(data[0]) |
        (static_cast<uint32_t>(data[1]) << 8) |
        (static_cast<uint32_t>(data[2]) << 16) |
        (static_cast<uint32_t>(data[3]) << 24);
    if (version != 2) {
        return false;
    }

    *merit =
        static_cast<DWORD>(data[4]) |
        (static_cast<DWORD>(data[5]) << 8) |
        (static_cast<DWORD>(data[6]) << 16) |
        (static_cast<DWORD>(data[7]) << 24);
    return true;
}

static LONG open_key_for_view(HKEY root, const WCHAR* subkey,
                              REGSAM wow64_flag, HKEY* out_key) {
    LONG result = RegOpenKeyExW(
        root, subkey, 0, KEY_READ | wow64_flag, out_key);
    if (result == ERROR_INVALID_PARAMETER && wow64_flag == KEY_WOW64_32KEY) {
        result = RegOpenKeyExW(root, subkey, 0, KEY_READ, out_key);
    }
    return result;
}

static LONG run_regsvr32(const WCHAR* options,
                         const WCHAR* dll_path,
                         DWORD* exit_code) {
    WCHAR regsvr32_path[MAX_PATH];
    const UINT system_length =
        GetSystemDirectoryW(regsvr32_path, _countof(regsvr32_path));
    if (system_length == 0 || system_length >= _countof(regsvr32_path) ||
        FAILED(StringCchCatW(
            regsvr32_path, _countof(regsvr32_path), L"\\regsvr32.exe"))) {
        fprintf(stderr, "ERROR: Cannot resolve system regsvr32 path.\n");
        return -1;
    }

    WCHAR cmd[1024];
    if (FAILED(StringCchPrintfW(
            cmd,
            _countof(cmd),
            L"\"%ls\" %ls \"%ls\"",
            regsvr32_path,
            options,
            dll_path))) {
        fprintf(stderr, "ERROR: Registration command exceeds buffer size.\n");
        return -1;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessW(regsvr32_path, cmd, nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        fprintf(stderr, "ERROR: Failed to launch system regsvr32 (error %lu)\n",
                GetLastError());
        return -1;
    }

    const DWORD wait_result = WaitForSingleObject(pi.hProcess, 30000);
    if (wait_result != WAIT_OBJECT_0) {
        if (wait_result == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, ERROR_TIMEOUT);
            WaitForSingleObject(pi.hProcess, 5000);
            fprintf(stderr, "ERROR: regsvr32 timed out.\n");
        } else {
            fprintf(stderr, "ERROR: Failed while waiting for regsvr32 (error %lu)\n",
                    GetLastError());
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return -1;
    }

    if (!GetExitCodeProcess(pi.hProcess, exit_code)) {
        fprintf(stderr, "ERROR: Cannot read regsvr32 exit code (error %lu)\n",
                GetLastError());
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return -1;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return 0;
}

static LONG register_filter(DWORD merit) {
    WCHAR dll_path[MAX_PATH];

    // Find the .ax file next to this executable
    if (!get_filter_dll_path(dll_path)) return -1;

    // Check if DLL exists
    if (GetFileAttributesW(dll_path) == INVALID_FILE_ATTRIBUTES) {
        print_wide_line(stderr, "ERROR: Filter DLL not found: ", dll_path);
        print_wide_line(stderr, "Make sure ", FILTER_DLL,
                        " is in the same directory as this utility.\n");
        return -1;
    }

    print_wide_line(stdout, "Registering: ", dll_path);
    fprintf(stdout, "Merit: 0x%08lX (%s)\n", merit, merit_description(merit));

    // Fallout 3 mode calls DllInstall with an explicit command line so the
    // DLL can register its DirectShow metadata with the requested merit.
    const WCHAR* options =
        merit == (MERIT_PREFERRED + 1)
            ? L"/s /n /i:fallout3"
            : L"/s";
    DWORD exit_code = 0;
    if (run_regsvr32(options, dll_path, &exit_code) != 0) {
        return -1;
    }

    if (exit_code != 0) {
        fprintf(stderr, "ERROR: regsvr32 returned exit code %lu\n", exit_code);
        fprintf(stderr, "Try running as Administrator.\n");
        return -1;
    }

    fprintf(stdout, "Registration successful.\n");
    return 0;
}

static LONG unregister_filter() {
    WCHAR dll_path[MAX_PATH];

    if (!get_filter_dll_path(dll_path)) return -1;

    print_wide_line(stdout, "Unregistering: ", dll_path);

    DWORD exit_code = 0;
    if (run_regsvr32(L"/s /u", dll_path, &exit_code) != 0) {
        return -1;
    }

    if (exit_code != 0) {
        if (GetFileAttributesW(dll_path) == INVALID_FILE_ATTRIBUTES) {
            print_wide_line(stderr, "ERROR: Filter DLL not found: ", dll_path);
            print_wide_line(stderr, "Keep ", FILTER_DLL,
                            " beside this utility to unregister.\n");
        } else {
            fprintf(stderr, "WARNING: regsvr32 returned exit code %lu\n", exit_code);
            fprintf(stderr,
                    "The filter may already be unregistered, or Administrator "
                    "rights may be required.\n");
        }
        return -1;
    }

    fprintf(stdout, "Unregistration complete.\n");
    return 0;
}

static volatile LONG g_launch_registered = 0;

static BOOL WINAPI launch_ctrl_handler(DWORD ctrl_type) {
    switch (ctrl_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        if (InterlockedExchange(&g_launch_registered, 0) == 1) {
            fprintf(stderr,
                    "\nSession interrupted; removing MADFilter registration...\n");
            unregister_filter();
        }
        return FALSE;
    default:
        return FALSE;
    }
}

static LONG launch_game(const WCHAR* exe_path, const WCHAR* arguments) {
    if (!exe_path || !*exe_path) {
        fprintf(stderr, "ERROR: No executable specified for /launch.\n");
        return -1;
    }

    // Resolve bare filenames that exist in the current directory so
    // CreateProcessW does not prefer MADFilterRegister.exe's own directory.
    WCHAR resolved_exe[MAX_PATH] = {};
    const WCHAR* launch_exe = exe_path;
    const bool has_separator = find_last_path_separator(exe_path) != nullptr;
    if (!has_separator && wcschr(exe_path, L':') == nullptr) {
        const DWORD full_len = GetFullPathNameW(
            exe_path, _countof(resolved_exe), resolved_exe, nullptr);
        if (full_len > 0 && full_len < _countof(resolved_exe)) {
            const DWORD attrs = GetFileAttributesW(resolved_exe);
            if (attrs != INVALID_FILE_ATTRIBUTES &&
                (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                launch_exe = resolved_exe;
            }
        }
    } else {
        const DWORD attrs = GetFileAttributesW(exe_path);
        if (attrs == INVALID_FILE_ATTRIBUTES ||
            (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            print_wide_line(stderr, "ERROR: Executable not found: ", exe_path);
            return -1;
        }
    }

    WCHAR working_directory[MAX_PATH];
    if (!resolve_working_directory(
            launch_exe, working_directory, _countof(working_directory))) {
        fprintf(stderr, "ERROR: Executable path exceeds MAX_PATH.\n");
        return -1;
    }

    const size_t cmd_capacity = 32768;
    std::vector<WCHAR> mutable_command(cmd_capacity, L'\0');
    HRESULT cmd_hr = S_OK;
    if (arguments && *arguments) {
        cmd_hr = StringCchPrintfW(
            mutable_command.data(), cmd_capacity,
            L"\"%ls\" %ls", launch_exe, arguments);
    } else {
        cmd_hr = StringCchPrintfW(
            mutable_command.data(), cmd_capacity,
            L"\"%ls\"", launch_exe);
    }
    if (FAILED(cmd_hr)) {
        fprintf(stderr, "ERROR: Launch command line is too long.\n");
        return -1;
    }

    fprintf(stdout,
        "==============================================================\n"
        "  SCOPED FALLOUT 3 MODE\n"
        "\n"
        "  Registering preferred merit system-wide for this session.\n"
        "  The filter will be unregistered when the process exits.\n"
        "==============================================================\n"
        "\n");

    if (register_filter(MERIT_PREFERRED + 1) != 0) {
        fprintf(stderr, "ERROR: Registration failed; not launching.\n");
        return -1;
    }

    InterlockedExchange(&g_launch_registered, 1);
    SetConsoleCtrlHandler(launch_ctrl_handler, TRUE);

    auto cleanup_registration = []() -> LONG {
        SetConsoleCtrlHandler(launch_ctrl_handler, FALSE);
        if (InterlockedExchange(&g_launch_registered, 0) == 1) {
            return unregister_filter();
        }
        return 0;
    };

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    const WCHAR* current_directory =
        working_directory[0] ? working_directory : nullptr;

    if (!CreateProcessW(
            nullptr, mutable_command.data(), nullptr, nullptr, FALSE, 0,
            nullptr, current_directory, &si, &pi)) {
        const DWORD launch_error = GetLastError();
        print_wide_line(stderr, "ERROR: Failed to launch ", launch_exe, "");
        fprintf(stderr, " (error %lu)\n", launch_error);
        cleanup_registration();
        return -1;
    }

    print_wide_line(stdout, "Launched: ", launch_exe);
    const DWORD wait_result = WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exit_code = 1;
    if (wait_result != WAIT_OBJECT_0) {
        fprintf(stderr, "ERROR: Failed while waiting for process (error %lu)\n",
                GetLastError());
    } else if (!GetExitCodeProcess(pi.hProcess, &exit_code)) {
        fprintf(stderr, "WARNING: Cannot read process exit code (error %lu)\n",
                GetLastError());
        exit_code = 1;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (cleanup_registration() != 0) {
        fprintf(stderr,
                "WARNING: The process exited but unregistration failed.\n"
                "Run MADFilterRegister.exe /unregister manually.\n");
        return exit_code != 0 ? static_cast<LONG>(exit_code) : 1;
    }

    return static_cast<LONG>(exit_code);
}

static bool append_quoted_argument(
    WCHAR* destination, size_t capacity, const WCHAR* argument) {
    if (FAILED(StringCchCatW(destination, capacity, L"\""))) {
        return false;
    }

    size_t backslashes = 0;
    for (const WCHAR* p = argument; *p; ++p) {
        if (*p == L'\\') {
            ++backslashes;
            continue;
        }
        if (*p == L'"') {
            for (size_t i = 0; i <= backslashes * 2; ++i) {
                if (FAILED(StringCchCatW(destination, capacity, L"\\"))) {
                    return false;
                }
            }
            if (FAILED(StringCchCatW(destination, capacity, L"\""))) {
                return false;
            }
        } else {
            for (size_t i = 0; i < backslashes; ++i) {
                if (FAILED(StringCchCatW(destination, capacity, L"\\"))) {
                    return false;
                }
            }
            WCHAR character[2] = { *p, L'\0' };
            if (FAILED(StringCchCatW(destination, capacity, character))) {
                return false;
            }
        }
        backslashes = 0;
    }

    for (size_t i = 0; i < backslashes * 2; ++i) {
        if (FAILED(StringCchCatW(destination, capacity, L"\\"))) {
            return false;
        }
    }
    return SUCCEEDED(StringCchCatW(destination, capacity, L"\""));
}

static LONG check_status() {
    REGSAM view_flag = KEY_WOW64_32KEY;
    HKEY clsid_key = nullptr;
    HKEY instance_key = nullptr;

    LONG clsid_res = open_key_for_view(
        HKEY_CLASSES_ROOT, CLSID_KEY_FMT, view_flag, &clsid_key);
    LONG inst_res = open_key_for_view(
        HKEY_CLASSES_ROOT, DSHOW_INSTANCE_KEY_FMT, view_flag, &instance_key);

    bool found_64bit_only = false;
    if (clsid_res != ERROR_SUCCESS && inst_res != ERROR_SUCCESS &&
        is_running_under_wow64()) {
        view_flag = KEY_WOW64_64KEY;
        clsid_res = open_key_for_view(
            HKEY_CLASSES_ROOT, CLSID_KEY_FMT, view_flag, &clsid_key);
        inst_res = open_key_for_view(
            HKEY_CLASSES_ROOT, DSHOW_INSTANCE_KEY_FMT, view_flag, &instance_key);
        if (clsid_res == ERROR_SUCCESS || inst_res == ERROR_SUCCESS) {
            found_64bit_only = true;
        }
    }

    if (clsid_res != ERROR_SUCCESS && inst_res != ERROR_SUCCESS) {
        fprintf(stdout, "Status: NOT REGISTERED\n");
        fprintf(stdout, "The filter is not currently registered on this system.\n");
        return 0;
    }

    if (found_64bit_only) {
        fprintf(stdout,
                "Status: REGISTERED (64-bit hive only; 32-bit apps will not use it)\n");
    } else if (clsid_res != ERROR_SUCCESS) {
        fprintf(stdout, "Status: REGISTERED (DirectShow FilterData only)\n");
    } else {
        fprintf(stdout, "Status: REGISTERED\n");
    }

    WCHAR name[256] = {};
    if (clsid_key && query_reg_string(clsid_key, nullptr, name, _countof(name))) {
        print_wide_line(stdout, "  Name: ", name);
    } else if (instance_key &&
               query_reg_string(instance_key, L"FriendlyName", name, _countof(name))) {
        print_wide_line(stdout, "  Name: ", name);
    }

    fprintf(stdout, "  CLSID: {4FAC742E-1B8B-4DE8-AD7B-D0158F7C2448}\n");

    HKEY inproc_key = nullptr;
    if (open_key_for_view(
            HKEY_CLASSES_ROOT, CLSID_INPROC_KEY_FMT, view_flag, &inproc_key) ==
        ERROR_SUCCESS) {
        WCHAR file_path[MAX_PATH] = {};
        if (query_reg_string(inproc_key, nullptr, file_path, _countof(file_path))) {
            print_wide_line(stdout, "  File: ", file_path);
        }
        RegCloseKey(inproc_key);
    }

    if (instance_key) {
        uint8_t filter_data[512] = {};
        DWORD type = 0;
        DWORD size = sizeof(filter_data);
        const LONG data_res = RegQueryValueExW(
            instance_key, L"FilterData", nullptr, &type, filter_data, &size);
        DWORD merit = 0;
        if ((data_res == ERROR_SUCCESS || data_res == ERROR_MORE_DATA) &&
            type == REG_BINARY &&
            parse_filter_merit(filter_data, size, &merit)) {
            fprintf(stdout, "  Merit: 0x%08lX (%s)\n",
                    merit, merit_description(merit));
        }
    }

    if (clsid_key) RegCloseKey(clsid_key);
    if (instance_key) RegCloseKey(instance_key);

    fprintf(stdout, "\nTo unregister: MADFilterRegister.exe /unregister\n");
    return 0;
}

#else
// Non-Windows stub
static void print_usage() {
    fprintf(stderr, "This utility is Windows-only.\n");
}
#endif

// ── Main ──────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
#ifndef _WIN32
    fprintf(stderr, "MADFilterRegister is a Windows-only utility.\n");
    return 1;
#else
    if (argc < 2) {
        print_usage();
        return 1;
    }

    const char* cmd = argv[1];

    if (_stricmp(cmd, "/help") == 0 ||
        _stricmp(cmd, "-h") == 0 ||
        _stricmp(cmd, "--help") == 0) {
        print_usage();
        return 0;
    }

    if (_stricmp(cmd, "/status") == 0) {
        return check_status();
    }

    // Registration commands may need admin
    if (!is_admin()) {
        fprintf(stderr, "WARNING: Not running as Administrator.\n");
        fprintf(stderr, "Registration may fail.  Run from an elevated command prompt.\n\n");
    }

    if (_stricmp(cmd, "/register") == 0) {
        return register_filter(MERIT_NORMAL);
    }

    if (_stricmp(cmd, "/fallout3") == 0) {
        fprintf(stdout,
            "==============================================================\n"
            "  FALLOUT 3 COMPATIBILITY MODE\n"
            "\n"
            "  This will register the filter with elevated merit.\n"
            "  WARNING: Other 32-bit DirectShow applications may use\n"
            "  this decoder instead of their default MP3 decoder.\n"
            "\n"
            "  Unregister with: MADFilterRegister.exe /unregister\n"
            "==============================================================\n"
            "\n"
        );
        return register_filter(MERIT_PREFERRED + 1);
    }

    if (_stricmp(cmd, "/unregister") == 0) {
        return unregister_filter();
    }

    if (_stricmp(cmd, "/launch") == 0) {
        if (!is_admin()) {
            fprintf(stderr,
                    "ERROR: /launch requires Administrator privileges.\n");
            return 1;
        }

        int wargc = 0;
        LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
        if (!wargv || wargc < 3) {
            fprintf(stderr,
                    "Usage: MADFilterRegister.exe /launch <exe> [args...]\n");
            if (wargv) LocalFree(wargv);
            return 1;
        }

        const size_t args_capacity = 32768;
        std::vector<WCHAR> arguments(args_capacity, L'\0');
        bool arguments_ok = true;
        for (int i = 3; i < wargc; ++i) {
            if (i > 3) {
                arguments_ok = arguments_ok &&
                    SUCCEEDED(StringCchCatW(
                        arguments.data(), args_capacity, L" "));
            }
            arguments_ok = arguments_ok &&
                append_quoted_argument(
                    arguments.data(), args_capacity, wargv[i]);
            if (!arguments_ok) break;
        }

        LONG result = -1;
        if (arguments_ok) {
            result = launch_game(wargv[2], arguments.data());
        } else {
            fprintf(stderr, "ERROR: Launch arguments are too long.\n");
        }
        LocalFree(wargv);
        return result;
    }

    fprintf(stderr, "Unknown command: %s\n", cmd);
    print_usage();
    return 1;
#endif
}
