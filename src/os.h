#pragma once

#include <windows.h>

// Format and show a MessageBox, returning the button that was clicked
int MessageBoxF(UINT type, LPCWSTR pFormat, ...);

// Format a message for debuggers and tools such as DebugView
void DebugOutputF(LPCWSTR pFormat, ...);

// Check if a path exists and is not a directory
BOOL IsFile(LPCWSTR pPath);

// Prevent Windows from scaling the window of this process
void EnableDPIAwareness(void);

// Increase the timer resolution of this process to 0.5 ms (or the highest resolution supported by the system)
void IncreaseTimerResolution(void);

// Prevent Windows from slowing down this process or lowering its timer resolution in the background
void DisablePowerThrottling(void);
