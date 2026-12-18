#include <windows.h>
#include <shlwapi.h>

#ifdef _MSC_VER
#include <intrin.h>
#else
#include <cpuid.h>
#endif

#include "loader.h"
#include "os.h"

#include "cmdline.h"
#include "selftest.h"

// How long a DLL may need to load. Antivirus software can slow this down a lot.
#define LOAD_TIMEOUT_MS 30000

// How long the game waits for the DXVK self-test, and how long the launcher continues to wait after that (while the game is
// already running). The self-test normally takes 0.1 s, or a few seconds if the driver has to be read from a slow hard disk.
#define SELFTEST_TIMEOUT_MS 3000
#define SELFTEST_BACKGROUND_TIMEOUT_MS 7000

// Check if the timestamp counter runs at the same speed all the time
static BOOL HasInvariantTSC(void) {
	unsigned int cpuInfo[4] = {0};
#ifdef _MSC_VER
	__cpuid((int*)cpuInfo, 0x80000000);
	if(cpuInfo[0] < 0x80000007) {
		return FALSE;
	}
	__cpuid((int*)cpuInfo, 0x80000007);
#else
	__get_cpuid(0x80000007, &cpuInfo[0], &cpuInfo[1], &cpuInfo[2], &cpuInfo[3]);
#endif
	return (cpuInfo[3] & (1 << 8)) != 0;
}

// Show a reminder if the list of DLLs has changed since the last launch. Returns FALSE if the user doesn't agree.
static BOOL ConfirmDLLs(const VF_DLL_LIST* pList) {
	if(LoaderIsListSaved(pList)) {
		return TRUE;
	}

	if(pList->count > 0) {
		LPWSTR pText = LoaderListText(pList, FALSE);
		int button = MessageBoxF(MB_OKCANCEL | MB_ICONEXCLAMATION,
			L"VanillaFixes will load additional DLLs listed in dlls.txt or dlls_extra.txt:\r\n"
			L"%ls\r\n\r\n"
			L"If you don't agree, press Cancel. "
			L"This reminder will be shown when the list of files has changed.",
			pText);
		LocalFree(pText);

		if(button != IDOK) {
			return FALSE;
		}
	}

	LoaderSaveList(pList);
	return TRUE;
}

// Load a DLL into the game process. If this fails, the game is terminated and an error message with a solution is shown.
static BOOL RemoteLoadLibrary(HANDLE hProcess, LPCWSTR pDllPath, LPCWSTR pSolution) {
	// kernel32.dll always has the same address in every process
	LPTHREAD_START_ROUTINE pLoadLibrary =
		(LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandle(L"kernel32"), "LoadLibraryW");
	SIZE_T pathSize = (lstrlen(pDllPath) + 1) * sizeof(WCHAR);
	DWORD start = GetTickCount();

	// Copy the path to the game process and create a thread that calls LoadLibraryW
	HANDLE hThread = NULL;
	LPVOID pRemotePath = VirtualAllocEx(hProcess, NULL, pathSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if(pRemotePath && WriteProcessMemory(hProcess, pRemotePath, pDllPath, pathSize, NULL)) {
		hThread = CreateRemoteThread(hProcess, NULL, 0, pLoadLibrary, pRemotePath, 0, NULL);
	}
	if(!hThread) {
		DWORD error = GetLastError();
		TerminateProcess(hProcess, 1);
		MessageBoxF(MB_ICONERROR,
			L"%ls could not be loaded because access to the game was denied (error %lu).\r\n\r\n"
			L"This issue can be caused by antivirus software.",
			PathFindFileName(pDllPath), error);
		return FALSE;
	}

	// The exit code of the thread is the value returned by LoadLibraryW, which is zero if the DLL could not be loaded
	DWORD hModule = 0;
	BOOL finished = (WaitForSingleObject(hThread, LOAD_TIMEOUT_MS) == WAIT_OBJECT_0);
	if(finished) {
		GetExitCodeThread(hThread, &hModule);
		VirtualFreeEx(hProcess, pRemotePath, 0, MEM_RELEASE);
	}
	CloseHandle(hThread);

	if(!finished) {
		TerminateProcess(hProcess, 1);
		MessageBoxF(MB_ICONERROR,
			L"%ls took too long to load.\r\n\r\n"
			L"Start the game again. If this keeps happening, it can be caused by antivirus software or by the file itself. "
			L"If it's a mod, remove it from dlls.txt and dlls_extra.txt to start the game without it.",
			PathFindFileName(pDllPath));
		return FALSE;
	}
	if(!hModule) {
		TerminateProcess(hProcess, 1);
		MessageBoxF(MB_ICONERROR, L"%ls could not be loaded.\r\n\r\n%ls", PathFindFileName(pDllPath), pSolution);
		return FALSE;
	}

	DebugOutputF(L"%ls: Loaded in %lu ms", PathFindFileName(pDllPath), GetTickCount() - start);
	return TRUE;
}

// Create the game process and load all DLLs. The game doesn't start to run until ResumeThread is called.
static BOOL CreateGame(LPCWSTR pGamePath, LPWSTR pCmdLine, LPCWSTR pDirectory, LPCWSTR pPatcherPath, const VF_DLL_LIST* pList,
	PROCESS_INFORMATION* pGame) {
	STARTUPINFO launcherInfo;
	STARTUPINFO startupInfo = {0};

	// Pass shortcut properties (such as "Run: Maximized") to the game
	GetStartupInfo(&launcherInfo);
	startupInfo.cb = sizeof(startupInfo);
	startupInfo.dwFlags = launcherInfo.dwFlags & STARTF_USESHOWWINDOW;
	startupInfo.wShowWindow = launcherInfo.wShowWindow;

	if(!CreateProcess(pGamePath, pCmdLine, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, pDirectory, &startupInfo, pGame)) {
		DWORD code = GetLastError();
		WCHAR error[256];
		error[0] = L'\0';
		FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, error, ARRAYSIZE(error), NULL);
		MessageBoxF(MB_ICONERROR,
			L"%ls could not be started (error %lu): %ls\r\n"
			L"This issue can occur if you have enabled compatibility mode or \"Run as administrator\" for this file.",
			PathFindFileName(pGamePath), code, error);
		return FALSE;
	}

	// Load the VanillaFixes DLL first (init is done in DLL_PROCESS_ATTACH)
	BOOL success = RemoteLoadLibrary(pGame->hProcess, pPatcherPath,
		L"Make sure you have a compatible game client (1.6.1-1.12.1).");

	// Load mods in the order of the list (init is done in DLL_PROCESS_ATTACH or by exporting a Load function)
	for(int i = 0; success && pList && i < pList->count; i++) {
		success = RemoteLoadLibrary(pGame->hProcess, pList->paths[i],
			L"The file may be damaged, made for another version of the game, or need something that is not installed (such as "
			L"the x86 version of the Visual C++ Redistributable). Remove it from dlls.txt and dlls_extra.txt to start the game without it.");
	}

	return success;
}

