#include <windows.h>
#include <shlwapi.h>

#include "cmdline.h"
#include "os.h"

// If the argument is an executable file, get the absolute path
static BOOL GetExecutablePath(LPCWSTR pArg, LPCWSTR pLauncherPath, LPWSTR pResult) {
	WCHAR arg[MAX_PATH];
	lstrcpyn(arg, pArg, MAX_PATH);
	PathUnquoteSpaces(arg);

	if(StrCmpI(PathFindExtension(arg), L".exe") != 0) {
		return FALSE;
	}

	// Search in the directory of the launcher first, then in the current directory
	WCHAR directory[MAX_PATH];
	WCHAR combined[MAX_PATH];
	lstrcpyn(directory, pLauncherPath, MAX_PATH);
	PathRemoveFileSpec(directory);
	BOOL exists = PathCombine(combined, directory, arg) && IsFile(combined);

	DWORD length = GetFullPathName(exists ? combined : arg, MAX_PATH, pResult, NULL);
	return length > 0 && length < MAX_PATH;
}

LPWSTR CmdLineParse(LPCWSTR pCmdLine, LPCWSTR pLauncherPath, LPWSTR pGamePath) {
	// The arguments for the game are never longer than all arguments combined
	int argsSize = lstrlen(pCmdLine) + 2;
	LPWSTR pGameArgs = LocalAlloc(LPTR, argsSize * sizeof(WCHAR));
	// The path of the executable will have quotes around it
	int resultSize = argsSize + MAX_PATH + 2;
	LPWSTR pResult = LocalAlloc(LPTR, resultSize * sizeof(WCHAR));

	if(pGameArgs && pResult) {
		LPWSTR pEnd = pGameArgs;

		for(LPCWSTR pArg = PathGetArgs(pCmdLine), pNextArg; *pArg; pArg = pNextArg) {
			pNextArg = PathGetArgs(pArg);

			// Copy the argument without changing anything, including quotes
			LPWSTR pCopy = pEnd + 1;
			lstrcpyn(pCopy, pArg, (int)(pNextArg - pArg) + 1);
			StrTrim(pCopy, L" ");
			if(!*pCopy) {
				continue;
			}

			WCHAR path[MAX_PATH];
			if(GetExecutablePath(pCopy, pLauncherPath, path)) {
				// Ignore the launcher itself. This argument exists if VanillaFixes was started by a program that forgot to add quotes
				// to a path with spaces.
				if(StrCmpI(PathFindFileName(path), PathFindFileName(pLauncherPath)) != 0) {
					lstrcpy(pGamePath, path);
				}
			}
			else {
				*pEnd = L' ';
				pEnd = pCopy + lstrlen(pCopy);
			}
		}

		wnsprintf(pResult, resultSize, L"\"%ls\"%ls", pGamePath, pGameArgs);
	}

	LocalFree(pGameArgs);
	return pResult;
}
