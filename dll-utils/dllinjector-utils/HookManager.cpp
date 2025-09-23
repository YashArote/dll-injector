#include "HookManager.h"
#include <windows.h>
#include <detours.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <unordered_map>
#include <nlohmann/json.hpp>

#define HOOK_BLOCK_IF_NEEDED(override_json, return_expr) \
    if (shouldBlock(override_json)) { \
        SetLastError(ERROR_ACCESS_DENIED); \
        return return_expr; \
    }

#define HOOK_ATTACH_OR_DETACH(original, hooked, toHook) \
    if (toHook) { \
        DetourAttach(reinterpret_cast<void**>(&(original)), reinterpret_cast<void*>(hooked)); \
    } else { \
        DetourDetach(reinterpret_cast<void**>(&(original)), reinterpret_cast<void*>(hooked)); \
    }


using json = nlohmann::json;

// Hook state and override data
static HANDLE(WINAPI* OriginalCreateFileW)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE) = CreateFileW;
static BOOL(WINAPI* OriginalWriteFile)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED) = WriteFile;

json config;

// Utility
std::string readJsonFile(const std::string& path) {
    std::ifstream inFile(path);
    if (!inFile) {
        std::cerr << "Failed to open JSON file: " << path << std::endl;
        return "";
    }
    std::stringstream ss;
    ss << inFile.rdbuf();
    return ss.str();
}

bool shouldBlock(const json & override) {
    return override.contains("block") && override["block"].get<bool>();
}

// Hooked CreateFileW
HANDLE WINAPI HookedCreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile)
{
    OutputDebugStringA(config.dump(4).c_str());
    if (config.contains("CreateFileW")) {
        auto& rule = config["CreateFileW"];
        auto & override = rule["override"];
        // Convert wide string to narrow
        std::wstring inputPathW(lpFileName);
        std::string inputPath(inputPathW.begin(), inputPathW.end());
        OutputDebugStringA("match path is");
        // Match logic: starts with match_path
        if (override.contains("match_path")) {
            std::string matchPrefix = override["match_path"];
            OutputDebugStringA("match path is");
            OutputDebugStringA(matchPrefix.c_str());
            // Remove wildcard if present
            if (matchPrefix.back() == '*') {
                matchPrefix.pop_back();
            }

            if ((inputPath.rfind(matchPrefix, 0) == 0) || override["match_path"]=="default") {
                HOOK_BLOCK_IF_NEEDED(override, FALSE);

                if (override.contains("lpFileName") && override["lpFileName"] != "default") {
                    std::string overridePath = override["lpFileName"];
                    static std::wstring newPath(overridePath.begin(), overridePath.end());
                    lpFileName = newPath.c_str();
                }
            }
        }
    }

    return OriginalCreateFileW(lpFileName, dwDesiredAccess, dwShareMode,
        lpSecurityAttributes, dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
}

// Hooked WriteFile
BOOL WINAPI HookedWriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nNumberOfBytesToWrite,
    LPDWORD lpNumberOfBytesWritten, LPOVERLAPPED lpOverlapped)
{
    std::cout << "[HOOK] WriteFile called." << std::endl;

    if (config.contains("WriteFile")) {
        auto & override = config["WriteFile"]["override"];
        if (shouldBlock(override)) {
            SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }

        static std::string newContent;
        OutputDebugStringA("new content is");
        if (override.contains("lpBuffer") && override["lpBuffer"] != "default") {

            newContent = override["lpBuffer"];
            OutputDebugStringA("new content is");
            OutputDebugStringA(newContent.c_str());
            lpBuffer = newContent.c_str();
        }

        if (override.contains("nNumberOfBytesToWrite") && override["nNumberOfBytesToWrite"] != "default") {
            nNumberOfBytesToWrite = override["nNumberOfBytesToWrite"];
        }
    }

    return OriginalWriteFile(hFile, lpBuffer, nNumberOfBytesToWrite, lpNumberOfBytesWritten, lpOverlapped);
}


