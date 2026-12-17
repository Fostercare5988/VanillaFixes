// Imitates the startup code of the game. This makes it possible to test the launcher and DLL without WoW.exe.
//
// The result of the test is written to result.txt, which contains "OK" or a list of problems.

#include <windows.h>
#include <mmsystem.h>
#include <shlwapi.h>
#include <intrin.h>

#include "version.h"

// Variables with the same purpose as in the game (see VF_ADDRESSES)
void* g_timeManager;
DWORD g_useTSC;
LONGLONG g_timerTicksPerSecond = 1000000000;
double g_timerToMilliseconds = 1.0;
double g_timerOffset = 0.0;
LONGLONG g_cpuFrequency;

// Results of CheckProcessors, and the longest time it has requested from Sleep
#define PROCESSOR_COUNT 4
volatile BYTE g_apicIds[PROCESSOR_COUNT];
DWORD g_longestSleep;

// Set if one of the original functions was called, which means that it wasn't replaced
volatile BOOL g_originalTimeKeeperCalled;
volatile BOOL g_originalFrequencyCalled;

DWORD WINAPI TimeKeeper(LPVOID lpParameter);
LONGLONG GetCPUFrequency(void);
void CheckProcessors(void);
extern BYTE SleepBeforeCheck[];
extern BYTE SleepDuringCheck[];
DWORD OsGetAsyncTimeMs(void);

// Contains the instructions that are matched by the signatures in memory.c
__asm__(
	".text\n"

	".globl _TimeKeeper@4\n"
	"_TimeKeeper@4:\n"
	"	movl _g_timeManager, %ecx\n"
	"	call _OriginalTimeKeeper\n"
	"	pushl %esi\n"
	"	.byte 0x8D, 0x64, 0x24, 0x00\n" // lea esp, [esp]
	"	xorl %eax, %eax\n"
	"	popl %esi\n"
	"	ret $4\n"

	".globl _GetCPUFrequency\n"
	"_GetCPUFrequency:\n"
	"	call _OriginalQueryFrequency\n"
	"	testl %eax, %eax\n"
	"	jz 1f\n"
	"	movl _g_cpuFrequency, %eax\n"
	"	movl _g_cpuFrequency+4, %edx\n"
	"	ret\n"
	"1:	xorl %edx, %edx\n"
	"	ret\n"

	".globl _CheckProcessors\n"
	".globl _SleepBeforeCheck\n"
	".globl _SleepDuringCheck\n"
	"_CheckProcessors:\n"
	"	pushl %ebx\n"
	"	pushl %esi\n"
	"	pushl %edi\n"
	"	movl $_SleepAndRecord@4, %ebx\n"
	"	xorl %esi, %esi\n"
	"1:	movb $0xff, _g_apicIds(%esi)\n"
	"	pushl %esi\n"
	"	call _CreateProcessorThread@4\n"
	"	movl %eax, %edi\n"
	"_SleepBeforeCheck:\n"
	"	pushl $10\n"
	"	call *%ebx\n"
#ifdef OLD_CLIENT
	"	nop\n" // The signature doesn't match
#endif
	"	pushl %edi\n"
	"	call *__imp__ResumeThread@4\n"
	"	cmpb $0xff, _g_apicIds(%esi)\n"
	"	jne 3f\n"
	"_SleepDuringCheck:\n"
	"2:	pushl $10\n"
	"	call *%ebx\n"
	"	cmpb $0xff, _g_apicIds(%esi)\n"
	"	je 2b\n"
	"3:	pushl %edi\n"
	"	call *__imp__CloseHandle@4\n"
	"	incl %esi\n"
	"	cmpl $4, %esi\n" // PROCESSOR_COUNT
	"	jl 1b\n"
	"	popl %edi\n"
	"	popl %esi\n"
	"	popl %ebx\n"
	"	ret\n"

	".globl _OsGetAsyncTimeMs\n"
	"_OsGetAsyncTimeMs:\n"
	"	pushl %ebp\n"
	"	movl %esp, %ebp\n"
	"	subl $8, %esp\n"
	"	call _OsGetAsyncTime\n"
	"	movl %eax, -8(%ebp)\n"
	"	movl %edx, -4(%ebp)\n"
	"	fildll -8(%ebp)\n"
	"	fmull _g_timerToMilliseconds\n"
	"	faddl _g_timerOffset\n"
	"	call _FloatToInt\n"
	"	.byte 0x8B, 0xE5\n" // mov esp, ebp
	"	popl %ebp\n"
	"	ret\n"

	"_FloatToInt:\n"
	"	subl $8, %esp\n"
	"	fistpll (%esp)\n"
	"	popl %eax\n"
	"	popl %edx\n"
	"	ret\n"

	// The following code only exists to be found
	"	movl _g_useTSC, %eax\n"
	"	testl %eax, %eax\n"
	"	movl %eax, -0x2c(%ebp)\n"
	"	jnz 1f\n"
	"1:	ret\n"

	"	movl _g_timerTicksPerSecond, %edx\n"
	"	movl $0xffffffff, -4(%ebp)\n"
	"	movl %eax, -0x1c(%ebp)\n"
	"	movl %esi, -0x18(%ebp)\n"
	"	ret\n"

	"	fmull _g_timerToMilliseconds\n"
	"	faddl _g_timerOffset\n"
	"	fldl -0x10(%ebp)\n"
	"	ret\n"
);

