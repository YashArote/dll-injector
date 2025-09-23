#pragma once
void* AllocatePageNearAddress(void* targetAddr);
void WriteAbsoluteJump64(void* absJumpMemory, void* addrToJumpTo);
bool InstallHook(void* payloadFunction, char* funcName);
void* GetFunctionPointer(const char* functionName);