// Hooked ReadFile
static BOOL(WINAPI* OriginalReadFile)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED) = ReadFile;
BOOL WINAPI HookedReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead,
    LPDWORD lpNumberOfBytesRead, LPOVERLAPPED lpOverlapped) {

    if (config.contains("ReadFile")) {
        auto & override = config["ReadFile"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, FALSE);

        if (override.contains("nNumberOfBytesToRead") && override["nNumberOfBytesToRead"] != "default") {
            nNumberOfBytesToRead = override["nNumberOfBytesToRead"];
        }
    }

    return OriginalReadFile(hFile, lpBuffer, nNumberOfBytesToRead, lpNumberOfBytesRead, lpOverlapped);
}

// Hooked DeleteFileW
static BOOL(WINAPI* OriginalDeleteFileW)(LPCWSTR) = DeleteFileW;
BOOL WINAPI HookedDeleteFileW(LPCWSTR lpFileName) {

    if (config.contains("DeleteFileW")) {
        auto & override = config["DeleteFileW"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, FALSE);
    }
    return OriginalDeleteFileW(lpFileName);
}

// Hooked MoveFileW
static BOOL(WINAPI* OriginalMoveFileW)(LPCWSTR, LPCWSTR) = MoveFileW;
BOOL WINAPI HookedMoveFileW(LPCWSTR lpExistingFileName, LPCWSTR lpNewFileName) {

    if (config.contains("MoveFileW")) {
        auto & override = config["MoveFileW"]["override"];

        std::wstring sourcePathW(lpExistingFileName);
        std::string sourcePath(sourcePathW.begin(), sourcePathW.end());

        if (override.contains("match_source")) {
            std::string matchPrefix = override["match_source"];

            if (!matchPrefix.empty() && matchPrefix.back() == '*') {
                matchPrefix.pop_back();
            }

            if ((sourcePath.rfind(matchPrefix, 0) == 0) || override["match_source"] == "default") {
                HOOK_BLOCK_IF_NEEDED(override, FALSE);

                if (override.contains("lpNewFileName") && override["lpNewFileName"] != "default") {
                    std::string newPathStr = override["lpNewFileName"];
                    static std::wstring newPath(newPathStr.begin(), newPathStr.end());
                    lpNewFileName = newPath.c_str();
                }

                if (override.contains("lpExistingFileName") && override["lpExistingFileName"] != "default") {
                    std::string oldPathStr = override["lpExistingFileName"];
                    static std::wstring oldPath(oldPathStr.begin(), oldPathStr.end());
                    lpExistingFileName = oldPath.c_str();
                }
            }
        }
    }

    return OriginalMoveFileW(lpExistingFileName, lpNewFileName);
}


// Hooked CopyFileW
static BOOL(WINAPI* OriginalCopyFileW)(LPCWSTR, LPCWSTR, BOOL) = CopyFileW;
BOOL WINAPI HookedCopyFileW(LPCWSTR lpExistingFileName, LPCWSTR lpNewFileName, BOOL bFailIfExists) {
    if (config.contains("CopyFileW")) {
        auto & override = config["CopyFileW"]["override"];
        std::wstring sourcePathW(lpExistingFileName);
        std::string sourcePath(sourcePathW.begin(), sourcePathW.end());

        if (override.contains("match_source")) {
            std::string matchPrefix = override["match_source"];

            if (!matchPrefix.empty() && matchPrefix.back() == '*') {
                matchPrefix.pop_back();
            }

            if ((sourcePath.rfind(matchPrefix, 0) == 0) || override["match_source"] == "default") {

                HOOK_BLOCK_IF_NEEDED(override, FALSE);

                if (override.contains("lpNewFileName") && override["lpNewFileName"] != "default") {
                    std::string overridePath = override["lpNewFileName"];
                    static std::wstring newPath(overridePath.begin(), overridePath.end());
                    lpNewFileName = newPath.c_str();
                }

                if (override.contains("lpExistingFileName") && override["lpExistingFileName"] != "default") {
                    std::string overrideOldPath = override["lpExistingFileName"];
                    static std::wstring oldPath(overrideOldPath.begin(), overrideOldPath.end());
                    lpExistingFileName = oldPath.c_str();
                }
            }
        }
    }

    return OriginalCopyFileW(lpExistingFileName, lpNewFileName, bFailIfExists);
}


