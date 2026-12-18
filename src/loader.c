#include <windows.h>
#include <shlwapi.h>

#include "loader.h"
#include "os.h"
#include "textfile.h"

// Add a line from a list file to the list if it is the path of an existing file
static void AddPath(PVF_DLL_LIST pList, LPWSTR pLine) {
	for(LPWSTR pChar = pLine; *pChar; pChar++) {
		if(*pChar == L'/') {
			*pChar = L'\\';
		}
	}

	// Relative paths start in the directory of the list files (and NOT the current directory)
	LPWSTR pPath = pList->paths[pList->count];
	if(!PathCombine(pPath, pList->directory, pLine) || !IsFile(pPath)) {
		return;
	}

	for(int i = 0; i < pList->count; i++) {
		if(StrCmpI(pList->paths[i], pPath) == 0) {
			return;
		}
	}

	pList->count++;
}

PVF_DLL_LIST LoaderReadList(LPCWSTR pDirectory) {
	// Other launchers rewrite dlls.txt, but they don't know dlls_extra.txt. It comes first, so that the mods in it are always
	// loaded in the same order, no matter what is left of dlls.txt.
	static const LPCWSTR fileNames[] = { L"dlls_extra.txt", L"dlls.txt" };
	LPWSTR texts[ARRAYSIZE(fileNames)];
	BOOL found = FALSE;
	int lines = 0;

	for(int i = 0; i < (int)ARRAYSIZE(fileNames); i++) {
		WCHAR configPath[MAX_PATH];
		texts[i] = PathCombine(configPath, pDirectory, fileNames[i]) ? ReadTextFile(configPath) : NULL;
		if(texts[i]) {
			found = TRUE;

			// Make room for one path per line
			lines++;
			for(LPWSTR pChar = texts[i]; *pChar; pChar++) {
				if(*pChar == L'\n') {
					lines++;
				}
			}
		}
	}

	PVF_DLL_LIST pList = found ? LocalAlloc(LPTR, sizeof(VF_DLL_LIST) + lines * sizeof(pList->paths[0])) : NULL;
	if(pList) {
		lstrcpyn(pList->directory, pDirectory, MAX_PATH);
		PathAddBackslash(pList->directory);
	}

	for(int i = 0; i < (int)ARRAYSIZE(fileNames); i++) {
		for(LPWSTR pLine = pList ? texts[i] : NULL, pNextLine; pLine; pLine = pNextLine) {
			pNextLine = StrChr(pLine, L'\n');
			if(pNextLine) {
				*pNextLine++ = L'\0';
			}

			// Explorer adds quotes to copied paths and some editors add a byte order mark to the start of the file
			StrTrim(pLine, L" \t\r\"\xFEFF");
			if(*pLine && *pLine != L'#') {
				AddPath(pList, pLine);
			}
		}
		LocalFree(texts[i]);
	}

	return pList;
}

LPWSTR LoaderListText(const VF_DLL_LIST* pList, BOOL absolutePaths) {
	// Every line consists of a path and CR+LF
	LPWSTR pText = LocalAlloc(LPTR, (pList->count * (MAX_PATH + 2) + 1) * sizeof(WCHAR));
	if(!pText) {
		return NULL;
	}

	LPWSTR pEnd = pText;
	int directoryLength = lstrlen(pList->directory);

	for(int i = 0; i < pList->count; i++) {
		LPCWSTR pPath = pList->paths[i];
		if(!absolutePaths && StrCmpNI(pPath, pList->directory, directoryLength) == 0) {
			pPath += directoryLength;
		}

		if(i > 0) {
			*pEnd++ = L'\r';
			*pEnd++ = L'\n';
		}
		lstrcpy(pEnd, pPath);
		pEnd += lstrlen(pPath);
	}

	return pText;
}

BOOL LoaderIsListSaved(const VF_DLL_LIST* pList) {
	WCHAR cachePath[MAX_PATH];
	LPWSTR pSavedText = PathCombine(cachePath, pList->directory, L"dlls.txt.cache") ? ReadTextFile(cachePath) : NULL;
	LPWSTR pText = LoaderListText(pList, TRUE);

	BOOL isSaved = pSavedText && pText && StrCmpI(pSavedText, pText) == 0;

	LocalFree(pText);
	LocalFree(pSavedText);
	return isSaved;
}

void LoaderSaveList(const VF_DLL_LIST* pList) {
	WCHAR cachePath[MAX_PATH];
	if(!PathCombine(cachePath, pList->directory, L"dlls.txt.cache")) {
		return;
	}

	if(pList->count == 0) {
		DeleteFile(cachePath);
		return;
	}

	LPWSTR pText = LoaderListText(pList, TRUE);
	if(pText) {
		WriteTextFile(cachePath, pText);
		LocalFree(pText);
	}
}
