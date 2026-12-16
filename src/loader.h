#pragma once

#include <windows.h>

// Additional DLLs listed in dlls.txt
typedef struct {
	// Directory of dlls.txt, ending with a backslash
	WCHAR directory[MAX_PATH];
	// Number of DLLs in the list
	int count;
	// Absolute paths, in the same order as dlls.txt
	WCHAR paths[][MAX_PATH];
} VF_DLL_LIST, *PVF_DLL_LIST;

// Read dlls.txt from a directory, excluding any DLLs that don't exist. The list must be freed with LocalFree.
// Returns NULL if there is no dlls.txt in this directory.
PVF_DLL_LIST LoaderReadList(LPCWSTR pDirectory);

// Convert a list to text with one DLL per line. The text must be freed with LocalFree.
// Paths are relative to the directory of dlls.txt (if possible) unless absolutePaths is set.
LPWSTR LoaderListText(const VF_DLL_LIST* pList, BOOL absolutePaths);

// Check if this is the same list that was saved by LoaderSaveList
BOOL LoaderIsListSaved(const VF_DLL_LIST* pList);

// Save the list to dlls.txt.cache, or delete this file if the list is empty
void LoaderSaveList(const VF_DLL_LIST* pList);