__attribute__((used)) void OriginalTimeKeeper(void) {
	g_originalTimeKeeperCalled = TRUE;
}

__attribute__((used)) DWORD OriginalQueryFrequency(void) {
	g_originalFrequencyCalled = TRUE;
	return 0;
}

static DWORD WINAPI ProcessorThread(LPVOID pIndex) {
	// Not finished immediately, so that the game has to wait
	Sleep(2);
	g_apicIds[(INT_PTR)pIndex] = (BYTE)(INT_PTR)pIndex;
	return 0;
}

__attribute__((used)) HANDLE WINAPI CreateProcessorThread(int index) {
	return CreateThread(NULL, 0, ProcessorThread, (LPVOID)(INT_PTR)index, CREATE_SUSPENDED, NULL);
}

__attribute__((used)) VOID WINAPI SleepAndRecord(DWORD milliseconds) {
	g_longestSleep = max(g_longestSleep, milliseconds);
	Sleep(milliseconds);
}

__attribute__((used)) LONGLONG OsGetAsyncTime(void) {
	return g_useTSC ? (LONGLONG)__rdtsc() : (LONGLONG)GetTickCount();
}

static WCHAR g_result[4096];

#define CHECK(condition) \
	do { \
		if(!(condition)) { \
			StrCatBuff(g_result, L"Failed: " L###condition L"\r\n", ARRAYSIZE(g_result)); \
		} \
	} while(0)

static double MeasureSleep(void) {
	LARGE_INTEGER frequency, start, end;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&start);
	for(int i = 0; i < 20; i++) {
		Sleep(1);
	}
	QueryPerformanceCounter(&end);
	return (double)(end.QuadPart - start.QuadPart) * 1000.0 / (double)frequency.QuadPart / 20;
}

static void CheckTimer(LONGLONG returnedFrequency) {
	CHECK(g_useTSC == 1);
	CHECK(returnedFrequency == g_timerTicksPerSecond);
	CHECK(g_timerToMilliseconds == 1000.0 / (double)g_timerTicksPerSecond);

	// The frequency should match the performance counter
	LARGE_INTEGER qpcFrequency, qpcStart, qpcEnd;
	QueryPerformanceFrequency(&qpcFrequency);
	QueryPerformanceCounter(&qpcStart);
	LONGLONG tscStart = (LONGLONG)__rdtsc();
	Sleep(200);
	QueryPerformanceCounter(&qpcEnd);
	LONGLONG tscEnd = (LONGLONG)__rdtsc();
	double expected = (double)(tscEnd - tscStart) * (double)qpcFrequency.QuadPart / (double)(qpcEnd.QuadPart - qpcStart.QuadPart);
	double ppm = ((double)g_timerTicksPerSecond / expected - 1.0) * 1000000.0;
	CHECK(ppm > -100.0 && ppm < 100.0);

	// The time should continue from GetTickCount, which is only updated every 15.6 ms
	int difference = (int)(OsGetAsyncTimeMs() - GetTickCount());
	CHECK(difference >= -17 && difference <= 17);
}

