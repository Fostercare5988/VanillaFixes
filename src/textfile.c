#include <windows.h>

#include "textfile.h"

LPWSTR ReadTextFile(LPCWSTR pFileName) {
	HANDLE hFile = CreateFile(
		pFileName,
		GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		NULL
	);
	if(hFile == INVALID_HANDLE_VALUE) {
		return NULL;
	}

	LPWSTR pText = NULL;
	DWORD size = GetFileSize(hFile, NULL);
	LPSTR pContent = (size != INVALID_FILE_SIZE) ? LocalAlloc(LPTR, size + 1) : NULL;

	if(pContent && ReadFile(hFile, pContent, size, &size, NULL)) {
		// The text never has more characters than the file has bytes. LPTR sets the memory to zero, which also terminates the text.
		pText = LocalAlloc(LPTR, (size + 1) * sizeof(WCHAR));
		if(pText) {
			MultiByteToWideChar(CP_UTF8, 0, pContent, size, pText, size);
		}
	}

	LocalFree(pContent);
	CloseHandle(hFile);
	return pText;
}

BOOL WriteTextFile(LPCWSTR pFileName, LPCWSTR pText) {
	int length = lstrlen(pText);
	int size = WideCharToMultiByte(CP_UTF8, 0, pText, length, NULL, 0, NULL, NULL);
	LPSTR pContent = LocalAlloc(LPTR, size + 1);
	if(!pContent) {
		return FALSE;
	}
	WideCharToMultiByte(CP_UTF8, 0, pText, length, pContent, size, NULL, NULL);

	BOOL success = FALSE;
	HANDLE hFile = CreateFile(pFileName, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile != INVALID_HANDLE_VALUE) {
		DWORD written = 0;
		success = WriteFile(hFile, pContent, size, &written, NULL) && written == (DWORD)size;
		CloseHandle(hFile);

		// Don't leave an incomplete file behind
		if(!success) {
			DeleteFile(pFileName);
		}
	}

	LocalFree(pContent);
	return success;
}
