#include <windows.h>

#include "memory.h"
#include "os.h"

// Signatures contributed by Daribon
// Example for 1.12.1:
// TimeKeeper at 0x0042b9c0
// GetCPUFrequency at 0x0042c060
// CheckProcessors at 0x004299b0 (Sleep at 0x00429a02 and 0x00429a16)
// UseTSC at 0x00884c80
// TimerTicksPerSecond at 0x008332c0
// TimerToMilliseconds at 0x008332c8
// TimerOffset at 0x00884c88

static const WORD g_sigTimeKeeper[] = {
	0x8B, 0x0D, ANY, ANY, ANY, ANY, // mov ecx, [TimeManager]
	0xE8, ANY, ANY, ANY, ANY,       // call
	0x56,                           // push esi
	0x8D, 0x64, 0x24                // lea esp, [esp]
};

static const WORD g_sigGetCPUFrequency[] = {
	0xE8, ANY, ANY, ANY, ANY,       // call
	0x85, 0xC0,                     // test eax, eax
	0x74, ANY,                      // jz
	0xA1, ANY, ANY, ANY, ANY,       // mov eax, [CPUFrequencyLow]
	0x8B, 0x15, ANY, ANY, ANY, ANY, // mov edx, [CPUFrequencyHigh]
	0xC3                            // ret
};

static const WORD g_sigCheckProcessors[] = {
	0x6A, 0x0A,                           // push 10
	0xFF, 0xD3,                           // call ebx (Sleep)
	0x57,                                 // push edi
	0xFF, 0x15, ANY, ANY, ANY, ANY,       // call [ResumeThread]
	0x80, 0xBE, ANY, ANY, ANY, ANY, 0xFF, // cmp byte ptr [esi+APICIDs], 0xFF
	0x75, ANY,                            // jnz (finished)
	0x6A, 0x0A,                           // push 10
	0xFF, 0xD3                            // call ebx (Sleep)
};

static const WORD g_sigUseTSC[] = {
	0xA1, ANY, ANY, ANY, ANY,       // mov eax, [UseTSC]
	0x85, 0xC0,                     // test eax, eax
	0x89, 0x45, ANY,                // mov [ebp-??], eax
	0x75                            // jnz
};

static const WORD g_sigTimerTicksPerSecond[] = {
	0x8B, 0x15, ANY, ANY, ANY, ANY,           // mov edx, [TimerTicksPerSecond]
	0xC7, 0x45, ANY, ANY, ANY, ANY, ANY,      // mov [ebp-??], ????????
	0x89, 0x45, ANY,                          // mov [ebp-??], eax
	0x89, 0x75                                // mov [ebp-??], esi
};

static const WORD g_sigTimerToMilliseconds[] = {
	0xDC, 0x0D, ANY, ANY, ANY, ANY, // fmul [TimerToMilliseconds]
	0xDC, 0x05, ANY, ANY, ANY, ANY, // fadd [TimerOffset]
	0xDD, 0x45                      // fld [ebp-??]
};

static const WORD g_sigTimerOffset[] = {
	0xDC, 0x05, ANY, ANY, ANY, ANY, // fadd [TimerOffset]
	0xE8, ANY, ANY, ANY, ANY,       // call
	0x8B, 0xE5                      // mov esp, ebp
};

PBYTE FindSignature(PBYTE pStart, PBYTE pEnd, const WORD* pSignature, int length) {
	for(PBYTE pCurrent = pStart; pEnd - pCurrent >= length; pCurrent++) {
		int matching = 0;
		while(matching < length && (pSignature[matching] == ANY || pSignature[matching] == pCurrent[matching])) {
			matching++;
		}
		if(matching == length) {
			return pCurrent;
		}
	}

	return NULL;
}

