#pragma once

#include <windows.h>

// Read a UTF-8 text file. Returns NULL if the file can't be read, otherwise a string that must be freed with LocalFree.
LPWSTR ReadTextFile(LPCWSTR pFileName);

// Write a UTF-8 text file, overwriting old content
BOOL WriteTextFile(LPCWSTR pFileName, LPCWSTR pText);
