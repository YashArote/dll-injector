// dllmain.cpp : Defines the entry point for the DLL application.
#include "pch.h"
#include <stdint.h>
#include <stdio.h>
#include <memoryapi.h>
#include<iostream>
#include <psapi.h>
#include<vector>
#include<Shlwapi.h>
#include<array>
#include<map>
#include<detours.h>
#include "LpFile.h"
#include "HookedCreate.h"
#include "HookManager.h"
#include <filesystem>
#define SHARED_MEM_SIZE 256
#define SHARED_MEM_NAME "Local\\MySharedMemory"
#define EVENT_NAME "Local\\CheckPresence"

struct SharedData {
    char eventName[5];
    char data[20];
    char result[10];
    std::array<std::string,10> moduleName;
    std::array<std::string, 10> parameters;
    bool monitor;
    bool error;
};
HANDLE hMapFile = NULL;
HANDLE hEvent = NULL;
SharedData* pSharedData = NULL;
HANDLE hThread = NULL;
char toUnhookName[50]="";
void Cleanup();
void InitSharedMemory() {
    hMapFile = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SharedData), SHARED_MEM_NAME);
    if (hMapFile == NULL) {
        std::cout << "Mapping failed from dll" << GetLastError() << std::endl;
        OutputDebugStringA("mapping failed from dll");
        return;
    }
    pSharedData = (SharedData*)MapViewOfFile(hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedData));
    if (pSharedData == NULL) {
        std::cout << "Closing handle";
        OutputDebugStringA("closing handle");
        CloseHandle(hMapFile);
        hMapFile = NULL;
    }
    hEvent = CreateEventA(NULL, TRUE, FALSE, EVENT_NAME);
    if (hEvent == NULL) {
        std::cout << "Event null";
        OutputDebugStringA("event null");
        UnmapViewOfFile(pSharedData);
        CloseHandle(hMapFile);
        pSharedData = NULL;
        hMapFile = NULL;
    }
    std::cout << "memory initializedddd";
    OutputDebugStringA("shared memory initialized");
}
std::string GetModuleName(HMODULE hModule) {
    char path[MAX_PATH];
    if (GetModuleFileNameA(hModule, path, sizeof(path)) == 0) {
        return ""; // Failed to get the module file name
    }

    // Extract the file name from the path
    char* fileName = PathFindFileNameA(path);
    return std::string(fileName);
}
std::string getDllDir(HMODULE hModule) {
    char path[MAX_PATH];
    GetModuleFileNameA(hModule, path, MAX_PATH);
    std::string fullPath(path);
    size_t lastSlash = fullPath.find_last_of("\\/");
    return fullPath.substr(0, lastSlash);
}
void CheckForFunction(const char* functionName) {
    strcpy_s(pSharedData->result, "wait");
    printf(pSharedData->result);
    HMODULE hModule = GetModuleHandle(NULL);
    std::vector<std::string> foundIn;
    int counter = 0;
    if (hModule) {
        WCHAR moduleName[MAX_PATH];
        DWORD length = GetModuleFileName(hModule, moduleName, MAX_PATH);
        if (length != 0) {
            std::wcout << L"Module name: " << moduleName << std::endl;
        }
        else {
            std::cerr << "Failed to get the module name. Error: " << GetLastError() << std::endl;
        }
        FARPROC proc = GetProcAddress(hModule, functionName);
        if (proc) {
            strcpy(pSharedData->result, "yes");
            pSharedData->moduleName[counter]=GetModuleName(hModule);
            return;
        }
    }
    HMODULE hMods[1024];
    DWORD cbNeeded;
    bool found = false;
    if (EnumProcessModules(GetCurrentProcess(), hMods, sizeof(hMods), &cbNeeded)) {
        for (unsigned int i = 0; i < (cbNeeded / sizeof(HMODULE)); i++) {
            hModule = hMods[i];
            FARPROC proc = GetProcAddress(hModule, functionName);
            std::cout << "iterating in dll:- " << i << std::endl;
            if (proc) {
                OutputDebugStringA("itparyant");
                pSharedData->moduleName[counter]=GetModuleName(hModule);
                counter++;
                OutputDebugStringA("zale");
                found = true;
            }
        }
    }
    std::cout << "found status from dll:- " << found << std::endl;
    OutputDebugStringA("found here"+found);
    if (found)     strcpy_s(pSharedData->result, "yes");
    else   strcpy_s(pSharedData->result, "no");
    OutputDebugStringA("done finding");
}
HMODULE hModule = []() {
    HMODULE h = nullptr;
    GetModuleHandleExA(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(&hModule), 
        &h
    );
    return h;
}();


