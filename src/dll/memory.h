#pragma once

#include <windows.h>

// Matches any byte in a signature
#define ANY 0x100

typedef struct {
	// OsTimeManager::TimeKeeper, runs on a background thread to adjust the timer during gameplay
	PBYTE pTimeKeeper;
	// Pointer to the OsTimeManager instance, NULL until the game has started the TimeKeeper thread
	PVOID* ppTimeManager;

	// Called once on the main thread during startup
	PBYTE pGetCPUFrequency;
	// The last part of GetCPUFrequency, returns the value of these two variables
	PBYTE pReturnCPUFrequency;
	PDWORD pCPUFrequencyLow;
	PDWORD pCPUFrequencyHigh;

	// Conditional jump that leaves the loop in CheckProcessors if there are no (more) processors, NULL if it wasn't found
	PBYTE pProcessorLoop;

	// 0 => OsGetAsyncTime uses GetTickCount
	// 1 => OsGetAsyncTime uses RDTSC
	volatile BOOL* pUseTSC;
	// UseTSC = 0 => Unused
	// UseTSC = 1 => TSC frequency of processor
	volatile LONGLONG* pTimerTicksPerSecond;
	// Used by OsGetAsyncTimeMs to normalize value from OsGetAsyncTime
	volatile double* pTimerToMilliseconds;
	// Used by OsGetAsyncTimeMs to align GetTickCount and RDTSC
	volatile double* pTimerOffset;
} VF_ADDRESSES, *PVF_ADDRESSES;

// Search for a signature in memory from pStart to pEnd
PBYTE FindSignature(PBYTE pStart, PBYTE pEnd, const WORD* pSignature, int length);

// Scan the game executable for addresses required by VanillaFixes
BOOL ScanMemory(PVF_ADDRESSES pResult);