static void CheckProcess(void) {
	typedef BOOL (WINAPI *PGET_PROCESS_INFORMATION)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
	PGET_PROCESS_INFORMATION pGetProcessInformation =
		(PGET_PROCESS_INFORMATION)GetProcAddress(GetModuleHandle(L"kernel32"), "GetProcessInformation");

	// Power throttling must be turned off for both features (only one of them exists in Windows 10)
	PROCESS_POWER_THROTTLING_STATE throttling = {0};
	throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	if(pGetProcessInformation &&
		pGetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling))) {
		ULONG windows11 = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
		CHECK(throttling.ControlMask == windows11 || throttling.ControlMask == PROCESS_POWER_THROTTLING_EXECUTION_SPEED);
		CHECK(throttling.StateMask == 0);
	}

	// Available since Windows 10 1703
	typedef DPI_AWARENESS_CONTEXT (WINAPI *PGET_DPI_CONTEXT)(void);
	typedef BOOL (WINAPI *PARE_DPI_CONTEXTS_EQUAL)(DPI_AWARENESS_CONTEXT, DPI_AWARENESS_CONTEXT);
	HMODULE hUser32 = GetModuleHandle(L"user32");
	PGET_DPI_CONTEXT pGetContext = (PGET_DPI_CONTEXT)GetProcAddress(hUser32, "GetThreadDpiAwarenessContext");
	PARE_DPI_CONTEXTS_EQUAL pAreEqual = (PARE_DPI_CONTEXTS_EQUAL)GetProcAddress(hUser32, "AreDpiAwarenessContextsEqual");
	if(pGetContext && pAreEqual) {
		CHECK(pAreEqual(pGetContext(), DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2));
	}

	// The timer resolution should be high and stay that way if it's changed by a mod
	CHECK(MeasureSleep() < 8.0);
	timeBeginPeriod(1);
	timeEndPeriod(1);
	CHECK(MeasureSleep() < 8.0);
}

static void CheckMod(void) {
	HMODULE hMod = GetModuleHandle(L"testmod.dll");
	if(hMod) {
		DWORD* pLoadCalls = (DWORD*)GetProcAddress(hMod, "g_loadCalls");
		DWORD* pLoadThread = (DWORD*)GetProcAddress(hMod, "g_loadThread");
		CHECK(pLoadCalls && *pLoadCalls == 1);
		CHECK(pLoadThread && *pLoadThread == GetCurrentThreadId());

		LPCWSTR pVersion = (LPCWSTR)GetProcAddress(hMod, "g_vanillaFixesVersion");
		CHECK(pVersion && !lstrcmp(pVersion, TEXT(VF_VERSION_STRING)));
	}
}

// Check if the first instructions are the same as above
static BOOL IsTimeKeeperRestored(void) {
	PBYTE pCode = (PBYTE)TimeKeeper;
	return pCode[0] == 0x8B && pCode[1] == 0x0D && *(PVOID*)(pCode + 2) == &g_timeManager;
}

static BOOL IsGetCPUFrequencyRestored(void) {
	PBYTE pCode = (PBYTE)GetCPUFrequency;
	return pCode[0] == 0xE8 && pCode + 5 + *(LONG*)(pCode + 1) == (PBYTE)OriginalQueryFrequency;
}

static BOOL IsCheckProcessorsRestored(void) {
	return SleepBeforeCheck[0] == 0x6A && SleepBeforeCheck[1] == 10 && SleepDuringCheck[0] == 0x6A && SleepDuringCheck[1] == 10;
}

