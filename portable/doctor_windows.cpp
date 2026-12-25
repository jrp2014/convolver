// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: Convolver Doctor's view of Windows (doctor_windows.hpp). It only
// reads: registry keys are opened for querying, never for writing.
#include "doctor_windows.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <array>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>
#include <windows.h>

namespace convolver::doctor {
namespace fs = std::filesystem;

std::wstring wide(std::string_view text) {
    if (text.empty())
        return {};
    const int size = static_cast<int>(text.size());
    const int units = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    if (units <= 0)
        return {};
    std::wstring out(static_cast<std::size_t>(units), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), units);
    return out;
}

std::string narrow(std::wstring_view text) {
    if (text.empty())
        return {};
    const int size = static_cast<int>(text.size());
    const int bytes =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0)
        return {};
    std::string out(static_cast<std::size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), bytes, nullptr, nullptr);
    return out;
}

namespace {

class WindowsRegistry final : public Registry {
  public:
    [[nodiscard]] std::optional<std::string> value(View view, std::string_view key,
                                                   std::string_view name) const override {
        // Each view explicitly, whichever build of the Doctor is running.
        const REGSAM access =
            KEY_QUERY_VALUE | (view == View::bits64 ? KEY_WOW64_64KEY : KEY_WOW64_32KEY);
        HKEY handle = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, wide(key).c_str(), 0, access, &handle) !=
            ERROR_SUCCESS)
            return std::nullopt;
        const auto value_name = wide(name);
        DWORD type = 0, size = 0;
        std::optional<std::string> result;
        if (RegQueryValueExW(handle, value_name.c_str(), nullptr, &type, nullptr, &size) ==
            ERROR_SUCCESS) {
            if (type == REG_DWORD && size == sizeof(DWORD)) {
                DWORD number = 0;
                if (RegQueryValueExW(handle, value_name.c_str(), nullptr, nullptr,
                                     reinterpret_cast<BYTE*>(&number), &size) == ERROR_SUCCESS)
                    result = std::to_string(number);
            } else if ((type == REG_SZ || type == REG_EXPAND_SZ) && size < 65536) {
                std::wstring text(size / sizeof(wchar_t) + 1, L'\0');
                DWORD bytes = static_cast<DWORD>(text.size() * sizeof(wchar_t));
                if (RegQueryValueExW(handle, value_name.c_str(), nullptr, nullptr,
                                     reinterpret_cast<BYTE*>(text.data()),
                                     &bytes) == ERROR_SUCCESS) {
                    text.resize(bytes / sizeof(wchar_t));
                    while (!text.empty() && text.back() == L'\0')
                        text.pop_back();
                    result = narrow(text);
                }
            }
        }
        RegCloseKey(handle);
        return result;
    }
};

std::wstring environment(const wchar_t* name) {
    std::wstring value(32768, L'\0');
    const DWORD size =
        GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    if (size == 0 || size >= value.size())
        return {};
    value.resize(size);
    return value;
}

std::wstring system_folder(UINT (*get)(LPWSTR, UINT)) {
    std::wstring folder(MAX_PATH, L'\0');
    const UINT size = get(folder.data(), static_cast<UINT>(folder.size()));
    if (size == 0 || size >= folder.size())
        return {};
    folder.resize(size);
    return folder;
}

UINT system_directory(LPWSTR buffer, UINT size) {
    return GetSystemDirectoryW(buffer, size);
}
UINT wow64_directory(LPWSTR buffer, UINT size) {
    return GetSystemWow64DirectoryW(buffer, size);
}
UINT windows_directory(LPWSTR buffer, UINT size) {
    return GetSystemWindowsDirectoryW(buffer, size);
}

// The machine Windows itself runs on, whichever build of the Doctor asks.
USHORT native_machine() {
    using IsWow64Process2Function = BOOL(WINAPI*)(HANDLE, USHORT*, USHORT*);
    if (const HMODULE kernel = GetModuleHandleW(L"kernel32.dll")) {
        const auto function = reinterpret_cast<IsWow64Process2Function>(
            reinterpret_cast<void*>(GetProcAddress(kernel, "IsWow64Process2")));
        USHORT process = 0, native = 0;
        if (function && function(GetCurrentProcess(), &process, &native))
            return native;
    }
    SYSTEM_INFO info{};
    GetNativeSystemInfo(&info);
    switch (info.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64:
        return IMAGE_FILE_MACHINE_AMD64;
    case 12: // PROCESSOR_ARCHITECTURE_ARM64
        return 0xAA64;
    default:
        return IMAGE_FILE_MACHINE_I386;
    }
}

constexpr const char* doctor_build() {
#if defined(_M_X64) || defined(__x86_64__)
    return "64-bit x86 (x64)";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "64-bit Arm";
#else
    return "32-bit x86";
#endif
}

