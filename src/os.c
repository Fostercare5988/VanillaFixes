#include <windows.h>
#include <mmsystem.h>
#include <shlwapi.h>
#include <stdarg.h>

#include "os.h"

int MessageBoxF(UINT type, LPCWSTR pFormat, ...) {
	// Large enough for a long list of DLLs
	static WCHAR message[4096];

	va_list args;
	va_start(args, pFormat);
	wvnsprintf(message, ARRAYSIZE(message), pFormat, args);
	va_end(args);

	return MessageBox(NULL, message, L"VanillaFixes", type | MB_SETFOREGROUND);
}

void DebugOutputF(LPCWSTR pFormat, ...) {
	WCHAR message[512];
	lstrcpy(message, L"VanillaFixes: ");
	int prefix = lstrlen(message);

	va_list args;
	va_start(args, pFormat);
	wvnsprintf(message + prefix, ARRAYSIZE(message) - prefix, pFormat, args);
	va_end(args);

	OutputDebugString(message);
}

BOOL IsFile(LPCWSTR pPath) {
	// All bits are set in INVALID_FILE_ATTRIBUTES, including FILE_ATTRIBUTE_DIRECTORY
	return !(GetFileAttributes(pPath) & FILE_ATTRIBUTE_DIRECTORY);
}

typedef BOOL (WINAPI *PSET_PROCESS_DPI_AWARENESS_CONTEXT)(DPI_AWARENESS_CONTEXT);

void EnableDPIAwareness(void) {
	// Available since Windows 10 1703
	PSET_PROCESS_DPI_AWARENESS_CONTEXT pSetProcessDpiAwarenessContext =
		(PSET_PROCESS_DPI_AWARENESS_CONTEXT)GetProcAddress(GetModuleHandle(L"user32"), "SetProcessDpiAwarenessContext");

	if(!pSetProcessDpiAwarenessContext || !pSetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
		// Has no effect if the DPI awareness was already set by something else
		SetProcessDPIAware();
	}
}

// Exported by ntdll.dll but not declared in the Windows SDK
NTSYSAPI LONG NTAPI NtSetTimerResolution(ULONG desiredResolution, BOOLEAN setResolution, PULONG pCurrentResolution);

void IncreaseTimerResolution(void) {
	// There is only one timer resolution per process. When another mod is done with timeBeginPeriod and calls timeEndPeriod,
	// the resolution would return to 15.6 ms for everyone. This is prevented by having a request that never ends.
	timeBeginPeriod(1);

	// timeBeginPeriod is limited to 1 ms, but this function will accept 0.5 ms (in units of 100 ns)
	ULONG currentResolution;
	NtSetTimerResolution(5000, TRUE, &currentResolution);
}

typedef BOOL (WINAPI *PSET_PROCESS_INFORMATION)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);

void DisablePowerThrottling(void) {
	// Available since Windows 8
	PSET_PROCESS_INFORMATION pSetProcessInformation =
		(PSET_PROCESS_INFORMATION)GetProcAddress(GetModuleHandle(L"kernel32"), "SetProcessInformation");
	if(!pSetProcessInformation) {
		return;
	}

	// Take control of both features and turn them off. This must be a single call, because each call replaces the previous one.
	PROCESS_POWER_THROTTLING_STATE state = {0};
	state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
	state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;

	if(!pSetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state))) {
		// Windows 10 always respects the timer resolution and doesn't know about the second feature
		state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
		pSetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
	}
}
