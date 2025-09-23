
#include "hook.h"
#include "toHook.h"
#include <detours.h>
#include <Windows.h>
#include <stdint.h>
#include <stdio.h>
#include <memoryapi.h>
#include<iostream>
#include <psapi.h>
#include<securitybaseapi.h>
#include<vector>

bool toMonitor = false;
HANDLE(WINAPI* TrueCreateFile)(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile) = CreateFileW;

LPCWSTR characToLPCWSTR(const char* charArray) {
    int length = MultiByteToWideChar(CP_UTF8, 0, charArray, -1, NULL, 0);
    wchar_t* wideStr = new wchar_t[length];
    MultiByteToWideChar(CP_UTF8, 0, charArray, -1, wideStr, length);
    return wideStr; // Return the wide string
}

// Custom CreateFileA function
HANDLE _stdcall HookedCreateFile(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile) {

    // Modify the file name
    OutputDebugString(L"File name is:- ");
    OutputDebugStringW(lpFileName);
//MessageBoxA(NULL, (LPCSTR)lpFileName, "Hooked successfully", NULL);
    // Call the original CreateFileA with the new file name
    if (wcsstr(lpFileName, L"E:\\Downloads\\hook")) {
        lpFileName = L"E:\\Downloads\\hacked.txt";
    }
    return TrueCreateFile(
 
       lpFileName, // Use the new file name
        dwDesiredAccess,
        dwShareMode,
        lpSecurityAttributes,
        dwCreationDisposition,
        dwFlagsAndAttributes,
        hTemplateFile);
}
static BOOL(WINAPI* TrueWriteFileW)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED) =WriteFile;


void hookCreateFile(bool monitor) {
    toMonitor = monitor;
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());

    if (DetourAttach(&(PVOID&)TrueCreateFile, (PVOID)HookedCreateFile) == NO_ERROR) {
        OutputDebugStringA("CreateFileW hook attached successfully.\n");
    }
    else {
        OutputDebugStringA("Failed to attach CreateFileW hook.\n");
    }

    if (DetourTransactionCommit() == NO_ERROR) {
        OutputDebugStringA("CreateFileW hook committed successfully.\n");
    }
    else {
        OutputDebugStringA("Failed to commit CreateFileW hook.\n");
    }
}


void* AllocatePageNearAddress(void* targetAddr)
{
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    const uint64_t PAGE_SIZE = sysInfo.dwPageSize;

    uint64_t startAddr = (uint64_t(targetAddr) & ~(PAGE_SIZE - 1)); //round down to nearest page boundary
    uint64_t minAddr = min(startAddr - 0x7FFFFF00, (uint64_t)sysInfo.lpMinimumApplicationAddress);
    uint64_t maxAddr = max(startAddr + 0x7FFFFF00, (uint64_t)sysInfo.lpMaximumApplicationAddress);

    uint64_t startPage = (startAddr - (startAddr % PAGE_SIZE));

    uint64_t pageOffset = 1;
    while (1)
    {
        uint64_t byteOffset = pageOffset * PAGE_SIZE;
        uint64_t highAddr = startPage + byteOffset;
        uint64_t lowAddr = (startPage > byteOffset) ? startPage - byteOffset : 0;

        bool needsExit = highAddr > maxAddr && lowAddr < minAddr;

        if (highAddr < maxAddr)
        {
            void* outAddr = VirtualAlloc((void*)highAddr, PAGE_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (outAddr)
                return outAddr;
        }

        if (lowAddr > minAddr)
        {
            void* outAddr = VirtualAlloc((void*)lowAddr, PAGE_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (outAddr != nullptr)
                return outAddr;
        }

        pageOffset++;

        if (needsExit)
        {
            break;
        }
    }

    return nullptr;
}

void WriteAbsoluteJump64(void* absJumpMemory, void* addrToJumpTo)
{
    uint8_t absJumpInstructions[] =
    {
      0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, //mov r10, addr
      0x41, 0xFF, 0xE2 //jmp r10
    };
    // uint64_t addrtoJumpFor32 = (uint64_t)absJumpMemory - ((uint64_t)addrToJumpTo + 5);
    uint64_t addrToJumpTo64 = (uint64_t)addrToJumpTo;
    memcpy(&absJumpInstructions[2], &addrToJumpTo64, sizeof(addrToJumpTo64));
    memcpy(absJumpMemory, absJumpInstructions, sizeof(absJumpInstructions));
}

bool InstallHook(void* payloadFunction,char* funcName)
{
    try {
        void* func2hook=GetFunctionPointer(funcName);
        if (func2hook == NULL) {
            return false;
        }
        void* relayFuncMemory;
        relayFuncMemory = AllocatePageNearAddress(func2hook);
        WriteAbsoluteJump64(relayFuncMemory, payloadFunction);

        //write relay func instructions
            //now that the relay function is built, we need to install the E9 jump into the target func,
            //this will jump to the relay function
        DWORD oldProtect;
        VirtualProtect(func2hook, 1024, PAGE_EXECUTE_READWRITE, &oldProtect);

        //32 bit relative jump opcode is E9, takes 1 32 bit operand for jump offset
        uint8_t jmpInstruction[5] = { 0xE9, 0x0, 0x0, 0x0, 0x0 };
        uint64_t relAddr;
        //to fill out the last 4 bytes of jmpInstruction, we need the offset between 
        //the relay function and the instruction immediately AFTER the jmp instruction

        relAddr = (uint64_t)relayFuncMemory - ((uint64_t)func2hook + sizeof(jmpInstruction));
       
        memcpy(jmpInstruction + 1, &relAddr, 4);

        //install the hook
        memcpy(func2hook, jmpInstruction, sizeof(jmpInstruction));
    }
    catch (...) {
        return false;
    }
    return true;
}
void* GetFunctionPointer(const char* functionName) {
    HMODULE hModule = GetModuleHandle(NULL);
    std::vector<std::string> foundIn;
    // Check if the function is present in the main executable
    if (hModule) {
        FARPROC proc = GetProcAddress(hModule, functionName);
        if (proc) {                                             
            // pSharedData->functionFound = TRUE;               
            return proc;
        }
    }
    HMODULE hMods[1024];
    DWORD cbNeeded;
    if (EnumProcessModules(GetCurrentProcess(), hMods, sizeof(hMods), &cbNeeded)) {
        for (unsigned int i = 0; i < (cbNeeded / sizeof(HMODULE)); i++) {
            hModule = hMods[i];
            FARPROC proc = GetProcAddress(hModule, functionName);

            if (proc) {
                return proc;
            }
        }
    }
    return NULL;
}
