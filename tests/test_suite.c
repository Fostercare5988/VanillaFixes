#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>

#include "dll/memory.h"
#include "dll/tsc.h"
#include "launcher/cmdline.h"
#include "loader.h"
#include "textfile.h"

// The same code as in VfPatcher.dll, but with a timestamp counter that gets faster all the time
static unsigned __int64 ReadUnreliableTSC(void) {
	static LARGE_INTEGER start;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if(!start.QuadPart) {
		start = now;
	}
	return (unsigned __int64)((now.QuadPart - start.QuadPart) * (now.QuadPart - start.QuadPart));
}
#define __rdtsc ReadUnreliableTSC
#define SampleTime SampleUnreliableTime
#define CalibrateTSC CalibrateUnreliableTSC
#include "dll/tsc.c"
#undef __rdtsc
#undef SampleTime
#undef CalibrateTSC

static int g_failures = 0;

#define CHECK(condition) \
	do { \
		if(!(condition)) { \
			wprintf(L"  FAIL (line %d): %hs\n", __LINE__, #condition); \
			g_failures++; \
		} \
	} while(0)

// Directory used for all tests
static WCHAR g_directory[MAX_PATH];

static LPWSTR TestPath(LPCWSTR pFileName) {
	// Allow multiple paths to be used at the same time
	static WCHAR paths[8][MAX_PATH];
	static int next = 0;
	next = (next + 1) % 8;
	PathCombine(paths[next], g_directory, pFileName);
	return paths[next];
}

static void WriteTestFile(LPCWSTR pFileName, LPCSTR pContent) {
	DWORD written;
	HANDLE hFile = CreateFile(TestPath(pFileName), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	WriteFile(hFile, pContent, lstrlenA(pContent), &written, NULL);
	CloseHandle(hFile);
}

static void DeleteTestDirectory(LPCWSTR pDirectory) {
	WCHAR path[MAX_PATH];
	WIN32_FIND_DATA file;
	PathCombine(path, pDirectory, L"*");
	HANDLE hFind = FindFirstFile(path, &file);

	for(BOOL found = (hFind != INVALID_HANDLE_VALUE); found; found = FindNextFile(hFind, &file)) {
		PathCombine(path, pDirectory, file.cFileName);
		if(!(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
			DeleteFile(path);
		}
		else if(StrCmp(file.cFileName, L".") != 0 && StrCmp(file.cFileName, L"..") != 0) {
			DeleteTestDirectory(path);
		}
	}

	FindClose(hFind);
	RemoveDirectory(pDirectory);
}

static void TestSignatures(void) {
	wprintf(L"Signature search\n");

	BYTE memory[32];
	memset(memory, 0xCC, sizeof(memory));
	PBYTE pEnd = memory + sizeof(memory);
	const WORD signature[] = { 0x8B, 0x0D, ANY, ANY, 0x56 };
	const BYTE code[] = { 0x8B, 0x0D, 0x12, 0x34, 0x56 };

	CHECK(FindSignature(memory, pEnd, signature, 5) == NULL);

	// At the end, at the start, and the first one if there is more than one
	memcpy(pEnd - 5, code, 5);
	CHECK(FindSignature(memory, pEnd, signature, 5) == pEnd - 5);
	memcpy(memory, code, 5);
	CHECK(FindSignature(memory, pEnd, signature, 5) == memory);

	// Must not read more than the available memory
	CHECK(FindSignature(pEnd - 5, pEnd - 1, signature, 5) == NULL);
	CHECK(FindSignature(pEnd, pEnd, signature, 5) == NULL);

	// A match that begins inside of a partial match
	const BYTE overlapping[] = { 0x8B, 0x8B, 0x0D, 0x00, 0x00, 0x56 };
	memset(memory, 0xCC, sizeof(memory));
	memcpy(memory + 10, overlapping, 6);
	CHECK(FindSignature(memory, pEnd, signature, 5) == memory + 11);
}

static void TestCalibration(void) {
	wprintf(L"Timer calibration\n");

	VF_TIME_SAMPLE start = SampleTime();

	// Wait if not enough time has passed
	LONGLONG first = CalibrateTSC(&start);
	VF_TIME_SAMPLE afterFirst = SampleTime();
	LARGE_INTEGER qpcFrequency;
	QueryPerformanceFrequency(&qpcFrequency);
	double waitMs = (double)(afterFirst.qpc - start.qpc) * 1000.0 / (double)qpcFrequency.QuadPart;
	CHECK(waitMs >= 100.0);

	// Return almost immediately if it has
	Sleep(900);
	VF_TIME_SAMPLE beforeSecond = SampleTime();
	LONGLONG second = CalibrateTSC(&start);
	VF_TIME_SAMPLE afterSecond = SampleTime();
	double secondMs = (double)(afterSecond.qpc - beforeSecond.qpc) * 1000.0 / (double)qpcFrequency.QuadPart;
	CHECK(secondMs < 40.0);

	double ppm = ((double)first / (double)second - 1.0) * 1000000.0;
	wprintf(L"  %I64d Hz after %.0f ms, %I64d Hz after 1 s (difference %.2f ppm)\n", first, waitMs, second, ppm);
	CHECK(ppm > -5.0 && ppm < 5.0);

	// Start over if the counter has jumped
	start = SampleTime();
	start.tsc += second;
	ppm = ((double)CalibrateTSC(&start) / (double)second - 1.0) * 1000000.0;
	wprintf(L"  Difference after a jump: %.2f ppm\n", ppm);
	CHECK(ppm > -5.0 && ppm < 5.0);

	// Don't return a wrong result if the counter can't be used
	start = SampleUnreliableTime();
	CHECK(CalibrateUnreliableTSC(&start) == 0);
}

static void TestList(void) {
	wprintf(L"dlls.txt\n");

	CHECK(LoaderReadList(g_directory) == NULL);

	CreateDirectory(TestPath(L"mods"), NULL);
	CreateDirectory(TestPath(L"directory.dll"), NULL);
	WriteTestFile(L"first.dll", "");
	WriteTestFile(L"second.dll", "");
	WriteTestFile(L"third file.dll", "");
	WriteTestFile(L"mods\\fourth.dll", "");
	WriteTestFile(L"dlls.txt",
		"\xEF\xBB\xBF" "first.dll\r\n"     // Byte order mark
		"# comment.dll\r\n"
		"\t # second.dll\r\n"
		"\r\n"
		"missing.dll\r\n"
		"directory.dll\r\n"
		"FIRST.dll\r\n"                    // Duplicate
		"  second.dll\t \n"                // Whitespace, LF only
		"\"third file.dll\"\r\n"           // Quotes
		"mods/../mods/./fourth.dll");      // No newline at the end of the file

	PVF_DLL_LIST pList = LoaderReadList(g_directory);
	CHECK(pList != NULL);
	if(!pList) {
		return;
	}
	CHECK(pList->count == 4);
	CHECK(StrCmp(pList->paths[0], TestPath(L"first.dll")) == 0);
	CHECK(StrCmp(pList->paths[1], TestPath(L"second.dll")) == 0);
	CHECK(StrCmp(pList->paths[2], TestPath(L"third file.dll")) == 0);
	CHECK(StrCmp(pList->paths[3], TestPath(L"mods\\fourth.dll")) == 0);

	LPWSTR pText = LoaderListText(pList, FALSE);
	CHECK(StrCmp(pText, L"first.dll\r\nsecond.dll\r\nthird file.dll\r\nmods\\fourth.dll") == 0);
	LocalFree(pText);

	// The list should be remembered, and changes should be detected
	CHECK(!LoaderIsListSaved(pList));
	LoaderSaveList(pList);
	CHECK(LoaderIsListSaved(pList));
	pList->count--;
	CHECK(!LoaderIsListSaved(pList));

	// Use the same format as older versions: UTF-8, one absolute path per line, no newline at the end of the file
	pList->count = 2;
	LoaderSaveList(pList);
	LPWSTR pSavedText = ReadTextFile(TestPath(L"dlls.txt.cache"));
	WCHAR expected[MAX_PATH * 2 + 3];
	wnsprintf(expected, ARRAYSIZE(expected), L"%ls\r\n%ls", TestPath(L"first.dll"), TestPath(L"second.dll"));
	CHECK(pSavedText && StrCmp(pSavedText, expected) == 0);
	LocalFree(pSavedText);

	// An empty list should remove the file
	pList->count = 0;
	LoaderSaveList(pList);
	CHECK(GetFileAttributes(TestPath(L"dlls.txt.cache")) == INVALID_FILE_ATTRIBUTES);
	LocalFree(pList);

	// Special characters and an empty file
	WriteTestFile(L"m\x00F6" L"d \x65E5\x672C.dll", "");
	WriteTestFile(L"dlls.txt", "m\xC3\xB6" "d \xE6\x97\xA5\xE6\x9C\xAC.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 1);
	if(pList) {
		LoaderSaveList(pList);
		CHECK(LoaderIsListSaved(pList));
		LocalFree(pList);
	}
	WriteTestFile(L"dlls.txt", "");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 0);
	LocalFree(pList);

	// dlls_extra.txt comes first, and a mod that is in both files is only loaded once
	WriteTestFile(L"dlls_extra.txt", "second.dll\r\nfirst.dll");
	WriteTestFile(L"dlls.txt", "first.dll\r\nsecond.dll\r\nthird file.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 3);
	if(pList) {
		pText = LoaderListText(pList, FALSE);
		CHECK(StrCmp(pText, L"second.dll\r\nfirst.dll\r\nthird file.dll") == 0);
		LocalFree(pText);
		LoaderSaveList(pList);
		LocalFree(pList);
	}

	// Nothing changes if another launcher removes these mods from dlls.txt
	WriteTestFile(L"dlls.txt", "third file.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && LoaderIsListSaved(pList));
	LocalFree(pList);

	// Another launcher can have its own copies of these mods in a different folder. They are not loaded, so nothing changes.
	WriteTestFile(L"mods\\first.dll", "");
	WriteTestFile(L"mods\\second.dll", "");
	WriteTestFile(L"dlls.txt", "mods\\FIRST.dll\r\nmods\\second.dll\r\nTHIRD file.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 3 && LoaderIsListSaved(pList));
	LocalFree(pList);

	// This is a different file, although the soft hyphen in its name can't be seen
	WriteTestFile(L"third\x00AD file.dll", "");
	WriteTestFile(L"dlls.txt", "third\xC2\xAD file.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 3 && !LoaderIsListSaved(pList));
	LocalFree(pList);
	WriteTestFile(L"dlls.txt", "third file.dll\r\nthird\xC2\xAD file.dll\r\n");
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 4);
	LocalFree(pList);

	// It also works without dlls.txt
	DeleteFile(TestPath(L"dlls.txt"));
	pList = LoaderReadList(g_directory);
	CHECK(pList && pList->count == 2);
	LocalFree(pList);
	DeleteFile(TestPath(L"dlls_extra.txt"));
	CHECK(LoaderReadList(g_directory) == NULL);
}

static void CheckCmdLine(LPCWSTR pArgs, LPCWSTR pExpectedGame, LPCWSTR pExpectedArgs) {
	WCHAR launcherPath[MAX_PATH], gamePath[MAX_PATH], cmdLine[1024], expected[1024];
	lstrcpy(launcherPath, TestPath(L"VanillaFixes.exe"));
	lstrcpy(gamePath, TestPath(L"WoW.exe"));
	wnsprintf(cmdLine, ARRAYSIZE(cmdLine), L"\"%ls\"%ls", launcherPath, pArgs);
	wnsprintf(expected, ARRAYSIZE(expected), L"\"%ls\"%ls", pExpectedGame, pExpectedArgs);

	LPWSTR pResult = CmdLineParse(cmdLine, launcherPath, gamePath);
	if(StrCmp(gamePath, pExpectedGame) != 0 || !pResult || StrCmp(pResult, expected) != 0) {
		wprintf(L"  FAIL: {%ls} was converted to {%ls}, expected {%ls}\n", pArgs, pResult, expected);
		g_failures++;
	}
	LocalFree(pResult);
}

static void TestCmdLine(void) {
	wprintf(L"Command line\n");

	WCHAR pDefault[MAX_PATH];
	lstrcpy(pDefault, TestPath(L"WoW.exe"));
	CheckCmdLine(L"", pDefault, L"");
	CheckCmdLine(L" ", pDefault, L"");

	// Arguments should not be changed
	CheckCmdLine(L" -opengl", pDefault, L" -opengl");
	CheckCmdLine(L" -a  \"b c\" -d=\"e f\" \"g\\\" ", pDefault, L" -a \"b c\" -d=\"e f\" \"g\\\"");
	CheckCmdLine(L" -path=WoW.exe.txt", pDefault, L" -path=WoW.exe.txt");

	// Relative paths start in the directory of the launcher if the file exists
	WriteTestFile(L"WoW tweaked.exe", "");
	WriteTestFile(L"mods\\WoW.exe", "");
	CheckCmdLine(L" \"WoW tweaked.exe\"", TestPath(L"WoW tweaked.exe"), L"");
	CheckCmdLine(L" -a \"WoW tweaked.EXE\" -b", TestPath(L"WoW tweaked.EXE"), L" -a -b");
	CheckCmdLine(L" mods/WoW.exe", TestPath(L"mods\\WoW.exe"), L"");
	CheckCmdLine(L" \"C:\\Other Games\\WoW.exe\" -b", L"C:\\Other Games\\WoW.exe", L" -b");

	// Otherwise they start in the current directory
	WCHAR path[MAX_PATH];
	GetFullPathName(L"missing.exe", MAX_PATH, path, NULL);
	CheckCmdLine(L" missing.exe", path, L"");

	// The launcher should never start itself
	WriteTestFile(L"VanillaFixes.exe", "");
	CheckCmdLine(L" VanillaFixes.exe -a", pDefault, L" -a");
	CheckCmdLine(L" Games\\VanillaFixes.exe -a", pDefault, L" -a");

	// Arguments that don't fit in MAX_PATH
	WCHAR longArg[600] = L" -";
	for(int i = 2; i < 590; i++) {
		longArg[i] = L'x';
	}
	lstrcpy(longArg + 590, L".exe");
	CheckCmdLine(longArg, pDefault, longArg);
}

static HANDLE StartLauncher(LPCWSTR pArgs) {
	WCHAR cmdLine[1024];
	wnsprintf(cmdLine, ARRAYSIZE(cmdLine), L"\"%ls\" %ls", TestPath(L"VanillaFixes.exe"), pArgs);
	STARTUPINFO startupInfo = {0};
	startupInfo.cb = sizeof(startupInfo);
	PROCESS_INFORMATION processInfo;

	DeleteFile(TestPath(L"result.txt"));
	if(!CreateProcess(NULL, cmdLine, NULL, NULL, FALSE, 0, NULL, NULL, &startupInfo, &processInfo)) {
		return NULL;
	}
	CloseHandle(processInfo.hThread);
	return processInfo.hProcess;
}

// Wait for the fake game to finish. The first line of the result is "OK" if there were no problems.
static BOOL WaitForGame(LPCWSTR pExpectedArgs) {
	HANDLE hFile = INVALID_HANDLE_VALUE;
	for(int i = 0; i < 1000 && hFile == INVALID_HANDLE_VALUE; i++) {
		Sleep(10);
		hFile = CreateFile(TestPath(L"result.txt"), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	}
	if(hFile == INVALID_HANDLE_VALUE) {
		wprintf(L"  FAIL: The game has crashed or did not start\n");
		g_failures++;
		return FALSE;
	}

	WCHAR result[4096] = L"";
	WCHAR expected[1024];
	DWORD size;
	ReadFile(hFile, result, sizeof(result) - sizeof(WCHAR), &size, NULL);
	CloseHandle(hFile);

	wnsprintf(expected, ARRAYSIZE(expected), L"OK\r\n%ls\r\n%ls", pExpectedArgs, g_directory);
	if(StrCmpI(result, expected) != 0) {
		wprintf(L"  FAIL: The game has reported:\n%ls\n", result);
		g_failures++;
		return FALSE;
	}
	return TRUE;
}

typedef struct {
	DWORD processId;
	HWND hWnd;
} DIALOG_SEARCH;

static BOOL CALLBACK FindDialogProc(HWND hWnd, LPARAM lParam) {
	DIALOG_SEARCH* pSearch = (DIALOG_SEARCH*)lParam;
	WCHAR className[16];
	DWORD processId;
	GetWindowThreadProcessId(hWnd, &processId);
	GetClassName(hWnd, className, ARRAYSIZE(className));
	if(processId == pSearch->processId && IsWindowVisible(hWnd) && StrCmp(className, L"#32770") == 0) {
		pSearch->hWnd = hWnd;
		return FALSE;
	}
	return TRUE;
}

// The OK button has this ID if there are no other buttons
#define ONLY_OK IDCANCEL

// Wait for a message box that contains the expected text and click a button
static void ClickDialog(HANDLE hLauncher, LPCWSTR pExpectedText, int button) {
	DIALOG_SEARCH search = { GetProcessId(hLauncher), NULL };
	for(int i = 0; i < 1000 && !search.hWnd && WaitForSingleObject(hLauncher, 10) == WAIT_TIMEOUT; i++) {
		EnumWindows(FindDialogProc, (LPARAM)&search);
	}
	if(!search.hWnd) {
		wprintf(L"  FAIL: No message box with \"%ls\"\n", pExpectedText);
		g_failures++;
		return;
	}

	WCHAR text[2048] = L"";
	GetDlgItemText(search.hWnd, 0xFFFF, text, ARRAYSIZE(text));
	if(!StrStr(text, pExpectedText)) {
		wprintf(L"  FAIL: \"%ls\" was not found in this message: %ls\n", pExpectedText, text);
		g_failures++;
	}

	PostMessage(search.hWnd, WM_COMMAND, button, 0);
	// Don't find the same message box again
	for(int i = 0; i < 500 && IsWindow(search.hWnd); i++) {
		Sleep(10);
	}
}

static void WaitForLauncher(HANDLE hLauncher, DWORD expectedExitCode) {
	DWORD exitCode = STILL_ACTIVE;
	if(WaitForSingleObject(hLauncher, 15000) == WAIT_TIMEOUT) {
		TerminateProcess(hLauncher, STILL_ACTIVE);
	}
	GetExitCodeProcess(hLauncher, &exitCode);
	CloseHandle(hLauncher);
	CHECK(exitCode == expectedExitCode);
}

static BOOL WasGameStarted(void) {
	Sleep(1000);
	return GetFileAttributes(TestPath(L"result.txt")) != INVALID_FILE_ATTRIBUTES;
}

static void TestLauncher(LPCWSTR pVanillaFixesDirectory, LPCWSTR pHelperDirectory) {
	LPCWSTR files[][2] = {
		{ pVanillaFixesDirectory, L"VanillaFixes.exe" },
		{ pVanillaFixesDirectory, L"VfPatcher.dll" },
		{ pHelperDirectory, L"WoW.exe" },
		{ pHelperDirectory, L"WoW_old.exe" },
		{ pHelperDirectory, L"testmod.dll" },
		{ pHelperDirectory, L"brokenmod.dll" },
		{ pHelperDirectory, L"hangingmod.dll" }
	};
	for(int i = 0; i < (int)ARRAYSIZE(files); i++) {
		WCHAR source[MAX_PATH];
		PathCombine(source, files[i][0], files[i][1]);
		CHECK(CopyFile(source, TestPath(files[i][1]), FALSE));
	}
	DeleteFile(TestPath(L"dlls.txt"));
	DeleteFile(TestPath(L"dlls.txt.cache"));

	wprintf(L"Launch the game\n");
	WaitForLauncher(StartLauncher(L"-test \"a b\""), 0);
	WaitForGame(L"-test \"a b\"");

	wprintf(L"Launch a different executable\n");
	CopyFile(TestPath(L"WoW.exe"), TestPath(L"WoW tweaked.exe"), FALSE);
	WaitForLauncher(StartLauncher(L"\"WoW tweaked.exe\" -test"), 0);
	WaitForGame(L"-test");

	wprintf(L"Launch a version of the game without the optional signature\n");
	WaitForLauncher(StartLauncher(L"WoW_old.exe -test"), 0);
	WaitForGame(L"-test");

	wprintf(L"Launch the game 60 times, the DLL must be unloaded safely every time\n");
	for(int i = 0; i < 60; i++) {
		LPCWSTR pArgs = (i % 3 == 0) ? L"-quick -slowtimekeeper" : L"-quick";
		WaitForLauncher(StartLauncher(pArgs), 0);
		if(!WaitForGame(pArgs)) {
			break;
		}
	}

	wprintf(L"Launch the game when another mod prevents the TimeKeeper thread from starting\n");
	WaitForLauncher(StartLauncher(L"-test -blockedtimekeeper"), 0);
	WaitForGame(L"-test -blockedtimekeeper");

	wprintf(L"Reminder about additional DLLs\n");
	WriteTestFile(L"dlls.txt", "# Comment\r\ntestmod.dll\r\nnotinstalled.dll\r\n");
	HANDLE hLauncher = StartLauncher(L"-test");
	ClickDialog(hLauncher, L"listed in dlls.txt or dlls_extra.txt:\r\ntestmod.dll\r\n\r\n", IDCANCEL);
	WaitForLauncher(hLauncher, 1);
	CHECK(!WasGameStarted());

	hLauncher = StartLauncher(L"-test");
	ClickDialog(hLauncher, L"testmod.dll", IDOK);
	WaitForLauncher(hLauncher, 0);
	WaitForGame(L"-test");

	// No reminder the second time
	WaitForLauncher(StartLauncher(L"-test"), 0);
	WaitForGame(L"-test");

	wprintf(L"Mod that is only in dlls_extra.txt, with no reminder because the list is the same\n");
	DeleteFile(TestPath(L"dlls.txt"));
	WriteTestFile(L"dlls_extra.txt", "testmod.dll\r\n");
	WaitForLauncher(StartLauncher(L"-test"), 0);
	WaitForGame(L"-test");

	wprintf(L"Copy of this mod in another folder, with no reminder because it isn't loaded\n");
	CHECK(CopyFile(TestPath(L"testmod.dll"), TestPath(L"mods\\testmod.dll"), FALSE));
	WriteTestFile(L"dlls.txt", "mods\\testmod.dll\r\n");
	WaitForLauncher(StartLauncher(L"-test"), 0);
	WaitForGame(L"-test");
	DeleteFile(TestPath(L"dlls_extra.txt"));

	wprintf(L"DLL that can't be loaded\n");
	WriteTestFile(L"dlls.txt", "testmod.dll\r\nbrokenmod.dll\r\n");
	hLauncher = StartLauncher(L"");
	ClickDialog(hLauncher, L"testmod.dll\r\nbrokenmod.dll", IDOK);
	ClickDialog(hLauncher, L"brokenmod.dll could not be loaded", ONLY_OK);
	WaitForLauncher(hLauncher, 1);
	CHECK(!WasGameStarted());

	wprintf(L"DLL that never finishes loading (30 seconds)\n");
	WriteTestFile(L"dlls.txt", "hangingmod.dll\r\n");
	hLauncher = StartLauncher(L"");
	ClickDialog(hLauncher, L"hangingmod.dll", IDOK);
	Sleep(25000);
	ClickDialog(hLauncher, L"hangingmod.dll took too long to load", ONLY_OK);
	WaitForLauncher(hLauncher, 1);
	CHECK(!WasGameStarted());
	DeleteFile(TestPath(L"dlls.txt"));

	wprintf(L"Incompatible or missing files\n");
	hLauncher = StartLauncher(L"C:\\Windows\\SysWOW64\\find.exe");
	ClickDialog(hLauncher, L"VfPatcher.dll could not be loaded", ONLY_OK);
	WaitForLauncher(hLauncher, 1);
	hLauncher = StartLauncher(L"missing.exe");
	ClickDialog(hLauncher, L"missing.exe not found", ONLY_OK);
	WaitForLauncher(hLauncher, 1);

	wprintf(L"DXVK self-test\n");
	WCHAR dxvkSource[MAX_PATH];
	PathCombine(dxvkSource, pHelperDirectory, L"d3d9.dll");
	CopyFile(dxvkSource, TestPath(L"d3d9.dll"), FALSE);

	// No message if everything works, even if DXVK crashes when it's unloaded
	LPCWSTR working[] = { L"ok", L"badexit" };
	for(int i = 0; i < (int)ARRAYSIZE(working); i++) {
		SetEnvironmentVariable(L"VF_TEST_DXVK", working[i]);
		WaitForLauncher(StartLauncher(L"-quick"), 0);
		WaitForGame(L"-quick");
	}

	// The game should start after 3 seconds if there is still no result, no matter if there will be one later
	LPCWSTR slow[] = { L"slow", L"hang" };
	for(int i = 0; i < (int)ARRAYSIZE(slow); i++) {
		SetEnvironmentVariable(L"VF_TEST_DXVK", slow[i]);
		hLauncher = StartLauncher(L"-quick");
		WaitForGame(L"-quick");
		CHECK(WaitForSingleObject(hLauncher, 0) == WAIT_TIMEOUT);
		WaitForLauncher(hLauncher, 0);
	}

	// The game should be paused if the result arrives after it has started
	SetEnvironmentVariable(L"VF_TEST_DXVK", L"slownull");
	hLauncher = StartLauncher(L"-quick -slowstart");
	Sleep(5000);
	CHECK(!WasGameStarted());
	ClickDialog(hLauncher, L"Direct3DCreate9 failed", IDNO);
	WaitForLauncher(hLauncher, 0);
	WaitForGame(L"-quick -slowstart");

	// The game should not start until the user has made a decision
	SetEnvironmentVariable(L"VF_TEST_DXVK", L"null");
	hLauncher = StartLauncher(L"-quick -slowstart");
	Sleep(3000);
	CHECK(!WasGameStarted());
	ClickDialog(hLauncher, L"Direct3DCreate9 failed", IDNO);
	WaitForLauncher(hLauncher, 0);
	WaitForGame(L"-quick -slowstart");

	// The game should continue if the user decides to ignore the result
	LPCWSTR broken[][2] = {
		{ L"null", L"Direct3DCreate9 failed" },
		{ L"noadapters", L"No graphics adapters were found" },
		{ L"crash", L"0xC0000005" },
		{ L"abort", L"DXVK has crashed" }
	};
	for(int i = 0; i < (int)ARRAYSIZE(broken); i++) {
		SetEnvironmentVariable(L"VF_TEST_DXVK", broken[i][0]);
		hLauncher = StartLauncher(L"-quick");
		ClickDialog(hLauncher, broken[i][1], IDNO);
		WaitForLauncher(hLauncher, 0);
		WaitForGame(L"-quick");
		CHECK(GetFileAttributes(TestPath(L"d3d9.dll")) != INVALID_FILE_ATTRIBUTES);
	}

	// The game should be restarted without DXVK if the user agrees
	SetEnvironmentVariable(L"VF_TEST_DXVK", L"null");
	hLauncher = StartLauncher(L"-quick -slowstart");
	ClickDialog(hLauncher, L"Direct3DCreate9 failed", IDYES);
	WaitForLauncher(hLauncher, 0);
	WaitForGame(L"-quick -slowstart");
	CHECK(GetFileAttributes(TestPath(L"d3d9.dll")) == INVALID_FILE_ATTRIBUTES);
	CHECK(GetFileAttributes(TestPath(L"d3d9.dll.disabled")) != INVALID_FILE_ATTRIBUTES);

	// A file that isn't a DLL
	WriteTestFile(L"d3d9.dll", "not a dll");
	hLauncher = StartLauncher(L"-quick");
	ClickDialog(hLauncher, L"d3d9.dll could not be loaded", IDNO);
	WaitForLauncher(hLauncher, 0);
	WaitForGame(L"-quick");
}

int wmain(int argc, WCHAR** argv) {
	// Show the progress even if the output is redirected
	setvbuf(stdout, NULL, _IONBF, 0);

	WCHAR tempDirectory[MAX_PATH], name[64];
	GetTempPath(MAX_PATH, tempDirectory);
	wnsprintf(name, ARRAYSIZE(name), L"VanillaFixes test %lu", GetCurrentProcessId());
	// Use the long version of the path if it contains a short name such as USERNA~1
	GetLongPathName(tempDirectory, tempDirectory, MAX_PATH);
	PathCombine(g_directory, tempDirectory, name);
	CreateDirectory(g_directory, NULL);

	TestSignatures();
	TestCalibration();
	TestList();
	TestCmdLine();
	if(argc == 3) {
		TestLauncher(argv[1], argv[2]);
	}

	// Files can't be deleted until the last process has exited
	for(int i = 0; i < 20 && GetFileAttributes(g_directory) != INVALID_FILE_ATTRIBUTES; i++) {
		DeleteTestDirectory(g_directory);
		Sleep(500);
	}

	if(g_failures) {
		wprintf(L"%d checks failed.\n", g_failures);
		return 1;
	}
	wprintf(L"All tests passed.\n");
	return 0;
}
