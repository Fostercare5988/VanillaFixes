#pragma once

#include <windows.h>

// Split the command line of the launcher into the game executable and arguments that should be passed to the game.
//
// pLauncherPath is the absolute path of the launcher.
// pGamePath must have room for MAX_PATH characters and contain the path of the default executable.
// Returns the command line for the game, which must be freed with LocalFree.
LPWSTR CmdLineParse(LPCWSTR pCmdLine, LPCWSTR pLauncherPath, LPWSTR pGamePath);
