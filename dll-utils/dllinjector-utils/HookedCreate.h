#pragma once
#ifndef SIMPLE_HOOK_H
#define SIMPLE_HOOK_H

#include <windows.h>
#include <string>
#include <detours.h>
#include <iostream>
#include <sstream>
#define SHARED_MEM_SIZE 256
#define SHARED_MEM_NAME "Local\\MySharedMemory"
#define EVENT_NAME "Local\\CheckPresence"

#include "LpFile.h"

class SimpleHook {
private:
     bool monitor;          
   static std::string fileName; 
    bool isHooked;        
    static HANDLE(WINAPI* OriginalCreateFileW)(
        LPCWSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile);

   
    static HANDLE WINAPI HookedCreateFileW(
        LPCWSTR lpFileName,
        DWORD dwDesiredAccess,
        DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes,
        DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes,
        HANDLE hTemplateFile);

public:
    
    SimpleHook()
        :  isHooked(false) {}

  
    ~SimpleHook() {
        if (isHooked) {
            unhook();
        }
    }

    void hook() {
        if (isHooked) {
            std::cerr << "Already hooked!\n";
            return;
        }
        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        DetourAttach(&(PVOID&)OriginalCreateFileW, HookedCreateFileW);
        if (DetourTransactionCommit() == NO_ERROR) {
            isHooked = true;
            std::cout << "Hook successful!\n";
        }
        else {
            std::cerr << "Failed to hook!\n";
        }
    }
  
   
    void unhook() {
        if (!isHooked) {
            std::cerr << "Not currently hooked!\n";
            return;
        }

        std::cout << "Unhooking CreateFileW for file: " << fileName << "\n";

        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        DetourDetach(&(PVOID&)OriginalCreateFileW, HookedCreateFileW);
        if (DetourTransactionCommit() == NO_ERROR) {
            isHooked = false;
            std::cout << "Unhook successful!\n";
        }
        else {
            std::cerr << "Failed to unhook!\n";
        }
    }

    static void monitorFunction(LPCWSTR lpFileName) {
        std::cout << "Monitoring enabled for file: ";
      
    }
   
    
    bool isMonitoring() const { return monitor; }
    void setMonitoring(bool monitorFlag) { monitor = monitorFlag; }

    static std::string getFileName() { return fileName; }
    static void setFileName(const std::string& lpfileName) { fileName = lpfileName; }
};
std::string SimpleHook::fileName;

HANDLE(WINAPI* SimpleHook::OriginalCreateFileW)(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile) = CreateFileW;


HANDLE WINAPI SimpleHook::HookedCreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile) {
    std::wcout << L"Hooked CreateFileW called with file: " << lpFileName << L"\n";
    
    if (wcsstr(lpFileName, L"E:\\Downloads\\hook") ) {
        std::string lpName = "E:\\Downloads\\hook\\" + std::string("hacked") + std::string(".txt");
        int length = MultiByteToWideChar(CP_UTF8, 0, lpName.c_str(), -1, NULL, 0);
        wchar_t* wideStr = new wchar_t[length];
        MultiByteToWideChar(CP_UTF8, 0, lpName.c_str(), -1, wideStr, length);
        lpFileName = wideStr;
    }
  
    return OriginalCreateFileW(
        lpFileName,
        dwDesiredAccess,
        dwShareMode,
        lpSecurityAttributes,
        dwCreationDisposition,
        dwFlagsAndAttributes,
        hTemplateFile);
}

#endif 
