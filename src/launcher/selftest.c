#include <windows.h>
#include <d3d9.h>
#include <shlwapi.h>

#include "os.h"
#include "selftest.h"

DWORD RunSelfTest(LPCWSTR pLauncherPath, LPCWSTR pGameDirectory) {
	// There is nothing to test if the version of Direct3D included with Windows is used
	WCHAR path[MAX_PATH];
	if(!PathCombine(path, pGameDirectory, L"d3d9.dll") || !IsFile(path)) {
		return VF_SELFTEST_SUCCESS;
	}

	WCHAR cmdLine[] = L"VanillaFixes.exe " VF_SELFTEST_ARG;
	STARTUPINFO startupInfo = {0};
	startupInfo.cb = sizeof(startupInfo);
	PROCESS_INFORMATION processInfo;

	// The new process will load d3d9.dll from the current directory
	if(!CreateProcess(pLauncherPath, cmdLine, NULL, NULL, FALSE, 0, NULL, pGameDirectory, &startupInfo, &processInfo)) {
		return VF_SELFTEST_SUCCESS;
	}

	// Ignore the result if the self-test takes too long, because this doesn't mean that DXVK isn't working
	DWORD result = VF_SELFTEST_SUCCESS;
	if(WaitForSingleObject(processInfo.hProcess, 10000) == WAIT_OBJECT_0) {
		GetExitCodeProcess(processInfo.hProcess, &result);
	}
	else {
		TerminateProcess(processInfo.hProcess, VF_SELFTEST_SUCCESS);
	}

	CloseHandle(processInfo.hThread);
	CloseHandle(processInfo.hProcess);

	DebugOutputF(L"Self-test result: 0x%lX", result);
	return result;
}

typedef LPDIRECT3D9 (WINAPI *PDIRECT3D_CREATE_9)(UINT);

static VF_SELFTEST_RESULT TestD3D9(void) {
	WCHAR path[MAX_PATH];
	GetFullPathName(L"d3d9.dll", MAX_PATH, path, NULL);

	// d3d9.dll exists but can't be loaded, probably because of missing vulkan-1.dll
	HMODULE hD3D9 = LoadLibrary(path);
	if(!hD3D9) {
		return VF_SELFTEST_D3D9_NOT_LOADED;
	}

	PDIRECT3D_CREATE_9 pDirect3DCreate9 = (PDIRECT3D_CREATE_9)GetProcAddress(hD3D9, "Direct3DCreate9");
	if(!pDirect3DCreate9) {
		return VF_SELFTEST_D3DCREATE9_NOT_FOUND;
	}

	// Direct3D init failed, probably because of missing Vulkan 1.3
	LPDIRECT3D9 pD3D9 = pDirect3DCreate9(D3D_SDK_VERSION);
	if(!pD3D9) {
		return VF_SELFTEST_D3DCREATE9_FAILED;
	}

	// DXVK is functional if one or more adapters were found
	return IDirect3D9_GetAdapterCount(pD3D9) > 0 ? VF_SELFTEST_SUCCESS : VF_SELFTEST_NO_ADAPTERS;
}

void SelfTestMain(void) {
	// Exit immediately after a crash instead of showing an error dialog
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

	// Don't bother to release anything. This would only take time, and a driver or overlay that crashes when it's unloaded
	// says nothing about the game.
	TerminateProcess(GetCurrentProcess(), TestD3D9());
}
