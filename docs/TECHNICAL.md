# Technical documentation

This page is for programmers. Players will find everything they need in the [guide](../README.md).

- [The problem](#the-problem)
- [How VanillaFixes works](#how-vanillafixes-works)
- [What changed since 1.5.3](#what-changed-since-153)
- [Reference](#reference): command line, `dlls.txt`, information for mods, other launchers, debug output
- [Anti-cheat](#anti-cheat)
- [Building](#building), [checking the download](#checking-the-download) and [tests](#tests)
- [Measurements, and what has not been tested](#measurements-and-what-has-not-been-tested)
- [Making a release](#making-a-release)

Addresses in this document are for the 1.12.1 client (build 5875).

## The problem

The game reads the time with `OsGetAsyncTimeMs` (0x0042b790). It returns `counter * scale + offset` in milliseconds, and there are two sources for the counter:

- `GetTickCount`, which is updated 64 times per second (every 15.6 ms).
- The timestamp counter of the processor (`RDTSC`), which is accurate to a fraction of a microsecond.

`OsTimeManager` refuses to use the timestamp counter if the processor has more than one core (bit 6 of the processor flags, checked in 0x0042b8b0). That made sense in 2004, when the counters of two cores could run at different speeds. On every PC of today it means that animations, movement and the camera only advance in steps of 15.6 ms.

Processors made since about 2007 have an invariant timestamp counter, which runs at a constant speed on all cores. VanillaFixes checks for this feature (`CPUID` 0x80000007, `EDX` bit 8) and makes the game use the counter.

## How VanillaFixes works

### Launcher (`VanillaFixes.exe`)

1. Reads the command line, `dlls_extra.txt` and `dlls.txt`, and shows a reminder if the list of mods has changed.
2. If the game directory contains `d3d9.dll`, runs a copy of itself with `-selftest` in the background to see if DXVK works.
3. Creates the game process in a suspended state.
4. Loads `VfPatcher.dll` into it, followed by the mods in `dlls_extra.txt` and `dlls.txt`, with `CreateRemoteThread` and `LoadLibraryW`.
5. Waits for the result of the self-test and resumes the game. The result is usually available by then. If there is still none after 3 seconds, the game is resumed anyway, and paused again if the self-test fails later.

### DLL (`VfPatcher.dll`)

1. `DllMain` searches the code of the game for seven signatures to find the addresses of three functions and four variables. It takes a first sample of the timestamp counter and the performance counter, enables DPI awareness, requests a timer resolution of 0.5 ms, turns off power throttling, sets the environment variable [`VANILLAFIXES_VERSION`](#information-for-mods), and writes a 5 byte `JMP` to the start of `OsTimeManager::TimeKeeper` and `GetCPUFrequency`. It also [shortens two calls to `Sleep`](#startup) in `CheckProcessors`. This signature is optional.
2. The game starts a thread for `TimeKeeper`. The original function would stay active and adjust the timer during gameplay. The replacement returns immediately.
3. The game calls `GetCPUFrequency` on the main thread. The replacement:
   - waits for the `TimeKeeper` thread to exit. If it doesn't appear within 2 seconds, for example because a mod has replaced `TimeKeeper` as well, the game continues. In this case `VfPatcher.dll` and the first `JMP` stay in memory, because the thread could still arrive there;
   - takes a second sample and calculates the frequency of the timestamp counter. The samples must be at least 100 ms apart, which limits the error to less than 1 ppm (4 ms per hour). A third sample in between shows if the counter runs at a constant speed;
   - writes the frequency, scale and offset to the variables of the game. The time continues from the current value of `GetTickCount`;
   - restores the original code of all three functions;
   - calls the `Load` function of every mod that exports one;
   - jumps to `FreeLibrary`, with a return address inside the original `GetCPUFrequency`.

`GetCPUFrequency` has to be replaced because it depends on `TimeKeeper`. The original function asks Windows for the frequency with `CallNtPowerInformation`, but its buffer only has room for four logical processors. If there are more, the call fails, and the game repeats `Sleep(500)` until `TimeKeeper` has measured the frequency. Without `TimeKeeper` it would wait forever. Together with the [processor check](#startup), this is also why the game starts slowly without VanillaFixes. (Thanks to [brues-code](https://github.com/brues-code/vanillafixes) for finding this out.)

All of this happens before the login screen appears. Unless the `TimeKeeper` thread is missing (see step 3), the DLL is not in memory anymore when you see it, and the code of the game is the same as before. Only the variables, the timer resolution, the process settings and the environment variable remain. They belong to the game process and disappear with it. Nothing is installed, and no settings of Windows are changed.

## What changed since 1.5.3

This version is based on commit [`a4c42e6`](https://github.com/hannesmann/vanillafixes/commit/a4c42e6) of the original, which is version 1.5.3. The signatures and the idea of the fix are the same. Most of the code around it was rewritten.

#### Startup

- **No fixed waiting time.** 1.5.3 measured the frequency between two samples with `Sleep(500)` in between. This version uses the time that passes anyway while the game is loading.
- **Shorter waits in the processor check.** If the processor has more than one core, the game wants to know which logical processors share a core (`CheckProcessors`, 0x004299b0). For every one of them it creates a suspended thread, calls `Sleep(10)`, resumes the thread, and calls `Sleep(10)` again until the thread has stored its APIC ID. This takes at least 20 ms per logical processor, or 31 ms with the default timer resolution of Windows. This version changes the arguments of both calls (0x00429a03 and 0x00429a17) to 0 and 1, so it takes between 1 and 2 ms. The check is still complete, and the IDs are the same as with the original. (2.1.0 skipped the check, because the game never reads the IDs.)

  The idea comes from [brues-code's version](https://github.com/brues-code/vanillafixes).
- **Higher timer resolution from the beginning.** With the default resolution of Windows, even `Sleep(1)` can take 15.6 ms. 1.5.3 only increased the resolution after the processor check had finished.

#### Timer

- **Power throttling (Windows 11).** 1.5.3 turned off `PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION` and `PROCESS_POWER_THROTTLING_EXECUTION_SPEED` in two calls to `SetProcessInformation`. Each call replaces the previous one, so only the second one had an effect, and Windows could ignore the timer resolution while the window was minimized or covered. This version turns off both in one call.
- **Mods that use `timeBeginPeriod`.** The resolution is shared by the whole process. 1.5.3 only called `NtSetTimerResolution`, and its request was lost when a mod called `timeBeginPeriod` followed by `timeEndPeriod`. This version also keeps a request from `timeBeginPeriod` open.
- **Calibration.** Every sample is the best of 16 attempts, so it doesn't matter if the thread is interrupted. In two series of 7 and 6 launches, the measured frequency varied by 1.3 and 0.8 ppm.
- **Unreliable counters.** If the two parts of the calibration differ by more than 1 %, it starts over. After three attempts the game keeps its own timer and a message is shown, because a wrong frequency would change the speed of the game.

#### Mods

- **DPI awareness** is set before any mod is loaded. Only the first attempt in a process is successful. UnitXP SP3 calls `SetProcessDPIAware` in `DllMain`, which is less suitable if there are monitors with different scaling, and used to win. Players can choose another mode with **Override high DPI scaling behavior** in the properties of `WoW.exe`, which has priority over both.
- **`Load` functions** are called when the timer has been configured and the original code of the game has been restored.
- **`dlls.txt`** can contain quotes, tabs, spaces before a file name and a byte order mark.
- **`dlls_extra.txt`** is a second list for the player. Some launchers rewrite `dlls.txt` when they update the game, and remove mods from it. They don't know the second file, so the mods in it are still loaded, in the same order. [Details](#dllstxt-and-dlls_extratxt) (2.2.0)
- **Copies of a mod** are not loaded. 1.5.3 loads every file in the list. If another launcher adds its own copy of a mod, such as `dll\nampower.dll`, both copies change the same code of the game. This version only loads the first file with the same name, no matter which directory it is in. (2.3.0)
- **The reminder about a changed list** also appears if the only difference can't be seen. 1.5.3 compares the list with `StrCmpI`, which ignores characters such as a soft hyphen, so a different file could be loaded without a reminder. This version uses `CompareStringOrdinal`, which only ignores upper and lower case, like Windows does for file names. Both this and the previous idea come from [brues-code's version](https://github.com/brues-code/vanillafixes). (2.3.0)
- A DLL has 30 seconds to load instead of 10, and there is a separate message if this isn't enough.

#### Launcher

- **Error messages** contain the name of the file that caused the problem and a solution.
- **Other executables:** `WoW.exe` doesn't have to exist if another file is started. A relative path can start in the directory of the launcher or in the current directory. The game always runs in its own directory.
- **Arguments** for the game are passed on without changing anything, including quotes. Arguments with more than 260 characters don't overflow a buffer anymore.

#### DXVK self-test

- The test starts before the game does, and the game waits for the result (3 seconds at most). 1.5.3 started the test after the game and showed the message while the game was crashing.
- **Yes** terminates the game, renames `d3d9.dll` to `d3d9.dll.disabled` and starts over with the same arguments. **No** (the default) resumes the game.
- If the test fails after the 3 seconds, only the main thread of the game is paused, and the game may already be using DXVK. **No** can lead to a crash in this case. **Yes** always works, because it starts a new process.
- The result is known before anything is unloaded, so a driver or overlay that crashes when it is unloaded doesn't cause a false alarm.

#### Unloading

- In 1.5.3, the `TimeKeeper` thread unloaded the DLL after the main thread had set a flag. The main thread could still be executing the last instructions of the DLL at that moment. In this version the main thread unloads the DLL itself and continues in the code of the game, which makes this impossible.

#### Size

| | 1.5.3 | 2.3.0 |
|---|---|---|
| `VanillaFixes.exe` | 88,576 bytes | 47,104 bytes |
| `VfPatcher.dll` | 72,704 bytes | 10,752 bytes |

MinHook was replaced by a few lines of code, and the files don't contain a C runtime if they are built with MinGW. They only use DLLs that are part of Windows.

## Reference

#### Command line

```
VanillaFixes.exe [game.exe] [arguments for the game]
```

An argument that ends with `.exe` is the game. The default is `WoW.exe`. The exit code is 0 if the game was started.

#### `dlls.txt` and `dlls_extra.txt`

- One path per line, in the order in which the files should be loaded. Relative paths start in the directory of these files.
- Both files are optional and have the same format. `dlls_extra.txt` is read first. A mod that is in both lists keeps its path and its place in `dlls_extra.txt`, so nothing changes if it is removed from `dlls.txt`.
- Files with the same name are the same mod, even if they are in different directories. Only the first one is loaded.
- Lines that start with `#` and files that don't exist are ignored.
- The files are expected next to `VanillaFixes.exe`, or else next to the executable of the game. The encoding is UTF-8.
- The list that was accepted by the user is saved in `dlls.txt.cache`.

#### Information for mods

- A mod can export `DWORD Load(void)`. It is called on the main thread of the game, when all mods in the list have been loaded and the timer has been configured. It is not called from `DllMain`, so it can do things that are not allowed there, such as loading other DLLs. Any value other than 0 is shown as an error.
- The environment variable `VANILLAFIXES_VERSION` contains the version of VanillaFixes, for example `2.3.0`. It is set in the game process before the first mod is loaded, and stays there until the game is closed. Use this to find out if VanillaFixes is active. `VfPatcher.dll` removes itself, so `GetModuleHandle` normally only finds it during `DllMain` and `Load`.

#### Other launchers

`VfPatcher.dll` can be loaded by other programs, such as [wowreeb](https://github.com/namreeb/wowreeb). It has to be loaded before any code of the game is executed, which means that the process must be created in a suspended state. Otherwise `DllMain` returns `FALSE`.

#### Debug output

Both files write messages that start with `VanillaFixes:` to the debug output. Use [DebugView](https://learn.microsoft.com/sysinternals/downloads/debugview) to read them. They also show how long it took to load each mod and to call its `Load` function.

## Anti-cheat

VanillaFixes does not modify the game executable, permanently modify any game code, hook any Windows API functions or keep running during gameplay. The only exception is a missing `TimeKeeper` thread ([step 3](#dll-vfpatcherdll)): the DLL, which has no threads of its own, and the 5 changed bytes at the start of `TimeKeeper` then stay in memory until the game is closed. Warden has a check to verify that the time functions of the game behave as expected, to detect speedhacks. The original was [tested on VMaNGOS](vmangos-timing-check.png) by hannesmann, and it passes this check. This version changes the same variables, but the test has not been repeated with it.

Some servers check if an unchanged `WoW.exe` exists in the game directory, even if another executable is used.

## Building

VanillaFixes can be built with MSVC or MinGW. [CMake](https://cmake.org) and a recent version of the Windows SDK (10.0.22000.0+) are required, there are no other dependencies. [Ninja](https://ninja-build.org) or Visual Studio can be used to build the project.

To build with Ninja, open the x86 VS Native Tools command prompt and run the following commands in the project directory:

```
cmake -G Ninja -B build
cmake --build build
```

To use a 32-bit MinGW compiler such as [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) instead, replace the first command. The Windows SDK is already included in this case.

```
cmake -G Ninja -B build -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc -DCMAKE_RC_COMPILER=i686-w64-mingw32-windres
```

`VanillaFixes.exe` and `VfPatcher.dll` will be created in the `bin` directory.

| Directory | Contents |
|---|---|
| `src/launcher` | `VanillaFixes.exe` |
| `src/dll` | `VfPatcher.dll` |
| `src` | Code used by both |
| `tests` | Test suite, and a small program that behaves like the game |

## Checking the download

Since 2.1.2, `VanillaFixes.zip` is [built by GitHub](../.github/workflows/build.yml) from the source code of the release. GitHub also runs the tests and signs a record of where the files come from. You can check the zip or one of the two program files in it with the [GitHub CLI](https://cli.github.com):

```
gh attestation verify VanillaFixes.zip --repo Fostercare5988/VanillaFixes
```

You can also build the files yourself. They are identical if you use the same compiler (LLVM-MinGW 20261202, msvcrt, x86_64) and **Source code (zip)** from the [release page](https://github.com/Fostercare5988/VanillaFixes/releases). Don't use `git` for this on Windows: it can change the line endings of the manifest, which is a part of `VanillaFixes.exe`.

`llvm-objdump -p` (included in LLVM-MinGW) or `dumpbin /imports` shows all Windows functions that the files use. There are none for network connections or for the registry. The functions that are looked up at runtime are `LoadLibraryW`, `SetProcessDpiAwarenessContext`, `SetProcessInformation`, `Direct3DCreate9` (only for the self-test) and the `Load` function of mods.

## Tests

Add `-DBUILD_TESTS=ON` to the first command (MinGW only) and run `ctest` in the `build` directory after compiling. You don't need a game client: the tests launch a small program that imitates the startup code of the game, together with a fake mod and a fake `d3d9.dll`. They cover the signature search, the calibration, the processor check, `dlls.txt`, the command line, the most common error messages, a `TimeKeeper` thread that never starts, a DXVK self-test that is slow or never finishes, and 60 launches in a row.

Message boxes will open and close on their own while the tests are running.

## Measurements, and what has not been tested

Time until the window of the game appears (Ryzen 7 8845HS with 16 logical processors, Windows 11, 1.12.1 with DXVK). The numbers are the median of 3 launches:

| | 1.5.3 | 2.1.1 |
|---|---|---|
| No other mods | 1.29 s | 0.37 s |
| SuperWoW, ClassicAPI, nampower, UnitXP SP3, AuctionQueryThrottle | 1.14 s | 0.42 s |

The original files of 1.5.3 and 2.1.1 were measured right after each other. The first launch of every series doesn't count, because Windows has to check new files.

With 2.1.2, the window appeared after 0.36 to 0.48 s without other mods and after 0.41 to 0.42 s with them. It started and exited without problems in 15 of 15 launches, 5 of them with the mods in the second row.

The following has **not** been tested with this version:

- Versions of the game other than 1.12.1
- Windows 10 and older, Wine and Proton. The files only need functions that exist since Windows Vista. Newer ones are used if they are available.
- Files built with MSVC

## Making a release

The release is for players, so it consists of a single file. `VanillaFixes.zip` contains `VanillaFixes.exe`, `VfPatcher.dll` and [`zip-readme.txt`](zip-readme.txt), which is renamed to `VanillaFixes - Read me.txt`.

1. Change the version in all of these places:
   - [`src/version.h`](../src/version.h) and [`src/launcher/launcher.manifest`](../src/launcher/launcher.manifest)
   - the first line of [`zip-readme.txt`](zip-readme.txt)
   - the [comparison in the guide](../README.md#what-is-new-compared-with-the-original) and the [table of sizes](#size), where the sizes may have changed too
2. Push a tag such as `v2.3.0`. GitHub [builds and tests](../.github/workflows/build.yml) `VanillaFixes.zip`.
3. Download this file from the page of the workflow, test it with the game, and add it to the release.

Don't include a `dlls.txt` or a `dlls_extra.txt`. They would replace the list of mods of everyone who is updating.
