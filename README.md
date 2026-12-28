# ALPHA TaskbarMonitor

CPU, memory and temperature, right in the Windows 11 taskbar. Small, quiet, and in the same font as the clock.

<p align="center">
<a href="https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases/latest/download/ALPHA-TaskbarMonitor-Setup.exe"><img src="docs/download-setup.svg" width="300" alt="Download the installer"></a>
<a href="https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases/latest/download/ALPHA-TaskbarMonitor-Portable.zip"><img src="docs/download-portable.svg" width="300" alt="Download the portable version"></a>
</p>

Free, for Windows 11. New here? See [how to start it](#download).

| Celsius | Fahrenheit |
| :---: | :---: |
| <img src="docs/dark-celsius.png" width="380" alt="The three rows in the taskbar with the tooltip above them, in Celsius"> | <img src="docs/dark-fahrenheit.png" width="380" alt="The three rows in the taskbar with the tooltip above them, in Fahrenheit"> |

- **Three rows in the taskbar:** `C` is the CPU, `M` the memory, `T` the temperature.
- **More in the tooltip:** rest the mouse on the numbers, or click them to keep the tooltip open. It adds the CPU clock, graphics card, disks and network, and names the apps that use the most CPU and memory.
- **Charts of the last 10 minutes:** they open next to the tooltip and show the short peaks that a single number hides. The line is the peak, the area below it the average. In the menu you choose another time, from 1 minute to 1 hour, or switch them off. *Stretch* makes them as wide as the taskbar.
- **Colors when it matters:** a line turns amber above 80% and red above 90%. The temperature turns red from 100 °C.
- **Nothing important stays hidden:** an amber or red line above the numbers means that something in the tooltip is high, such as an almost full disk.
- **Looks like Windows:** it follows the dark, light and high contrast modes of your taskbar.
- **Light:** one program of less than 400 KB. No driver, no administrator rights, and it never goes online by itself.

## Charts

Rest the mouse on the numbers, and the charts open next to them. On a small screen they stand in two rows, and charts that do not fit are left out. Here the last 10 minutes, as wide as the taskbar:

<img src="docs/charts-dark.png" width="100%" alt="The tooltip and six charts above the taskbar: CPU, graphics card, memory, temperature, disk activity, upload and download">

## More Pictures

In light mode:

<img src="docs/charts-light.png" width="100%" alt="The tooltip and the six charts above the taskbar in light mode">

| Celsius | Fahrenheit |
| :---: | :---: |
| <img src="docs/light-celsius.png" width="380" alt="The same in light mode, in Celsius"> | <img src="docs/light-fahrenheit.png" width="380" alt="The same in light mode, in Fahrenheit"> |

When something is high, here the CPU and an almost full disk. The red line above the numbers says that the tooltip has more to tell:

| Celsius | Fahrenheit |
| :---: | :---: |
| <img src="docs/warning-celsius.png" width="380" alt="The CPU in amber, a nearly full disk in red and a red line above the numbers, in Celsius"> | <img src="docs/warning-fahrenheit.png" width="380" alt="The CPU in amber, a nearly full disk in red and a red line above the numbers, in Fahrenheit"> |

## Download

You need Windows 11 on a 64-bit Intel or AMD PC. The links always lead to the latest version; older ones are on the [releases page](https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases).

**Installer** - [ALPHA-TaskbarMonitor-Setup.exe](https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases/latest/download/ALPHA-TaskbarMonitor-Setup.exe)

1. Open the downloaded file.
2. Click through the few steps. You need no administrator rights.
3. The numbers appear on the left side of your taskbar.

**Portable version** - [ALPHA-TaskbarMonitor-Portable.zip](https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases/latest/download/ALPHA-TaskbarMonitor-Portable.zip)

1. Right-click the downloaded file and choose *Extract All*. Pick a folder where it can stay.
2. Open that folder and double-click *ALPHA-TaskbarMonitor*.
3. The numbers appear on the left side of your taskbar. All settings stay in that folder.

### Windows Shows a Warning?

The files are not digitally signed yet, so Windows may say "Windows protected your PC" at the first start. If you downloaded them from this page, click **More info** and then **Run anyway**. On PCs with Smart App Control switched on, Windows blocks unsigned programs without this choice.

For experts: the checksums are in [SHA256SUMS.txt](https://github.com/ALPHA-3000/ALPHA-TaskbarMonitor/releases/latest/download/SHA256SUMS.txt), and `gh attestation verify <file> --owner ALPHA-3000` proves that GitHub built a file from this source code.

## Use

- **Rest the mouse on the numbers:** opens the tooltip and the charts.
- **Click:** keeps them open. Click again, press Esc or click elsewhere to close it.
- **Double-click:** opens Task Manager. To see its graphs at once, set *Settings > Default start page* in Task Manager to *Performance*.
- **Right-click:** opens the menu. There you choose the side of the taskbar, Celsius or Fahrenheit, the time of the charts, and whether the tooltip shows the top apps and high values get a color.

The line above the numbers appears at once for a full disk. A busy graphics card or disk must stay above the limit for ten seconds, so short peaks do not count.

**It starts with Windows by default.** You can switch that off in the menu with *Start With Windows*.

## Remove

- **Installed version:** Windows *Settings > Apps > Installed apps*. This also removes the settings and the startup entry.
- **Portable version:** switch off *Start With Windows* in the menu, choose *Exit*, and delete the folder.

## Where the Values Come From

Everything is read from Windows itself, once a second.

| Value | Source |
| --- | --- |
| CPU | Busy time of all processors |
| CPU clock | Average of all cores, next to the number of physical cores |
| Memory | Physical memory in use |
| Temperature | The hottest thermal zone that Windows reports, usually the processor |
| GPU | The busiest engine of the graphics card, as in Task Manager |
| Disk Activity | How busy the busiest disk is, not how full |
| Disk C, D, ... | Used and total space of every built-in or external disk, without USB sticks, network and cloud drives |
| Traffic | Up and down together since midnight, while the program was running |
| Upload, Download | The traffic of the day in this direction, then the current speed. Only real network adapters count, so VPN traffic is not counted twice. |
| Top CPU, Top Memory | The app that uses the most right now. All its processes count together, so a browser is one app. Only read while the tooltip is open. |

## Good to Know

- **No temperature?** Not every PC reports one to Windows without a special driver. Some report a value that never changes. The program leaves the row out in both cases instead of showing a wrong number.
- **No animations?** The charts open and close one after the other. If you switch off *Animation effects* in the accessibility settings of Windows, they appear all at once.
- **Several monitors:** the numbers appear on the main taskbar only.
- **Taskbar icons on the left:** then only the right side has room for the numbers.
- **Windows in another language:** works the same, and the names of apps appear in any script. The texts of the program itself are in English. Arabic and Hebrew Windows mirror the taskbar, so there the numbers appear on the right side.

A few settings are only in the file `settings.ini`. It is in `%LOCALAPPDATA%\ALPHA-TaskbarMonitor`, or next to the program in the portable version. Exit the program before you edit it.

| Section and key | Meaning |
| --- | --- |
| `[Widget]` `LeftMargin=160` | Free space for the weather button, on the side without the clock, in pixels at 100% scaling |
| `[Temperature]` `ThermalZone=` | The end of a thermal zone's name, to use that one instead of the hottest |

## Build It Yourself

You need Visual Studio or its free Build Tools with the C++ workload.

```bat
build.cmd
```

This creates `build\ALPHA-TaskbarMonitor.exe` and runs the tests. `package.ps1` also creates the downloads; the setup file needs [Inno Setup](https://jrsoftware.org/isinfo.php). There are no other dependencies. More for developers: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Privacy

The program collects nothing and sends nothing. See the [privacy policy](PRIVACY.md).

## License

[MIT](LICENSE)
