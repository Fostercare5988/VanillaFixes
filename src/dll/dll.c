#include <windows.h>
#include <intrin.h>
#include <shlwapi.h>

#include "loader.h"
#include "memory.h"
#include "os.h"
#include "tsc.h"

// VfPatcher.dll is loaded before any game code has been executed and removes itself before the login screen appears:
//
// 1. DllMain searches for the game's timer functions and replaces TimeKeeper and GetCPUFrequency.
// 2. The game calls CheckProcessors, which would wait about 20 ms for every logical processor. Nothing uses the result, so
//    the loop in this function is skipped.
// 3. The game creates a thread for TimeKeeper. The original function would stay active in the background and adjust the
//    timer during gameplay. Our replacement returns immediately.
// 4. The game calls GetCPUFrequency on the main thread. Our replacement configures the timer, initializes other mods,
//    restores the original code and unloads the DLL.

// Functions and variables that are used by assembly code must be marked to prevent the compiler from removing them ("used")
// or warning about them ("unused")
#ifdef _MSC_VER
#define USED_BY_ASM
#else
#define USED_BY_ASM __attribute__((used, unused))
#endif

// Handle to this module and the function that is used to unload it
static USED_BY_ASM HMODULE g_hSelf;
static USED_BY_ASM BOOL (WINAPI* g_pFreeLibrary)(HMODULE);

static VF_ADDRESSES g_addresses;

// When the DLL was loaded, used to calibrate the timer
static VF_TIME_SAMPLE g_loadTime;

// Handle to the TimeKeeper thread, set by the thread itself
static volatile HANDLE g_hTimeKeeperThread;

// Size of a JMP instruction with a relative address
#define JMP_SIZE 5

// Code of the game that has been changed, and what was there before
typedef struct {
	PBYTE pTarget;
	BYTE originalCode[JMP_SIZE];
} VF_PATCH, *PVF_PATCH;

static VF_PATCH g_timeKeeperPatch;
static VF_PATCH g_getCPUFrequencyPatch;
static VF_PATCH g_processorLoopPatch;

static BOOL WriteCode(PBYTE pTarget, const BYTE* pCode) {
	DWORD oldProtect;
	if(!VirtualProtect(pTarget, JMP_SIZE, PAGE_EXECUTE_READWRITE, &oldProtect)) {
		return FALSE;
	}

	CopyMemory(pTarget, pCode, JMP_SIZE);

	VirtualProtect(pTarget, JMP_SIZE, oldProtect, &oldProtect);
	FlushInstructionCache(GetCurrentProcess(), pTarget, JMP_SIZE);
	return TRUE;
}

// Change the code of the game until RemovePatches is called. No other thread can be executing it.
static BOOL InstallPatch(PVF_PATCH pPatch, PBYTE pTarget, const BYTE* pCode) {
	CopyMemory(pPatch->originalCode, pTarget, JMP_SIZE);
	if(!WriteCode(pTarget, pCode)) {
		return FALSE;
	}

	pPatch->pTarget = pTarget;
	return TRUE;
}

// Redirect a function. The original can't be called until RemovePatches is called.
static BOOL InstallHook(PVF_PATCH pPatch, PBYTE pTarget, PVOID pReplacement) {
	BYTE jmp[JMP_SIZE] = { 0xE9 };
	LONG distance = (LONG)((PBYTE)pReplacement - (pTarget + JMP_SIZE));
	CopyMemory(&jmp[1], &distance, sizeof(distance));
	return InstallPatch(pPatch, pTarget, jmp);
}

// Change a conditional jump (Jcc with a distance of 1 byte) so that it's always taken
static BOOL InstallUnconditionalJump(PVF_PATCH pPatch, PBYTE pTarget) {
	BYTE code[JMP_SIZE];
	CopyMemory(code, pTarget, JMP_SIZE);
	code[0] = 0xEB;
	return InstallPatch(pPatch, pTarget, code);
}

static void RemovePatch(PVF_PATCH pPatch) {
	if(pPatch->pTarget) {
		WriteCode(pPatch->pTarget, pPatch->originalCode);
		pPatch->pTarget = NULL;
	}
}

static void RemovePatches(void) {
	RemovePatch(&g_timeKeeperPatch);
	RemovePatch(&g_getCPUFrequencyPatch);
	RemovePatch(&g_processorLoopPatch);
}

// Replaces OsTimeManager::TimeKeeper
static DWORD WINAPI VfTimeKeeper(LPVOID lpParameter) {
	// This thread is still executing code in this module, so the main thread has to wait for it to exit before unloading
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), (LPHANDLE)&g_hTimeKeeperThread,
		SYNCHRONIZE, FALSE, 0);
	return 0;
}

static void ConfigureTimer(void) {
	LONGLONG ticksPerSecond = CalibrateTSC(&g_loadTime);
	double toMilliseconds = 1000.0 / (double)ticksPerSecond;
	// Continue from the current value of GetTickCount, which is what the game has been using until now
	double offset = (double)GetTickCount() - (double)(LONGLONG)__rdtsc() * toMilliseconds;

	*g_addresses.pTimerTicksPerSecond = ticksPerSecond;
	*g_addresses.pTimerToMilliseconds = toMilliseconds;
	*g_addresses.pTimerOffset = offset;
	*g_addresses.pUseTSC = TRUE;

	// The game assumes the TSC frequency is equal to the CPU frequency
	*g_addresses.pCPUFrequencyLow = (DWORD)ticksPerSecond;
	*g_addresses.pCPUFrequencyHigh = (DWORD)(ticksPerSecond >> 32);

	DebugOutputF(L"Timer frequency is %lu kHz", (DWORD)(ticksPerSecond / 1000));
}