// Hooked CreateDirectoryW
static BOOL(WINAPI* OriginalCreateDirectoryW)(LPCWSTR, LPSECURITY_ATTRIBUTES) = CreateDirectoryW;
BOOL WINAPI HookedCreateDirectoryW(LPCWSTR lpPathName, LPSECURITY_ATTRIBUTES lpSecurityAttributes) {
    OutputDebugStringA("create dir called by file manager");

    if (config.contains("CreateDirectoryW")) {
        auto & override = config["CreateDirectoryW"]["override"];
        OutputDebugStringA("create dir called by file manager hooked");

        std::wstring pathW(lpPathName);
        std::string path(pathW.begin(), pathW.end());

        if (override.contains("match_path")) {
            std::string matchPrefix = override["match_path"];


            if ((path.rfind(matchPrefix, 0) == 0) || override["match_path"] == "default") {

                HOOK_BLOCK_IF_NEEDED(override, FALSE);

                if (override.contains("lpPathName") && override["lpPathName"] != "default") {
                    std::string newPathStr = override["lpPathName"];
                    static std::wstring newPath(newPathStr.begin(), newPathStr.end());
                    lpPathName = newPath.c_str();
                }
            }
        }
    }

    return OriginalCreateDirectoryW(lpPathName, lpSecurityAttributes);
}

// Hooked RemoveDirectoryW
static BOOL(WINAPI* OriginalRemoveDirectoryW)(LPCWSTR) = RemoveDirectoryW;
BOOL WINAPI HookedRemoveDirectoryW(LPCWSTR lpPathName) {

    if (config.contains("RemoveDirectoryW")) {
        auto & override = config["RemoveDirectoryW"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, FALSE);
    }
    return OriginalRemoveDirectoryW(lpPathName);
}

// Hooked RegSetValueExW
static LSTATUS(WINAPI* OriginalRegSetValueExW)(HKEY, LPCWSTR, DWORD, DWORD, const BYTE*, DWORD) = RegSetValueExW;
LSTATUS WINAPI HookedRegSetValueExW(HKEY hKey, LPCWSTR lpValueName, DWORD Reserved, DWORD dwType, const BYTE* lpData, DWORD cbData) {

    if (config.contains("RegSetValueExW")) {
        auto & override = config["RegSetValueExW"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, ERROR_ACCESS_DENIED);
        if (override.contains("lpData") && override["lpData"] != "default") {
            static std::string newDataStr = override["lpData"];
            lpData = (const BYTE*)newDataStr.c_str();
            cbData = (DWORD)newDataStr.size();
        }
    }
    return OriginalRegSetValueExW(hKey, lpValueName, Reserved, dwType, lpData, cbData);
}

static LSTATUS(WINAPI* OriginalRegCreateKeyExW)(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM, LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD) = RegCreateKeyExW;
LSTATUS WINAPI HookedRegCreateKeyExW(HKEY hKey, LPCWSTR lpSubKey, DWORD Reserved,
    LPWSTR lpClass, DWORD dwOptions, REGSAM samDesired,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes, PHKEY phkResult, LPDWORD lpdwDisposition) {

    if (config.contains("RegCreateKeyExW")) {
        auto & override = config["RegCreateKeyExW"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, ERROR_ACCESS_DENIED);
    }
    return OriginalRegCreateKeyExW(hKey, lpSubKey, Reserved, lpClass, dwOptions, samDesired, lpSecurityAttributes, phkResult, lpdwDisposition);
}


