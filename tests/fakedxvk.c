// A d3d9.dll that behaves like DXVK on different systems, depending on the VF_TEST_DXVK environment variable

#include <windows.h>
#include <d3d9.h>
#include <stdlib.h>

static WCHAR g_behavior[16];

static UINT WINAPI GetAdapterCount(IDirect3D9* pThis) {
	return lstrcmp(g_behavior, L"noadapters") ? 1 : 0;
}

// Exported automatically by MinGW
IDirect3D9* WINAPI Direct3DCreate9(UINT version) {
	static IDirect3D9Vtbl vtbl;
	static IDirect3D9 d3d9 = { &vtbl };
	vtbl.GetAdapterCount = GetAdapterCount;

	// The game only waits 3 seconds for the result
	GetEnvironmentVariable(L"VF_TEST_DXVK", g_behavior, ARRAYSIZE(g_behavior));
	if(!lstrcmp(g_behavior, L"slow")) {
		Sleep(5000);
	}
	if(!lstrcmp(g_behavior, L"slownull")) {
		Sleep(3500);
		return NULL;
	}
	if(!lstrcmp(g_behavior, L"hang")) {
		Sleep(INFINITE);
	}
	if(!lstrcmp(g_behavior, L"null")) {
		return NULL;
	}
	if(!lstrcmp(g_behavior, L"crash")) {
		*(volatile int*)NULL = 0;
	}
	if(!lstrcmp(g_behavior, L"abort")) {
		abort();
	}
	return &d3d9;
}

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD reason, LPVOID pReserved) {
	// Some drivers and overlays crash when they are unloaded, even though everything else works
	if(reason == DLL_PROCESS_DETACH && !lstrcmp(g_behavior, L"badexit")) {
		*(volatile int*)NULL = 0;
	}
	return TRUE;
}
