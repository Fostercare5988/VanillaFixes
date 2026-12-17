// A mod for the fake game, similar to nampower or SuperWoW

#include <windows.h>

__declspec(dllexport) DWORD g_loadCalls;
__declspec(dllexport) DWORD g_loadThread;
__declspec(dllexport) WCHAR g_vanillaFixesVersion[16];

__declspec(dllexport) DWORD Load(void) {
	g_loadCalls++;
	g_loadThread = GetCurrentThreadId();
	return 0;
}

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD reason, LPVOID pReserved) {
#if defined(BROKEN_MOD)
	return FALSE;
#elif defined(HANGING_MOD)
	Sleep(INFINITE);
	return TRUE;
#else
	if(reason == DLL_PROCESS_ATTACH) {
		// UnitXP does the same thing. It should have no effect, because VfPatcher.dll has already selected a better mode.
		SetProcessDPIAware();

		// Mods should be able to find out if VanillaFixes is active as soon as they are loaded
		GetEnvironmentVariable(L"VANILLAFIXES_VERSION", g_vanillaFixesVersion, ARRAYSIZE(g_vanillaFixesVersion));
	}
	return TRUE;
#endif
}
