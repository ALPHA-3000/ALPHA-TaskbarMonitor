# Development Notes

For everybody who changes the program, people and AI agents. How to use it is in the [README](../README.md).

## Principles

- **Small and quiet.** No settings window, fonts, skins, tray icon or update check. A good default beats an option.
- **Nothing special on the PC.** No driver, no administrator rights, no internet access. A value that Windows does not give to a normal program is not shown.
- **Never a wrong number.** Without a trustworthy value, the row is missing or shows `--`.
- **It lives in the taskbar.** The window thread must never wait: if it hangs, the taskbar hangs too.

## Files

| File | Content |
| --- | --- |
| `src/Main.cpp` | The hidden main window, the menu, `--exit` |
| `src/Widget.h` | The window in the taskbar: place, mouse, tooltip |
| `src/Drawing.h` | Draws the three rows and the line above them |
| `src/Tooltip.h`, `src/About.h` | The tooltip and the About window |
| `src/History.h`, `src/Charts.h` | The last hour of the values, and the charts next to the tooltip, one window for each tile |
| `src/Sampler.h` | Reads all values, on a thread of its own |
| `src/Apps.h` | Finds the apps that use the most CPU and memory |
| `src/Format.h` | The values, their text and the limits for amber and red |
| `src/Settings.h`, `src/StoreStartup.h` | Settings file and starting with Windows, for the normal and the Store version |
| `src/Theme.h` | Colors for dark, light and high contrast |
| `test/Test.cpp` | Tests, run by `build.cmd`. They also write pictures to `build\*.bmp` to look at. |
| `test/live.ps1` | Opens and closes the tooltip of the running program without the mouse, and prints the times and the memory in use |
| `docs/pictures.cmd` | Draws the pictures of the README again. Run it when the look changes. |

## Release a Version

1. Change both lines in `src/Version.h`, commit and push.
2. Push a tag with the same number, for example `v1.2`. GitHub builds, tests and creates a draft release.
3. Check the files of the draft, write what is new, and publish it as the latest release.

Before step 3, run the program of the draft on a real PC. While Windows Defender scans a new file, its start can hang for minutes on a busy PC. That is no fault of the program.

The names of the files must not change: the download buttons lead to `releases/latest/download/<name>`. The `AppId` in `installer/Setup.iss` must not change either, or an update becomes a second installation.

The name of the publisher is in `res/App.rc` (`CompanyName`), in `installer/Setup.iss` (`AppPublisher`) and in the `-PublisherName` of the Store package, which must be exactly the publisher display name in Partner Center. The copyright, the license and the privacy policy name the company, which is the legal owner.

## Microsoft Store

`store\package.ps1` creates the package after `build.cmd`. It needs three values from Partner Center: the app > *Product management* > *Product identity*. Microsoft signs the package. The Store asks for a privacy policy, which is [PRIVACY.md](../PRIVACY.md).

To try the package without the Store, switch on the Developer Mode of Windows, then:

```powershell
.\store\package.ps1 -IdentityName 'Test.ALPHATaskbarMonitor' -IdentityPublisher 'CN=Test' -PublisherName 'Test'
Add-AppxPackage -Register .\build\store\AppxManifest.xml
Get-AppxPackage Test.ALPHATaskbarMonitor | Remove-AppxPackage
```

The Store updates its version by itself. It closes the running program for that, and Windows starts it again (`comeBackAfterUpdate` in `StoreStartup.h`). The other versions have no update function, because the program never goes online.

Only one copy runs at a time, so exit the normal one first. An existing settings file of the normal version is used and changed by the package.

## Traps

- **Windows Runtime calls:** keep the runtime loaded with `CoIncrementMTAUsage`. Without it, the first call on a short-lived thread works and the second one hangs (`StoreStartup.h`).
- **Store version and the Run key:** Windows keeps such an entry inside the package, where nothing reads it. It needs a startup task.
- **Thermal zones:** many PCs report zones that stand still at 20 or 28 degrees. A zone counts only after its value has moved.
- **Fixed disks:** cloud drives such as Google Drive also claim to be one. A real disk is a `\Device\HarddiskVolume`.
- **GPU and clock counters:** a rate needs two readings, and a clock above the base clock needs `PDH_FMT_NOCAP100`.
- **The list of apps:** Windows needs about 50 ms for it on a PC with 1,000 processes. So it is only read while the tooltip is open, from the moment the mouse arrives, because the share of the CPU needs two readings.
- **The window in the taskbar:** pixels without any opacity let the mouse through, so every pixel has at least 1 of 255.
- **Aligning letters:** character widths include uneven empty space. Center on the visible shape, and measure drawn pixels instead of trusting the font's numbers.
- **Arabic and Hebrew Windows:** the taskbar is mirrored (`WS_EX_LAYOUTRTL`) and our window inherits that. Its text stays readable, but the taskbar then counts from the right. Calculate places on the screen, and convert them with `Widget::inside`.
- **Windows in other languages:** counters need `PdhAddEnglishCounterW`, because their names are translated.
- **The left side:** the weather button of Windows is about 150 pixels wide, much wider than its text.
- **The screen of the tests:** the test PC of GitHub has a small one. Check sizes and places with `Charts::layout` and made-up screens, not with the real one.
- **Arguments:** compare `__wargv`, not the whole command line. Windows PowerShell adds a space to it.
- **Testing with a real mouse:** a click test takes the focus from whoever is typing. Test with pictures or messages, or ask first.

## Not Tested Yet

- The start at sign-in after a restart, for the installed and the Store version
- A restart of Windows Explorer, sleep and wake-up, and remote desktop. A whole night with the PC locked and the screen off worked, but that is no sleep: in the Windows log, `SleepEntered=false` in event 507 tells the difference.
- An update of the Store version while it runs: it must come back by itself. Windows only does that after at least 60 seconds.
- High contrast and switching between dark and light while the program runs
- The left side without the weather button, a taskbar that hides itself, and scaling that changes while the program runs
- A real Arabic or Hebrew Windows. The tests use a mirrored window that stands in for its taskbar.
- The weather button in other languages: whether a longer text needs more room than the 160 pixels of `LeftMargin`
- PCs without a temperature sensor, with several disks or with several graphics cards

## Ideas

- The numbers on all monitors, not only on the main one. Often wished for in similar programs.
- Digitally signed downloads. Azure Artifact Signing is open to companies in the EU for a monthly fee.
- More languages. The program has only a few short texts, all in English.
- A version for Ubuntu. It would be a separate program: only an extension of the GNOME desktop, written in JavaScript, can show something in the top bar. That bar is too thin for three rows, new desktop versions can break extensions, and the extension website of GNOME does not accept AI-generated ones. [Astra Monitor](https://github.com/AstraExt/astra-monitor) already does much of this.
