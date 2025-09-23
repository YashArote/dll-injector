#pragma once
#include <windows.h>
#include <iostream>
#include <detours.h>

// Base class for all hooks
class BaseHook {
public:
    virtual void hook() = 0;   // Method to hook the function
    virtual void unhook() = 0; // Method to unhook the function
    virtual ~BaseHook() = default;
};

// HookCreateFile class declaration (inherits from BaseHook)
class HookCreateFile : public BaseHook {
private:
    bool toMonitor;
    std::string lpFileName;
    static HANDLE(WINAPI* OriginalCreateFile)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

    static HookCreateFile* instance; 
    static std::string fileName;
    HookCreateFile(bool monitorFlag);

public:
   
    static HookCreateFile* getInstance(bool monitorFlag = false);
    static void destroyInstance();
    static void setFileName(std::string );
    static bool instanceExists();
    void hook() override;
    void unhook() override;

    // Static function that will replace the original CreateFile
    static HANDLE WINAPI DetouredCreateFile(
        LPCWSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
        LPSECURITY_ATTRIBUTES lpSecurityAttributes, DWORD dwCreationDisposition,
        DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);

    // Monitoring function
    void monitor(LPCWSTR lpFileName);
};

// HOOK_CREATE_FILE_H
