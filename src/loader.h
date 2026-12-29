#pragma once

#include <windows.h>

// Additional DLLs listed in dlls_extra.txt and dlls.txt
typedef struct {
	// Directory of these files, ending with a backslash
	WCHAR directory[MAX_PATH];
	// Number of DLLs in the list
	int count;
	// Absolute paths, in the order in which they are loaded: dlls_extra.txt first, then dlls.txt
	WCHAR paths[][MAX_PATH];
} VF_DLL_LIST, *PVF_DLL_LIST;

// Read both files from a directory, excluding DLLs that don't exist and DLLs with the same name as a previous one.
// Returns NULL if neither of them is in this directory. The list must be freed with LocalFree.
PVF_DLL_LIST LoaderReadList(LPCWSTR pDirectory);

// Convert a list to text with one DLL per line. The text must be freed with LocalFree.
// Paths are relative to the directory of the list (if possible) unless absolutePaths is set.
LPWSTR LoaderListText(const VF_DLL_LIST* pList, BOOL absolutePaths);

// Check if this is the same list that was saved by LoaderSaveList
BOOL LoaderIsListSaved(const VF_DLL_LIST* pList);

// Save the list to dlls.txt.cache, or delete this file if the list is empty
void LoaderSaveList(const VF_DLL_LIST* pList);
