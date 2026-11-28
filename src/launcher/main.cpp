// SoundfontMidiPerformer — bundle a file unico.
// Estrae le risorse incorporate (%LOCALAPPDATA%\SoundfontMidiPerformer\App_x64 o App_x86) e avvia
// SoundfontMidiPerformer_Core.exe. Nessuna dipendenza da Qt o da altre DLL.

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#define IDR_PAYLOAD 1

namespace {

std::wstring envWide(const wchar_t* name) {
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) return {};
    std::vector<wchar_t> buffer(needed + 1, 0);
    GetEnvironmentVariableW(name, buffer.data(), needed);
    return std::wstring(buffer.data());
}

std::wstring utf8ToWide(const char* text, int length) {
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text, length, nullptr, 0);
    std::vector<wchar_t> buffer(static_cast<size_t>(needed) + 1, 0);
    MultiByteToWideChar(CP_UTF8, 0, text, length, buffer.data(), needed);
    return std::wstring(buffer.data());
}

std::wstring parentPath(const std::wstring& path) {
    const size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos);
}

bool ensureDirectory(const std::wstring& path) {
    if (path.empty()) return true;
    std::wstring current;
    size_t start = 0;
    if (path.size() >= 2 && path[1] == L':') {
        current = path.substr(0, 2);
        start = 2;
    }
    while (start < path.size()) {
        const size_t end = path.find(L'\\', start);
        const size_t stop = end == std::wstring::npos ? path.size() : end;
        if (stop > start) {
            const std::wstring part = path.substr(start, stop - start);
            current += (current.empty() || current.back() == L'\\') ? part : L"\\" + part;
            if (GetFileAttributesW(current.c_str()) == INVALID_FILE_ATTRIBUTES &&
                !CreateDirectoryW(current.c_str(), nullptr)) {
                return false;
            }
        }
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    return true;
}

bool writeFile(const std::wstring& path, const char* data, int size) {
    if (!ensureDirectory(parentPath(path))) return false;
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    int offset = 0;
    while (offset < size) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(size - offset > 1 << 20 ? 1 << 20 : size - offset);
        if (!WriteFile(handle, data + offset, chunk, &written, nullptr) || written == 0) {
            ok = false;
            break;
        }
        offset += static_cast<int>(written);
    }
    CloseHandle(handle);
    return ok;
}

std::string readMarker(const std::wstring& path) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return {};
    char buffer[64] = {};
    DWORD read = 0;
    ReadFile(handle, buffer, sizeof(buffer) - 1, &read, nullptr);
    CloseHandle(handle);
    return std::string(buffer, read);
}

std::string payloadHash(const char* data, size_t size) {
    unsigned long long hash = 1469598103934665603ULL;
    for (size_t i = 0; i < size; ++i) {
        hash ^= static_cast<unsigned char>(data[i]);
        hash *= 1099511628211ULL;
    }
    static const char* digits = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<size_t>(i)] = digits[hash & 0xf];
        hash >>= 4;
    }
    return out;
}

void pruneDirectory(const std::wstring& dir, const std::wstring& root,
                    const std::vector<std::wstring>& expected) {
    WIN32_FIND_DATAW findData{};
    const HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &findData);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = findData.cFileName;
        if (name == L"." || name == L"..") continue;
        const std::wstring full = dir + L"\\" + name;
        const std::wstring relative = full.substr(root.size() + 1);
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            pruneDirectory(full, root, expected);
            RemoveDirectoryW(full.c_str());
        } else if (relative != L"payload.ver" &&
                   std::find(expected.begin(), expected.end(), relative) == expected.end()) {
            DeleteFileW(full.c_str());
        }
    } while (FindNextFileW(find, &findData));
    FindClose(find);
}