static VOID CALLBACK ResumeTimeKeeper(PVOID pThread, BOOLEAN timerFired) {
	ResumeThread((HANDLE)pThread);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pArgs, int nCmdShow) {
	// The main thread can arrive at GetCPUFrequency before the TimeKeeper thread has started
	BOOL slowTimeKeeper = StrStr(GetCommandLine(), L"-slowtimekeeper") != NULL;
	// Another mod can prevent the TimeKeeper thread from starting
	BOOL blockedTimeKeeper = StrStr(GetCommandLine(), L"-blockedtimekeeper") != NULL;

	DWORD timeBefore = OsGetAsyncTimeMs();

	// Same order as in the game: Create OsTimeManager (including the thread), then get the CPU frequency
	static DWORD timeManager;
	g_timeManager = &timeManager;
	CheckProcessors();
	HANDLE hTimeKeeper = CreateThread(NULL, 0, TimeKeeper, NULL,
		slowTimeKeeper || blockedTimeKeeper ? CREATE_SUSPENDED : 0, NULL);
	if(slowTimeKeeper) {
		// Resume the thread when the main thread is already waiting
		HANDLE hTimer;
		CreateTimerQueueTimer(&hTimer, NULL, ResumeTimeKeeper, hTimeKeeper, 150, 0, WT_EXECUTEONLYONCE);
	}

	LONGLONG frequency = GetCPUFrequency();

	if(blockedTimeKeeper) {
		// VfPatcher.dll must not wait forever. It has to stay in memory, because the thread can still arrive there.
		CHECK(GetModuleHandle(L"VfPatcher.dll"));
		CHECK(!IsTimeKeeperRestored());
		ResumeThread(hTimeKeeper);
		CHECK(WaitForSingleObject(hTimeKeeper, 5000) == WAIT_OBJECT_0);
	}
	else {
		// VfPatcher.dll must have unloaded itself at this point
		CHECK(!GetModuleHandle(L"VfPatcher.dll"));
		CHECK(IsTimeKeeperRestored());
		CHECK(WaitForSingleObject(hTimeKeeper, 0) == WAIT_OBJECT_0);
	}
	CHECK(IsGetCPUFrequencyRestored());
	CHECK(IsCheckProcessorsRestored());
	CHECK(!g_originalTimeKeeperCalled);
	CHECK(!g_originalFrequencyCalled);

	// CheckProcessors must do everything it normally does. Only the waiting time is different, if the signature was found.
	for(int i = 0; i < PROCESSOR_COUNT; i++) {
		CHECK(g_apicIds[i] == i);
	}
#ifdef OLD_CLIENT
	CHECK(g_longestSleep == 10);
#else
	CHECK(g_longestSleep == 1);
#endif
	CHECK((int)(OsGetAsyncTimeMs() - timeBefore) >= 0);
	CheckMod();

	// The version of VanillaFixes must be available for as long as the game is running
	WCHAR version[16] = L"";
	GetEnvironmentVariable(L"VANILLAFIXES_VERSION", version, ARRAYSIZE(version));
	CHECK(!lstrcmp(version, TEXT(VF_VERSION_STRING)));

	if(!StrStr(GetCommandLine(), L"-quick")) {
		CheckTimer(frequency);
		CheckProcess();
	}

	// The real game needs some time before it starts to use DXVK
	if(StrStr(GetCommandLine(), L"-slowstart")) {
		Sleep(1000);
	}

	// Report the command line and current directory
	WCHAR directory[MAX_PATH];
	GetCurrentDirectory(MAX_PATH, directory);
	if(!*g_result) {
		StrCatBuff(g_result, L"OK\r\n", ARRAYSIZE(g_result));
	}
	StrCatBuff(g_result, PathGetArgs(GetCommandLine()), ARRAYSIZE(g_result));
	StrCatBuff(g_result, L"\r\n", ARRAYSIZE(g_result));
	StrCatBuff(g_result, directory, ARRAYSIZE(g_result));

	// The file must be complete when it appears
	HANDLE hResult = CreateFile(L"result.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	DWORD written;
	WriteFile(hResult, g_result, lstrlen(g_result) * sizeof(WCHAR), &written, NULL);
	CloseHandle(hResult);
	MoveFileEx(L"result.tmp", L"result.txt", MOVEFILE_REPLACE_EXISTING);

	return 0;
}