typedef DWORD (*PLOAD)(void);

// Call the Load function in DLLs that were loaded by the launcher
static void InitAdditionalDLLs(void) {
	WCHAR directory[MAX_PATH];

	// Search for dlls.txt in the same order as the launcher
	GetModuleFileName(g_hSelf, directory, MAX_PATH);
	PathRemoveFileSpec(directory);
	PVF_DLL_LIST pList = LoaderReadList(directory);
	if(!pList) {
		GetModuleFileName(NULL, directory, MAX_PATH);
		PathRemoveFileSpec(directory);
		pList = LoaderReadList(directory);
	}

	for(int i = 0; pList && i < pList->count; i++) {
		LPCWSTR pFileName = PathFindFileName(pList->paths[i]);
		HMODULE hModule = GetModuleHandle(pList->paths[i]);
		if(!hModule) {
			hModule = GetModuleHandle(pFileName);
		}
		if(!hModule) {
			MessageBoxF(MB_ICONERROR, L"%ls is listed in dlls.txt but was not loaded by the launcher.", pFileName);
			continue;
		}

		PLOAD pLoad = (PLOAD)GetProcAddress(hModule, "Load");
		DWORD error = pLoad ? pLoad() : 0;
		DebugOutputF(L"%ls: %ls (%lu)", pFileName, pLoad ? L"Called Load function" : L"No Load function", error);
		if(error) {
			MessageBoxF(MB_ICONERROR, L"%ls was not loaded properly (error %lu).", pFileName, error);
		}
	}

	LocalFree(pList);
}

// Does everything that has to be done on the main thread before the game continues.
// Returns the address of the code in the game that should be executed next.
static USED_BY_ASM PBYTE VfMain(void) {
	// The TimeKeeper thread was created a moment ago and may not have been scheduled yet
	while(!g_hTimeKeeperThread) {
		Sleep(1);
	}
	WaitForSingleObject(g_hTimeKeeperThread, INFINITE);
	CloseHandle(g_hTimeKeeperThread);

	ConfigureTimer();
	RemovePatches();
	InitAdditionalDLLs();

	DebugOutputF(L"Done! Unloading from process %lu...", GetCurrentProcessId());
	return g_addresses.pReturnCPUFrequency;
}

// Replaces GetCPUFrequency
//
// FreeLibrary can't return to this function because it won't exist anymore. Instead it returns directly to the game, at the end
// of the original GetCPUFrequency. This code loads the frequency (set by ConfigureTimer) and returns to the caller.
#ifdef _MSC_VER
static __declspec(naked) void VfGetCPUFrequency(void) {
	__asm {
		call VfMain
		push g_hSelf // Argument for FreeLibrary
		push eax     // Return address
		jmp g_pFreeLibrary
	}
}
#else
static __attribute__((naked)) void VfGetCPUFrequency(void) {
	__asm__(
		"call _VfMain\n"
		"pushl _g_hSelf\n" // Argument for FreeLibrary
		"pushl %eax\n"     // Return address
		"jmp *_g_pFreeLibrary\n"
	);
}
#endif

static BOOL Attach(void) {
	// Search for addresses before the game has a chance to write to memory
	if(!ScanMemory(&g_addresses)) {
		return FALSE;
	}

	// It's too late to do anything if the game has already created the TimeKeeper thread
	if(*g_addresses.ppTimeManager) {
		DebugOutputF(L"The DLL must be loaded before the game has started");
		return FALSE;
	}

	// The time until GetCPUFrequency is called will be used to calibrate the timer
	g_loadTime = SampleTime();

	// The game has built-in UI scaling which means Windows DPI scaling is unnecessary
	// Only the first attempt to change this setting is successful, and there are other mods that use a less suitable mode
	EnableDPIAwareness();

	IncreaseTimerResolution();
	DisablePowerThrottling();

	// CheckProcessors creates a thread on every logical processor to find out which of them share a core, and calls Sleep(10)
	// twice each time. Leave the loop before it has started, as if there were no processors.
	if(g_addresses.pProcessorLoop) {
		InstallUnconditionalJump(&g_processorLoopPatch, g_addresses.pProcessorLoop);
	}

	return InstallHook(&g_timeKeeperPatch, g_addresses.pTimeKeeper, &VfTimeKeeper) &&
		InstallHook(&g_getCPUFrequencyPatch, g_addresses.pGetCPUFrequency, &VfGetCPUFrequency);
}

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD reason, LPVOID pReserved) {
	if(reason == DLL_PROCESS_ATTACH) {
		g_hSelf = hInstance;
		g_pFreeLibrary = FreeLibrary;
		return Attach();
	}

	// Don't leave anything behind if the DLL is unloaded early. There is no need to clean up if the process is exiting.
	if(reason == DLL_PROCESS_DETACH && !pReserved) {
		RemovePatches();
	}

	return TRUE;
}
