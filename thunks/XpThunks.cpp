#include "core/Common.h"

namespace
{
    typedef DWORD (WINAPI *FlsAllocFn)(void*);
    typedef BOOL (WINAPI *FlsFreeFn)(DWORD);
    typedef PVOID (WINAPI *FlsGetValueFn)(DWORD);
    typedef BOOL (WINAPI *FlsSetValueFn)(DWORD, PVOID);
    typedef BOOL (WINAPI *InitializeCriticalSectionExFn)(LPCRITICAL_SECTION, DWORD, DWORD);

    volatile LONG s_resolved = 0;
    FlsAllocFn s_flsAlloc = NULL;
    FlsFreeFn s_flsFree = NULL;
    FlsGetValueFn s_flsGetValue = NULL;
    FlsSetValueFn s_flsSetValue = NULL;
    InitializeCriticalSectionExFn s_initializeCriticalSectionEx = NULL;

    void Resolve()
    {
        if (s_resolved != 0)
        {
            return;
        }
        HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
        FlsAllocFn flsAlloc = (FlsAllocFn)GetProcAddress(kernel32, "FlsAlloc");
        FlsFreeFn flsFree = (FlsFreeFn)GetProcAddress(kernel32, "FlsFree");
        FlsGetValueFn flsGetValue = (FlsGetValueFn)GetProcAddress(kernel32, "FlsGetValue");
        FlsSetValueFn flsSetValue = (FlsSetValueFn)GetProcAddress(kernel32, "FlsSetValue");

        if (flsAlloc != NULL && flsFree != NULL && flsGetValue != NULL && flsSetValue != NULL)
        {
            s_flsAlloc = flsAlloc;
            s_flsFree = flsFree;
            s_flsGetValue = flsGetValue;
            s_flsSetValue = flsSetValue;
        }
        s_initializeCriticalSectionEx = (InitializeCriticalSectionExFn)GetProcAddress(kernel32, "InitializeCriticalSectionEx");
        InterlockedExchange(&s_resolved, 1);
    }
}

extern "C"
{
    DWORD WINAPI XpFlsAlloc(void* callback)
    {
        Resolve();
        return s_flsAlloc != NULL ? s_flsAlloc(callback) : TlsAlloc();
    }

    BOOL WINAPI XpFlsFree(DWORD index)
    {
        Resolve();
        return s_flsFree != NULL ? s_flsFree(index) : TlsFree(index);
    }

    PVOID WINAPI XpFlsGetValue(DWORD index)
    {
        Resolve();
        return s_flsGetValue != NULL ? s_flsGetValue(index) : TlsGetValue(index);
    }

    BOOL WINAPI XpFlsSetValue(DWORD index, PVOID value)
    {
        Resolve();
        return s_flsSetValue != NULL ? s_flsSetValue(index, value) : TlsSetValue(index, value);
    }

    BOOL WINAPI XpInitializeCriticalSectionEx(LPCRITICAL_SECTION section, DWORD spinCount, DWORD flags)
    {
        Resolve();
        if (s_initializeCriticalSectionEx != NULL)
        {
            return s_initializeCriticalSectionEx(section, spinCount, flags);
        }
        return InitializeCriticalSectionAndSpinCount(section, spinCount);
    }
}
