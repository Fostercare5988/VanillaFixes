#pragma once

#include <windows.h>

#define VF_SELFTEST_ARG L"-selftest"

// Exit codes of the self-test process. Any other code means that DXVK has crashed.
typedef enum {
	VF_SELFTEST_SUCCESS = 0,
	VF_SELFTEST_RUNNING = STILL_ACTIVE,
	VF_SELFTEST_D3D9_NOT_LOADED = 0x1000,
	VF_SELFTEST_D3DCREATE9_NOT_FOUND = 0x1001,
	VF_SELFTEST_D3DCREATE9_FAILED = 0x1002,
	VF_SELFTEST_NO_ADAPTERS = 0x1003
} VF_SELFTEST_RESULT;

// Start another instance of the launcher as a self-test to see if DXVK is working. Returns NULL if there is nothing to test.
HANDLE StartSelfTest(LPCWSTR pLauncherPath, LPCWSTR pGameDirectory);

// Wait for the result of the self-test. Returns VF_SELFTEST_RUNNING if it takes longer than the timeout (in milliseconds).
DWORD WaitForSelfTest(HANDLE hSelfTest, DWORD timeout);

// Main function if VanillaFixes has been launched with -selftest
void SelfTestMain(void);