// Search for a signature in the code sections of the game executable
static PBYTE FindInGame(const WORD* pSignature, int length) {
	PBYTE pBase = (PBYTE)GetModuleHandle(NULL);
	PIMAGE_NT_HEADERS pHeaders = (PIMAGE_NT_HEADERS)(pBase + ((PIMAGE_DOS_HEADER)pBase)->e_lfanew);
	PIMAGE_SECTION_HEADER pSection = IMAGE_FIRST_SECTION(pHeaders);

	for(int i = 0; i < pHeaders->FileHeader.NumberOfSections; i++, pSection++) {
		if(pSection->Characteristics & IMAGE_SCN_MEM_EXECUTE) {
			PBYTE pStart = pBase + pSection->VirtualAddress;
			PBYTE pResult = FindSignature(pStart, pStart + pSection->Misc.VirtualSize, pSignature, length);
			if(pResult) {
				return pResult;
			}
		}
	}

	return NULL;
}

// Read the address used by an instruction
static PVOID ResolveXRef(PBYTE pCode, int offset) {
	return *(PVOID*)(pCode + offset);
}

BOOL ScanMemory(PVF_ADDRESSES pResult) {
	PBYTE pTimeKeeper = FindInGame(g_sigTimeKeeper, ARRAYSIZE(g_sigTimeKeeper));
	PBYTE pGetCPUFrequency = FindInGame(g_sigGetCPUFrequency, ARRAYSIZE(g_sigGetCPUFrequency));
	PBYTE pCheckProcessors = FindInGame(g_sigCheckProcessors, ARRAYSIZE(g_sigCheckProcessors));
	PBYTE pUseTSC = FindInGame(g_sigUseTSC, ARRAYSIZE(g_sigUseTSC));
	PBYTE pTimerTicksPerSecond = FindInGame(g_sigTimerTicksPerSecond, ARRAYSIZE(g_sigTimerTicksPerSecond));
	PBYTE pTimerToMilliseconds = FindInGame(g_sigTimerToMilliseconds, ARRAYSIZE(g_sigTimerToMilliseconds));
	PBYTE pTimerOffset = FindInGame(g_sigTimerOffset, ARRAYSIZE(g_sigTimerOffset));

	DebugOutputF(L"TimeKeeper=%p GetCPUFrequency=%p CheckProcessors=%p", pTimeKeeper, pGetCPUFrequency, pCheckProcessors);
	DebugOutputF(L"Code using UseTSC=%p TimerTicksPerSecond=%p TimerToMilliseconds=%p TimerOffset=%p",
		pUseTSC, pTimerTicksPerSecond, pTimerToMilliseconds, pTimerOffset);

	// CheckProcessors only affects how long it takes to start the game, so it doesn't have to exist
	if(!pTimeKeeper || !pGetCPUFrequency || !pUseTSC || !pTimerTicksPerSecond || !pTimerToMilliseconds || !pTimerOffset) {
		return FALSE;
	}

	pResult->pTimeKeeper = pTimeKeeper;
	pResult->ppTimeManager = ResolveXRef(pTimeKeeper, 2);

	pResult->pGetCPUFrequency = pGetCPUFrequency;
	pResult->pReturnCPUFrequency = pGetCPUFrequency + 9;
	pResult->pCPUFrequencyLow = ResolveXRef(pGetCPUFrequency, 10);
	pResult->pCPUFrequencyHigh = ResolveXRef(pGetCPUFrequency, 16);

	pResult->pSleepBeforeCheck = pCheckProcessors;
	pResult->pSleepDuringCheck = pCheckProcessors ? pCheckProcessors + 20 : NULL;

	pResult->pUseTSC = ResolveXRef(pUseTSC, 1);
	pResult->pTimerTicksPerSecond = ResolveXRef(pTimerTicksPerSecond, 2);
	pResult->pTimerToMilliseconds = ResolveXRef(pTimerToMilliseconds, 2);
	pResult->pTimerOffset = ResolveXRef(pTimerOffset, 2);
	return TRUE;
}
