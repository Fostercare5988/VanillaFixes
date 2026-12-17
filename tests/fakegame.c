// Imitates the startup code of the game. This makes it possible to test the launcher and DLL without WoW.exe.
//
// The result of the test is written to result.txt, which contains "OK" or a list of problems.

#include <windows.h>
#include <mmsystem.h>
#include <shlwapi.h>
#include <intrin.h>

// Variables with the same purpose as in the game (see VF_ADDRESSES)
void* g_timeManager;
DWORD g_useTSC;
LONGLONG g_timerTicksPerSecond = 1000000000;
double g_timerToMilliseconds = 1.0;
double g_timerOffset = 0.0;
LONGLONG g_cpuFrequency;
int g_processorCount = 1;
BYTE g_apicIds[1];
char g_threadName[] = "";

// Set if original code was executed, which means that it wasn't replaced or skipped
volatile BOOL g_originalTimeKeeperCalled;
volatile BOOL g_originalFrequencyCalled;
volatile BOOL g_originalProcessorLoopCalled;

DWORD WINAPI TimeKeeper(LPVOID lpParameter);
LONGLONG GetCPUFrequency(void);
void CheckProcessors(void);
extern BYTE ProcessorLoop[];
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
	".globl _ProcessorLoop\n"
	"_CheckProcessors:\n"
	"	pushl %ebp\n"
	"	movl %esp, %ebp\n"
	"	subl $12, %esp\n"
	"	pushl %ebx\n"
	"	pushl %esi\n"
	"	xorl %esi, %esi\n"
	"	cmpl %esi, _g_processorCount\n"
	"_ProcessorLoop:\n"
	"	jle 1f\n"
#ifdef OLD_CLIENT
	"	nop\n" // The signature doesn't match
#endif
	"	movl __imp__Sleep@4, %ebx\n"
	"	pushl $_g_threadName\n"
	"	pushl $0\n"
	"	leal -12(%ebp), %eax\n"
	"	pushl %eax\n"
	"	pushl %esi\n"
	"	pushl $_TimeKeeper@4\n" // Any function will do
	"	movb $0xff, _g_apicIds(%esi)\n"
	"	call _OriginalProcessorLoop\n"
	"1:	leal -20(%ebp), %esp\n"
	"	popl %esi\n"
	"	popl %ebx\n"
	"	leave\n"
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

__attribute__((used)) void OriginalProcessorLoop(void) {
	g_originalProcessorLoopCalled = TRUE;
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

static BOOL IsProcessorLoopRestored(void) {
	return ProcessorLoop[0] == 0x7E;
}

static VOID CALLBACK ResumeTimeKeeper(PVOID pThread, BOOLEAN timerFired) {
	ResumeThread((HANDLE)pThread);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pArgs, int nCmdShow) {
	// The main thread can arrive at GetCPUFrequency before the TimeKeeper thread has started
	BOOL slowTimeKeeper = StrStr(GetCommandLine(), L"-slowtimekeeper") != NULL;

	DWORD timeBefore = OsGetAsyncTimeMs();

	// Same order as in the game: Create OsTimeManager (including the thread), then get the CPU frequency
	static DWORD timeManager;
	g_timeManager = &timeManager;
	CheckProcessors();
	HANDLE hTimeKeeper = CreateThread(NULL, 0, TimeKeeper, NULL, slowTimeKeeper ? CREATE_SUSPENDED : 0, NULL);
	if(slowTimeKeeper) {
		// Resume the thread when the main thread is already waiting
		HANDLE hTimer;
		CreateTimerQueueTimer(&hTimer, NULL, ResumeTimeKeeper, hTimeKeeper, 150, 0, WT_EXECUTEONLYONCE);
	}

	LONGLONG frequency = GetCPUFrequency();

	// VfPatcher.dll must have unloaded itself at this point
	CHECK(!GetModuleHandle(L"VfPatcher.dll"));
	CHECK(IsTimeKeeperRestored());
	CHECK(IsGetCPUFrequencyRestored());
	CHECK(IsProcessorLoopRestored());
	CHECK(WaitForSingleObject(hTimeKeeper, 0) == WAIT_OBJECT_0);
	CHECK(!g_originalTimeKeeperCalled);
	CHECK(!g_originalFrequencyCalled);
#ifdef OLD_CLIENT
	CHECK(g_originalProcessorLoopCalled);
#else
	CHECK(!g_originalProcessorLoopCalled);
#endif
	CHECK((int)(OsGetAsyncTimeMs() - timeBefore) >= 0);
	CheckMod();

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