// The short (8.3) form of a folder, which some programs write in its place.
std::wstring short_form(const std::wstring& path) {
    if (path.empty())
        return {};
    std::wstring out(32768, L'\0');
    const DWORD size = GetShortPathNameW(path.c_str(), out.data(), static_cast<DWORD>(out.size()));
    if (size == 0 || size >= out.size())
        return {};
    out.resize(size);
    return out;
}

} // namespace

std::unique_ptr<Registry> windows_registry() {
    return std::make_unique<WindowsRegistry>();
}

Computer this_computer(const Registry& registry) {
    Computer computer;
    const USHORT machine = native_machine();
    computer.windows_64 = machine != IMAGE_FILE_MACHINE_I386;
    computer.processor = machine == IMAGE_FILE_MACHINE_AMD64 ? "64-bit x86 (x64)"
                         : machine == 0xAA64                 ? "64-bit Arm"
                         : machine == IMAGE_FILE_MACHINE_I386
                             ? "32-bit x86"
                             : "machine type " + std::to_string(machine);
    computer.doctor = doctor_build();
    // Windows' own version numbers: RtlGetVersion is not subject to the
    // compatibility shims that make GetVersionEx report an older Windows.
    DWORD major = 0, minor = 0, build = 0;
    using RtlGetVersionFunction = LONG(WINAPI*)(OSVERSIONINFOW*);
    if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        const auto function = reinterpret_cast<RtlGetVersionFunction>(
            reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion")));
        OSVERSIONINFOW info{};
        info.dwOSVersionInfoSize = sizeof info;
        if (function && function(&info) == 0) {
            major = info.dwMajorVersion;
            minor = info.dwMinorVersion;
            build = info.dwBuildNumber;
        }
    }
    const auto view = computer.windows_64 ? View::bits64 : View::bits32;
    constexpr std::string_view key = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    auto product = registry.value(view, key, "ProductName").value_or("Windows");
    // Windows 11 keeps "Windows 10" in ProductName; build 22000 is Windows 11's first.
    if (build >= 22000 && product.starts_with("Windows 10"))
        product.replace(0, 10, "Windows 11");
    computer.windows = product;
    if (auto release = registry.value(view, key, "DisplayVersion"))
        computer.windows += ", version " + *release;
    if (build) {
        computer.windows += ", build " + std::to_string(build);
        if (auto update = registry.value(view, key, "UBR"))
            computer.windows += "." + *update;
        computer.windows += " (" + std::to_string(major) + "." + std::to_string(minor) + ")";
    }
    return computer;
}

Places this_account_places(const Computer& computer) {
    Places places;
    const auto path = [](const std::wstring& text) { return fs::path(text); };
    const bool doctor_64 = sizeof(void*) == 8;
    if (computer.windows_64) {
        auto common64 = environment(L"CommonProgramW6432");
        if (common64.empty() && doctor_64)
            common64 = environment(L"CommonProgramFiles");
        if (!common64.empty())
            places.common_vst3_64 = path(common64) / "VST3";
        if (const auto common32 = environment(L"CommonProgramFiles(x86)"); !common32.empty())
            places.common_vst3_32 = path(common32) / "VST3";
    } else if (const auto common = environment(L"CommonProgramFiles"); !common.empty())
        places.common_vst3_32 = path(common) / "VST3";
    const auto local = environment(L"LOCALAPPDATA");
    if (!local.empty()) {
        places.user_vst3 = path(local) / "Programs" / "Common" / "VST3";
        places.older_copies = path(local) / "Convolver" / "Older copies";
        places.log = path(local) / "Convolver" / "Convolver.log";
    }
    // The plug-in's own choice of log file (portable/host_log.cpp).
    if (const auto chosen = environment(L"CONVOLVER_LOG"); !chosen.empty())
        places.log = path(chosen);
    // Where each kind of program finds Windows' libraries. A 32-bit program
    // on 64-bit Windows sees SysWOW64 as System32, and System32 itself only
    // as Sysnative.
    if (computer.windows_64) {
        places.system_32 = path(system_folder(wow64_directory));
        places.system_64 = doctor_64 ? path(system_folder(system_directory))
                                     : path(system_folder(windows_directory)) / "Sysnative";
    } else
        places.system_32 = path(system_folder(system_directory));
    for (const auto& [name, shown] :
         {std::pair{L"LOCALAPPDATA", "%LOCALAPPDATA%"}, std::pair{L"APPDATA", "%APPDATA%"},
          std::pair{L"USERPROFILE", "%USERPROFILE%"}}) {
        const auto value = environment(name);
        if (value.empty())
            continue;
        places.private_prefixes.emplace_back(narrow(value), shown);
        if (const auto brief = short_form(value); !brief.empty() && brief != value)
            places.private_prefixes.emplace_back(narrow(brief), shown);
    }
    return places;
}

std::string local_now() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%04u-%02u-%02u %02u:%02u", now.wYear, now.wMonth,
                  now.wDay, now.wHour, now.wMinute);
    return text.data();
}

} // namespace convolver::doctor
