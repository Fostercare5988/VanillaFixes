# VanillaFixes

Makes World of Warcraft 1.12.1 run smoothly on today's PCs. No more stutter and choppy movement.

This is a new version of [hannesmann's VanillaFixes](https://github.com/hannesmann/vanillafixes). The fix that makes the game smooth comes from the original. This version opens the game faster, gets along better with other mods, and tells you what to do when something goes wrong.

### [Download VanillaFixes.zip](https://github.com/Fostercare5988/VanillaFixes/releases/latest/download/VanillaFixes.zip)

**Made for Windows 11 and game version 1.12.1.** That is what we test every version with. It should also work on Windows 10, but we haven't tested that yet. If you try it, [tell us how it went](https://github.com/Fostercare5988/VanillaFixes/issues).

![Without and with VanillaFixes](docs/comparison.png)

*Left: without VanillaFixes. Right: with VanillaFixes. The line at the bottom shows how evenly the game runs: flat means smooth. (Picture by hannesmann)*

## How to install

1. **[Download VanillaFixes.zip](https://github.com/Fostercare5988/VanillaFixes/releases/latest/download/VanillaFixes.zip)** and open it.
2. **Copy everything in it to your World of Warcraft folder.** That is the folder with `WoW.exe` in it. If Windows asks, choose **Replace the files in the destination**. Your mods and settings stay as they are.
3. **Start the game with `VanillaFixes.exe`** from now on, instead of `WoW.exe`.

That's all. There is nothing to set up.

- **Can't find your World of Warcraft folder?** Right-click the icon you normally start the game with and choose **Open file location**.
- **Does your browser or Windows warn you?** They warn about new programs that few people have downloaded yet. [Is it safe?](#is-it-safe) tells you what VanillaFixes does and how to check it. If you trust it, choose **Keep** in your browser. If Windows shows a blue window, click **More info** and then **Run anyway**.
- **Want an icon on your desktop?** Right-click `VanillaFixes.exe` and choose **Show more options**, **Send to**, **Desktop (create shortcut)**.
- **Want to remove it?** Delete `VanillaFixes.exe` and `VfPatcher.dll`, and start the game with `WoW.exe` again. VanillaFixes doesn't change any of the game's own files.

## Is it safe?

It's good to ask, because this version is new. You don't have to take our word for it:

- **What it does:** it starts the game, gives it a precise clock, starts your mods, and removes itself from memory before you see the login screen.
- **What it doesn't do:** it doesn't connect to the internet, and it doesn't change any settings of Windows or any of the game's own files.
- **Where the download comes from:** GitHub builds it directly from the code on this page and [keeps a signed record of that](https://github.com/Fostercare5988/VanillaFixes/attestations). It isn't made on someone's PC.
- **How to check it:** [all of the code](src) is public and short enough to read completely. Programmers can also [check the download](docs/TECHNICAL.md#checking-the-download). If you don't know programming, ask someone you trust who does.

Only download VanillaFixes from this page.

## What is new compared with the original?

| | Original (1.5.3) | This version (2.3.0) |
|---|---|---|
| **Opening the game** | On our test PC, the window appears after 1.3 seconds | It appears after 0.4 seconds. VanillaFixes takes out unnecessary waiting, and everything the game does itself stays the same |
| **Game minimized or behind another window** (Windows 11) | Can run less evenly | Keeps running evenly |
| **Together with other mods** | Some mods can disturb the fix by accident | The fix stays on |
| **Two screens with different scaling** | Some mods make the picture blurry | Stays sharp |
| **A mod that doesn't work** | "DLL entry point returned an error" | Tells you which mod it is and what to do |
| **DXVK doesn't work on your PC** | The game crashes | The game waits and asks you. One click starts it without DXVK |
| **A changed game file**, such as `WoW_tweaked.exe` | Only starts if `WoW.exe` is there too | Starts either way |
| **Another launcher shortens your list of mods** | The mods are gone | They stay, if they are in [`dlls_extra.txt`](#using-mods) |
| **Two copies of a mod in your list**, from different folders | Starts both, and they get in each other's way | Starts only the first one |
| **Size** | 161 KB | 58 KB |

**What stays the same:** the fix that makes the game smooth. If the original already works well for you, the game itself will feel the same.

## Using mods

Some mods are a file that ends in `.dll`, such as SuperWoW, nampower or UnitXP. VanillaFixes can start them together with the game:

1. Put the mod's `.dll` file in your World of Warcraft folder.
2. Open the file `dlls.txt` in that folder. Is there none? Right-click **[this ready-made dlls.txt](https://github.com/Fostercare5988/VanillaFixes/raw/main/docs/dlls.txt)**, choose **Save link as**, and save it in your World of Warcraft folder. It already lists SuperWoW, ClassicAPI, nampower, UnitXP and VanillaMultiMonitorFix. The ones you don't have are skipped.
3. Is your mod missing from the list? Type the name of its file on a new line, for example `NameOfTheMod.dll`, and save.
4. Start the game with VanillaFixes. It shows you the list of mods: click **OK**. It only asks again when the list has changed.

![VanillaFixes shows the list of mods](docs/messagebox-dlls.png)

To switch a mod off, put a `#` in front of its name in `dlls.txt`.

**Does another launcher keep removing mods from `dlls.txt`?** Some do that when they update the game. Make a copy of `dlls.txt` in the same folder and name it `dlls_extra.txt`. From then on, add new mods to `dlls_extra.txt`. VanillaFixes starts the mods in both files, and other launchers don't know the second one. The mods in `dlls_extra.txt` start first, and a mod that is in both files starts only once. If the other launcher has its own copy of a mod in a different folder, VanillaFixes starts the one in `dlls_extra.txt`. To switch a mod off, put the `#` in front of its name in both files.

**Do you use a changed game file, such as `WoW_tweaked.exe`?** Drag it onto `VanillaFixes.exe` to start it. Keep the normal `WoW.exe` in the folder too, because some servers check that it is there. You can also make a shortcut: right-click your VanillaFixes shortcut, choose **Properties**, and add the name after the text in the **Target** box, [like this](docs/shortcut.png).

## Questions

<details>
<summary><b>What does VanillaFixes do exactly?</b></summary><br>

World of Warcraft is from 2004, when a PC had one processor core. When the game sees more than one, as in every PC today, it uses an old clock that ticks only 64 times a second. That makes movement choppy, no matter how fast your PC is.

VanillaFixes switches the game to a precise clock. It does this while the game starts, and it is gone before you see the login screen.

</details>

<details>
<summary><b>Can I get banned for using it?</b></summary><br>

Nobody can promise that you won't, so you use it at your own risk. VanillaFixes doesn't cheat and doesn't change how the game plays. It doesn't change any of the game's files, and it has already removed itself from memory when you see the login screen. There is one rare exception: if another mod gets in its way, `VfPatcher.dll` stays in memory until you close the game, but it doesn't do anything there. The maker of the original, hannesmann, found no sign that it gets in the way of the game's anti-cheat, and this version works the same way. If you want to be sure, ask your server.

</details>

<details>
<summary><b>Does it work with my PC and my version of the game?</b></summary><br>

| | Does it work? |
|---|---|
| **Windows 11** | Yes |
| **Windows 10** | It should, but we haven't tested it |
| **Older Windows, Linux, Steam Deck** | It might, but we haven't tested it |
| **Game version 1.12.1** | Yes |
| **Game versions 1.6.1 to 1.12.0** | They should, but we haven't tested them |
| **The Burning Crusade, Wrath of the Lich King, Blizzard's own WoW Classic** | No |

</details>

<details>
<summary><b>The text or the mouse pointer is too small</b></summary><br>

VanillaFixes stops Windows from stretching the game. That makes the picture sharp, but everything is smaller on a screen with a high resolution. Try **UI Scale** in the game's options first.

Is that not enough? Then let Windows stretch the game again:

1. Right-click `WoW.exe` and choose **Properties**.
2. Open the **Compatibility** tab and click **Change high DPI settings**.
3. Tick **Override high DPI scaling behavior**, choose **System** in the list below it, and click **OK** twice.

</details>

<details>
<summary><b>What is DXVK, and do I need it?</b></summary><br>

DXVK is an extra that draws the game in a more modern way. It can give you more FPS if your graphics card isn't too old. You don't need it, and it is not part of this download.

- **Do you have it already?** Yes, if there is a file called `d3d9.dll` in your World of Warcraft folder. It keeps working.
- **Do you want it?** Download `vanillafixes-1.5.3-dxvk.zip` from the [original VanillaFixes](https://github.com/hannesmann/vanillafixes/releases/tag/v1.5.3) and copy only `d3d9.dll` and `dxvk.conf` to your World of Warcraft folder.
- **Do you want to switch it off?** Move `d3d9.dll` out of your World of Warcraft folder.

</details>

<details>
<summary><b>The screen goes black for a moment when I click on another window</b></summary><br>

This usually comes from DXVK, not from VanillaFixes. Move `d3d9.dll` out of your World of Warcraft folder to play without it.

</details>

<details>
<summary><b>My antivirus warns me about VanillaFixes</b></summary><br>

VanillaFixes starts the game and adds its fix to it while it loads. Some antivirus programs don't like that, because harmful programs can do it too. The original VanillaFixes has the same problem.

[Is it safe?](#is-it-safe) tells you what VanillaFixes does and how to check it. If you trust it, tell your antivirus to allow VanillaFixes, and copy the files to your World of Warcraft folder again.

</details>

<details>
<summary><b>What are all these files in my folder?</b></summary><br>

| File | What it is |
|---|---|
| `VanillaFixes.exe` | Start the game with this |
| `VfPatcher.dll` | The fix itself. It has to be in the same folder as `VanillaFixes.exe` |
| `dlls.txt` | The list of your mods |
| `dlls_extra.txt` | Your own list of mods, if you have made one. Other launchers leave it alone |
| `dlls.txt.cache` | Remembers which mods you said OK to |
| `VanillaFixes_d3d9.log` and `WoW_d3d9.log` | Notes written by DXVK. You can delete them |
| `d3d9.dll.disabled` | DXVK, after VanillaFixes has switched it off for you |

</details>

## Something went wrong?

<details>
<summary><b>Every message and what to do</b></summary><br>

| The message says | What to do |
|---|---|
| **VanillaFixes will load additional DLLs listed in dlls.txt or dlls_extra.txt** | Nothing is wrong. This is the list of your mods. Click **OK**. |
| **...not found. Extract VanillaFixes into the same directory as the game** | VanillaFixes is not in the right folder. Copy its files to the folder with `WoW.exe` in it. |
| **VfPatcher.dll not found** | This file is missing. Copy it to your World of Warcraft folder again. If it disappears, your antivirus has probably removed it. |
| **VfPatcher.dll could not be loaded** | Your version of the game is not supported. VanillaFixes needs 1.12.1, or an older version down to 1.6.1. |
| **[name of a mod] could not be loaded** | This mod is damaged or not made for your version of the game. Download it again, or put a `#` in front of its name in `dlls.txt` (and in `dlls_extra.txt`, if you use it) to play without it. |
| **[name of a file] took too long to load** | Start the game again. If it keeps happening, your antivirus may be holding the file back: tell it to allow this file. If it's a mod, you can also put a `#` in front of its name in `dlls.txt` (and in `dlls_extra.txt`, if you use it) to play without it. |
| **[name of a mod] was not loaded properly** or **...was not loaded by the launcher** | The mod itself has a problem. Look for a newer version of it, or put a `#` in front of its name in `dlls.txt` (and in `dlls_extra.txt`, if you use it). |
| **...access to the game was denied** | Your antivirus has probably stopped VanillaFixes. Tell it to allow VanillaFixes. |
| **...could not be started** | Right-click `WoW.exe`, choose **Properties**, open the **Compatibility** tab, and untick **Run this program in compatibility mode** and **Run this program as an administrator**. |
| **The clock of your processor could not be measured reliably** | The game works, but without the fix. Restart your PC and start the game again. This can also happen if Windows is running in a virtual machine. |
| **DXVK self-test failed** | DXVK doesn't work on your PC. See below. |
| **"d3d9.dll" could not be renamed** | Close the game and move `d3d9.dll` out of your World of Warcraft folder yourself. |
| **...is the VanillaFixes launcher and not the game** | `VanillaFixes.exe` was renamed to `WoW.exe`. Give it its own name back, and put the real `WoW.exe` in the folder. |
| **Your processor does not support the "Invariant TSC" feature** | Your PC is too old for VanillaFixes (from before about 2007). |
| **The path of the game directory is too long** | Move your World of Warcraft folder to a shorter place, such as `C:\WoW`. |

</details>

<details>
<summary><b>"DXVK self-test failed"</b></summary><br>

![The DXVK message](docs/messagebox-dxvk-selftest.png)

- Click **Yes** to play without DXVK. VanillaFixes switches it off for you and starts the game again.
- Click **No** to try it anyway. On a few PCs the game works even though the test has failed.

Do you want DXVK to work? Update the driver of your graphics card first. If you have a laptop with two graphics chips, open the Windows **Settings**, go to **System**, **Display**, **Graphics**, add `VanillaFixes.exe` and `WoW.exe`, and choose **High performance** for both.

</details>

**Still stuck?** [Ask here](https://github.com/Fostercare5988/VanillaFixes/issues). Tell us what you did and what the message said. A picture of the message helps a lot.

---

**For programmers and the curious:** [how it works, what changed in detail and how to build it](docs/TECHNICAL.md)

VanillaFixes was made by [hannesmann](https://github.com/hannesmann), with help from Nolin7777, Daribon and veechs. This version is by [Fostercare5988](https://github.com/Fostercare5988). It is free and open source ([MIT license](LICENSE)).

**Thanks** to [brues-code](https://github.com/brues-code/vanillafixes) for the ideas behind the faster start and the stricter list of mods, and to Duciel, whose questions and ideas made VanillaFixes more reliable and easier to check.