void theHook() {
    OutputDebugStringA("hooked in dll");
    MessageBoxW(NULL, L"The function you input was called", L"Called!", MB_OK);
}
std::string boolToString(bool value) {
    return value ? "yes" : "no";
}
LPCWSTR charToLPCWSTR(const char* charArray) {
    int length = MultiByteToWideChar(CP_UTF8, 0, charArray, -1, NULL, 0);
    wchar_t* wideStr = new wchar_t[length];
    MultiByteToWideChar(CP_UTF8, 0, charArray, -1, wideStr, length);
    return wideStr; 
}

void CheckForFunctionThread() {
    while (true) {
        pSharedData->error = false;
        try {
            OutputDebugStringA("here at while");
            WaitForSingleObject(hEvent, INFINITE);
            std::cout << "waiting for object completed." << strcmp(pSharedData->eventName, "1") << std::endl;
            OutputDebugStringA("waiting for obj completed");
            std::cout << "data is from dll:- " << pSharedData->eventName;
            if (strcmp(pSharedData->eventName, "1") == 0) {
                std::cout << "calling function checkforfunction" << std::endl;
                OutputDebugStringA("calling checkfunction");
                CheckForFunction(pSharedData->data);
                OutputDebugStringA("done checkforfun");
            }
            if (strcmp(pSharedData->eventName, "2") == 0) {
                std::cout << "error code is 2";
                OutputDebugStringA("close event");
                Cleanup();
              
                FreeLibraryAndExitThread(hModule, 0);
             
            }
            
            if (strcmp(pSharedData->eventName, "4") == 0) {

                LPCWSTR lpStr = charToLPCWSTR(pSharedData->data);
                HMODULE handle = GetModuleHandle(lpStr);
                if (handle == nullptr) std::cout << "Handle is invalid"<<std::endl;
                std::cout << pSharedData->data<<std::endl;
                BOOL res = FreeLibrary(handle);
                std::cout << GetLastError();
                bool result = (res == 0 ? false : true);
                strcpy_s(pSharedData->result, boolToString(result).c_str());
                std::cout << boolToString(result).c_str();
                OutputDebugStringA("done unloading");
            }
           
            if (strcmp(pSharedData->eventName, "6") == 0) {
                OutputDebugStringA("in 6 number");
              
                   OutputDebugStringA("createfile");
                   std::string dllDir = getDllDir(hModule);
                   initializeHooksFromConfig(dllDir + "\\hook_configs\\hook_config.json","");
                   OutputDebugStringA("hook success");
                
            }
            if (strcmp(pSharedData->eventName, "5") == 0) {
                strcpy_s(toUnhookName, pSharedData->data);
                std::string dllDir = getDllDir(hModule);
                initializeHooksFromConfig(dllDir + "\\hook_configs\\hook_config.json", toUnhookName);
                OutputDebugStringA("unhook success");
                Sleep(500);
                Cleanup();
                FreeLibraryAndExitThread(hModule, 0);

            }

        }
        catch (...) {
            pSharedData->error = true;
            std::cout << "error in dll" << GetLastError();
            OutputDebugStringA("error in dll" + GetLastError());
            strcpy_s(pSharedData->result, "no");
            FreeLibraryAndExitThread(hModule, 0);
        }
        ResetEvent(hEvent);
    }
   
 }


void Cleanup() {
    OutputDebugStringA("cleaning up");
    if (pSharedData) {
        UnmapViewOfFile(pSharedData);
        pSharedData = NULL;
    }
    if (hMapFile) {
        CloseHandle(hMapFile);
        hMapFile = NULL;
    }
    if (hEvent) {
        CloseHandle(hEvent);
        hEvent = NULL;
    }
}

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        try {            
            InitSharedMemory();
            std::cout << "Shared memory created  " << std::endl;

            OutputDebugStringA("shared memory created");
            hThread = CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)CheckForFunctionThread, nullptr, 0, nullptr);
        }
        catch (...) {
            FreeLibraryAndExitThread(hModule, 0);//exit this dll(library) this is injected into target
        }
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
       
        break;
    }
    return TRUE;
}