// Tell the user that DXVK doesn't work. The only solution may be to use the version of Direct3D included with Windows.
// The game must be suspended, so that it can't crash until the user has made a decision.
static void HandleFailedSelfTest(DWORD result, const PROCESS_INFORMATION* pGame, LPCWSTR pLauncherPath, LPCWSTR pGameDirectory) {
	LPCWSTR pReason = L"DXVK has crashed";
	switch(result) {
		case VF_SELFTEST_D3D9_NOT_LOADED: pReason = L"d3d9.dll could not be loaded"; break;
		case VF_SELFTEST_D3DCREATE9_NOT_FOUND: pReason = L"Direct3DCreate9 was not found in d3d9.dll"; break;
		case VF_SELFTEST_D3DCREATE9_FAILED: pReason = L"Direct3DCreate9 failed"; break;
		case VF_SELFTEST_NO_ADAPTERS: pReason = L"No graphics adapters were found"; break;
	}

	// The default is to continue, because there are systems where the game works even though the self-test has failed
	int button = MessageBoxF(MB_YESNO | MB_DEFBUTTON2 | MB_ICONERROR | MB_TOPMOST,
		L"DXVK self-test failed (%ls, 0x%lX). The game will probably crash if you continue.\r\n\r\n"
		L"This is likely caused by missing Vulkan 1.3 support. Try updating your drivers to the latest version. "
		L"The DXVK log file \"VanillaFixes_d3d9.log\" may have more information.\r\n\r\n"
		L"If you have an older GPU (R9 200/300, GTX 700), you can use VanillaFixes without DXVK. "
		L"Do you want to start the game without it? This will rename \"d3d9.dll\" to \"d3d9.dll.disabled\".",
		pReason, result);
	if(button != IDYES) {
		ResumeThread(pGame->hThread);
		return;
	}

	// DXVK could already be loaded by the game, so it's not possible to continue with the same process
	TerminateProcess(pGame->hProcess, 1);
	WaitForSingleObject(pGame->hProcess, 5000);

	WCHAR oldPath[MAX_PATH];
	WCHAR newPath[MAX_PATH];
	if(!PathCombine(oldPath, pGameDirectory, L"d3d9.dll") ||
		!PathCombine(newPath, pGameDirectory, L"d3d9.dll.disabled") ||
		!MoveFileEx(oldPath, newPath, MOVEFILE_REPLACE_EXISTING)) {
		MessageBoxF(MB_ICONERROR, L"\"d3d9.dll\" could not be renamed (error %lu).", GetLastError());
		return;
	}

	// Start over with the same arguments
	STARTUPINFO startupInfo;
	PROCESS_INFORMATION processInfo;
	GetStartupInfo(&startupInfo);
	CreateProcess(pLauncherPath, GetCommandLine(), NULL, NULL, FALSE, 0, NULL, NULL, &startupInfo, &processInfo);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pArgs, int nCmdShow) {
	LPCWSTR pCmdLine = GetCommandLine();
	if(StrCmpI(PathGetArgs(pCmdLine), VF_SELFTEST_ARG) == 0) {
		SelfTestMain();
	}

	if(!HasInvariantTSC()) {
		MessageBoxF(MB_ICONERROR,
			L"Your processor does not support the \"Invariant TSC\" feature.\r\n\r\n"
			L"VanillaFixes can only work reliably on modern (2007+) Intel and AMD processors.");
		return 1;
	}

	WCHAR launcherPath[MAX_PATH];
	WCHAR launcherDirectory[MAX_PATH];
	WCHAR patcherPath[MAX_PATH];
	WCHAR gamePath[MAX_PATH];
	WCHAR gameDirectory[MAX_PATH];

	if(GetModuleFileName(NULL, launcherPath, MAX_PATH) >= MAX_PATH) {
		MessageBoxF(MB_ICONERROR, L"The path of the game directory is too long.");
		return 1;
	}
	lstrcpy(launcherDirectory, launcherPath);
	PathRemoveFileSpec(launcherDirectory);
	PathCombine(patcherPath, launcherDirectory, L"VfPatcher.dll");
	PathCombine(gamePath, launcherDirectory, L"WoW.exe");

	LPWSTR pGameCmdLine = CmdLineParse(pCmdLine, launcherPath, gamePath);
	lstrcpy(gameDirectory, gamePath);
	PathRemoveFileSpec(gameDirectory);

	// Check if the necessary files exist
	if(!IsFile(gamePath)) {
		MessageBoxF(MB_ICONERROR, L"%ls not found. Extract VanillaFixes into the same directory as the game.", gamePath);
		return 1;
	}
	if(!IsFile(patcherPath)) {
		MessageBoxF(MB_ICONERROR, L"VfPatcher.dll not found. Extract all files into the game directory.");
		return 1;
	}
	// This happens if someone has renamed VanillaFixes.exe to WoW.exe
	if(StrCmpI(gamePath, launcherPath) == 0) {
		MessageBoxF(MB_ICONERROR, L"%ls is the VanillaFixes launcher and not the game.", gamePath);
		return 1;
	}

	// Check to see if additional DLLs should be loaded
	PVF_DLL_LIST pList = LoaderReadList(launcherDirectory);
	if(!pList) {
		pList = LoaderReadList(gameDirectory);
	}
	if(pList && !ConfirmDLLs(pList)) {
		return 1;
	}

	// Run a DXVK self-test to inform the user of errors due to missing Vulkan support or missing drivers
	// This is done in the background while the DLLs are being loaded
	HANDLE hSelfTest = StartSelfTest(launcherPath, gameDirectory);

	PROCESS_INFORMATION game;
	if(!CreateGame(gamePath, pGameCmdLine, gameDirectory, patcherPath, pList, &game)) {
		return 1;
	}

	// The game must not use DXVK before the result is known, because it would crash if DXVK isn't working. There is usually
	// nothing to wait for, because the DLL needs some time to measure the timer frequency anyway.
	DWORD result = WaitForSelfTest(hSelfTest, SELFTEST_TIMEOUT_MS);
	if(result == VF_SELFTEST_RUNNING) {
		ResumeThread(game.hThread);
		result = WaitForSelfTest(hSelfTest, SELFTEST_BACKGROUND_TIMEOUT_MS);
		if(result == VF_SELFTEST_RUNNING) {
			// This doesn't mean that DXVK isn't working
			TerminateProcess(hSelfTest, VF_SELFTEST_SUCCESS);
			return 0;
		}
		SuspendThread(game.hThread);
	}

	if(result == VF_SELFTEST_SUCCESS) {
		ResumeThread(game.hThread);
	}
	else {
		HandleFailedSelfTest(result, &game, launcherPath, gameDirectory);
	}
	return 0;
}

#ifdef VF_NO_CRT_STARTUP
// Entry point that skips the startup code of the C runtime, which prepares features that are not used by VanillaFixes
void WINAPI VfEntryPoint(void) {
	ExitProcess(wWinMain(GetModuleHandle(NULL), NULL, NULL, SW_SHOWDEFAULT));
}
#endif