bool extractPayload(const char* data, size_t size, const std::wstring& appDir,
                    const std::wstring& markerPath, const std::string& marker) {
    size_t offset = 0;
    std::vector<std::wstring> expected;
    const auto readInt = [&]() -> int {
        int value = 0;
        if (offset + 4 > size) return -1;
        std::memcpy(&value, data + offset, 4);
        offset += 4;
        return value;
    };
    while (offset < size) {
        const int nameLength = readInt();
        if (nameLength <= 0 || offset + static_cast<size_t>(nameLength) > size) return false;
        const std::string nameUtf8(data + offset, static_cast<size_t>(nameLength));
        offset += static_cast<size_t>(nameLength);
        const int dataLength = readInt();
        if (dataLength < 0 || offset + static_cast<size_t>(dataLength) > size) return false;
        const char* blob = data + offset;
        offset += static_cast<size_t>(dataLength);

        std::wstring name = utf8ToWide(nameUtf8.c_str(), nameLength);
        for (wchar_t& c : name)
            if (c == L'/') c = L'\\';
        expected.push_back(name);
        if (!writeFile(appDir + L"\\" + name, blob, dataLength)) return false;
    }
    // Rimuove i file rimasti da versioni precedenti del bundle (per esempio
    // l'avviso ASIO): l'appDir contiene solo file generati dal payload.
    pruneDirectory(appDir, appDir, expected);
    return writeFile(markerPath, marker.data(), static_cast<int>(marker.size()));
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    // RT_RCDATA e' definito come MAKEINTRESOURCEA(10): serve la controparte wide.
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(IDR_PAYLOAD),
                                   MAKEINTRESOURCEW(10));
    HGLOBAL handle = resource ? LoadResource(instance, resource) : nullptr;
    const char* payload = handle ? static_cast<const char*>(LockResource(handle)) : nullptr;
    const size_t payloadSize = resource ? SizeofResource(instance, resource) : 0;
    if (!payload || payloadSize == 0) {
        MessageBoxW(nullptr, L"Risorse interne mancanti: il bundle non e valido.",
                    L"SoundfontMidiPerformer", MB_ICONERROR);
        return 1;
    }

    std::wstring base = envWide(L"LOCALAPPDATA");
    if (base.empty()) base = envWide(L"TEMP");
    if (base.empty()) base = L".";
#ifdef _WIN64
    const wchar_t* const archSuffix = L"_x64";
#else
    const wchar_t* const archSuffix = L"_x86";
#endif
    const std::wstring appDir = base + L"\\SoundfontMidiPerformer\\App" + archSuffix;
    const std::wstring markerPath = appDir + L"\\payload.ver";
    const std::wstring exePath = appDir + L"\\SoundfontMidiPerformer_Core.exe";
    const std::string marker = payloadHash(payload, payloadSize);

    const std::string stored = readMarker(markerPath);
    DWORD exeAttributes = GetFileAttributesW(exePath.c_str());
    const bool upToDate = stored == marker && exeAttributes != INVALID_FILE_ATTRIBUTES;
    if (!upToDate && !extractPayload(payload, payloadSize, appDir, markerPath, marker)) {
        MessageBoxW(nullptr, L"Impossibile estrarre i file di SoundfontMidiPerformer.",
                    L"SoundfontMidiPerformer", MB_ICONERROR);
        return 1;
    }

    std::wstring command = L"\"" + exePath + L"\" --appdir=\"" + appDir + L"\"";
    for (int i = 1; i < argc; ++i) {
        command += L" \"";
        command += argv[i];
        command += L"\"";
    }
    LocalFree(argv);
    std::vector<wchar_t> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back(0);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exePath.c_str(), commandBuffer.data(), nullptr, nullptr, FALSE,
                        0, nullptr, appDir.c_str(), &startup, &process)) {
        MessageBoxW(nullptr, L"Impossibile avviare SoundfontMidiPerformer.", L"SoundfontMidiPerformer", MB_ICONERROR);
        return 1;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return static_cast<int>(exitCode);
}