static HMODULE(WINAPI* OriginalLoadLibraryW)(LPCWSTR) = LoadLibraryW;
HMODULE WINAPI HookedLoadLibraryW(LPCWSTR lpLibFileName) {

    if (config.contains("LoadLibraryW")) {
        auto & override = config["LoadLibraryW"]["override"];
        HOOK_BLOCK_IF_NEEDED(override, NULL);
    }
    return OriginalLoadLibraryW(lpLibFileName);
}


void setupHook(const std::string& functionName,bool toHook){
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    if (functionName == "CreateFileW") {
        HOOK_ATTACH_OR_DETACH(OriginalCreateFileW, HookedCreateFileW, toHook);
    }
    else if (functionName == "WriteFile") {
        HOOK_ATTACH_OR_DETACH(OriginalWriteFile, HookedWriteFile, toHook);
    }
    else if (functionName == "ReadFile") {
        HOOK_ATTACH_OR_DETACH(OriginalReadFile, HookedReadFile, toHook);
    }
    else if (functionName == "DeleteFileW") {
        HOOK_ATTACH_OR_DETACH(OriginalDeleteFileW, HookedDeleteFileW, toHook);
    }
    else if (functionName == "MoveFileW") {
        HOOK_ATTACH_OR_DETACH(OriginalMoveFileW, HookedMoveFileW, toHook);
    }
    else if (functionName == "CopyFileW") {
        HOOK_ATTACH_OR_DETACH(OriginalCopyFileW, HookedCopyFileW, toHook);
    }
    else if (functionName == "CreateDirectoryW") {
        HOOK_ATTACH_OR_DETACH(OriginalCreateDirectoryW, HookedCreateDirectoryW, toHook);
    }
    else if (functionName == "RemoveDirectoryW") {
        HOOK_ATTACH_OR_DETACH(OriginalRemoveDirectoryW, HookedRemoveDirectoryW, toHook);
    }
    else if (functionName == "RegSetValueExW") {
        HOOK_ATTACH_OR_DETACH(OriginalRegSetValueExW, HookedRegSetValueExW, toHook);
    }
    else if (functionName == "RegCreateKeyExW") {
        HOOK_ATTACH_OR_DETACH(OriginalRegCreateKeyExW, HookedRegCreateKeyExW, toHook);
    }
    else if (functionName == "LoadLibraryW") {
        HOOK_ATTACH_OR_DETACH(OriginalLoadLibraryW, HookedLoadLibraryW, toHook);
    }
    else {
        std::cerr << "[ERROR] Unsupported function: " << functionName << std::endl;
        DetourTransactionAbort();
        return;
    }

    if (DetourTransactionCommit() == NO_ERROR) {
        std::cout << " Hooked: " << functionName << std::endl;
    }
    else {
        std::cerr << " Failed to hook: " << functionName << std::endl;
    }
}


void initializeHooksFromConfig(const std::string& configPath, const char funcName[]) {
    OutputDebugStringA("before reading raw");
    std::string rawJson = readJsonFile(configPath);
    OutputDebugStringA(("Reading config from: " + configPath).c_str());

    if (strcmp(funcName, "") != 0) {
        setupHook(funcName,false);
        return;
    }

    try {
        config = json::parse(rawJson);
    }
    catch (const std::exception& e) {
        std::cerr << "JSON parse error: " << e.what() << std::endl;
        return;
    }
    OutputDebugStringA("Before for in dll");
    for (auto it = config.begin(); it != config.end(); ++it) {
        const std::string funcName = it.key();
        const json& settings = it.value();

        if (funcName == "monitor" || funcName == "pid") continue;
        OutputDebugStringA(funcName.c_str());
        setupHook(funcName,true);
    }


}
