# Opens and closes the tooltip of the running program twice, and prints when each chart appeared and disappeared.
# It sends the messages of Windows for a mouse that rests and leaves, so the real mouse and the keyboard stay free.
# "T3@90" means: the tooltip and three charts are visible after 90 milliseconds. On a busy PC, everything takes longer.
$ErrorActionPreference = 'Stop'
Add-Type @'
using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;

public static class Live
{
    const int WM_MOUSEHOVER = 0x2A1, WM_MOUSELEAVE = 0x2A3;

    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string type, string title);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, int message, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);

    static IntPtr Find(IntPtr parent, string type) { return FindWindowEx(parent, IntPtr.Zero, type, null); }

    static string State(IntPtr tooltip)
    {
        int charts = 0;
        for (IntPtr window = IntPtr.Zero; (window = FindWindowEx(IntPtr.Zero, window, "AlphaTaskbarMonitorChart", null)) != IntPtr.Zero;)
            if (IsWindowVisible(window))
                charts++;
        return (IsWindowVisible(tooltip) ? "T" : "-") + charts;
    }

    static string Watch(IntPtr widget, IntPtr tooltip, int message)
    {
        string last = "", result = "";
        PostMessage(widget, message, IntPtr.Zero, IntPtr.Zero);
        for (var watch = Stopwatch.StartNew(); watch.ElapsedMilliseconds < 600; Thread.Sleep(1))
        {
            string state = State(tooltip);
            if (state != last)
                result += " " + state + "@" + watch.ElapsedMilliseconds;
            last = state;
        }
        return result;
    }

    public static string Run()
    {
        IntPtr widget = Find(Find(IntPtr.Zero, "Shell_TrayWnd"), "AlphaTaskbarMonitorWidget"), tooltip = Find(IntPtr.Zero, "AlphaTaskbarMonitorTooltip");
        if (widget == IntPtr.Zero)
            throw new Exception("ALPHA TaskbarMonitor is not running, or has just started.");
        string result = "";
        for (int i = 0; i < 2; i++)
            try { result += "open: " + Watch(widget, tooltip, WM_MOUSEHOVER) + "\n"; }
            finally { result += "close:" + Watch(widget, tooltip, WM_MOUSELEAVE) + "\n"; }
        return result;
    }
}
'@
[Live]::Run()
Get-Process ALPHA-TaskbarMonitor | ForEach-Object {
    'version {0}, running for {1:0.0} hours, {2:0.0} MB, {3} handles' -f $_.MainModule.FileVersionInfo.FileVersion, ((Get-Date) - $_.StartTime).TotalHours, ($_.PrivateMemorySize64 / 1MB), $_.HandleCount
}
