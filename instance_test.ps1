# The test executable uses an isolated tray class, mutex, storage and silent driver.
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path (Join-Path $PSScriptRoot 'build\ui_test.exe')).Path
if (Get-Process ui_test -ErrorAction SilentlyContinue | Where-Object Path -EQ $exe) {
    throw 'Finish the other silent UI tests before running the instance check.'
}
Add-Type -AssemblyName Accessibility
Add-Type -CompilerOptions '/nowarn:1701' -ReferencedAssemblies ([Accessibility.IAccessible].Assembly.Location) -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class DriftWindows {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, string title);
    [DllImport("user32.dll")]
    static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    public static IntPtr Locate(int id, string name) {
        IntPtr w = IntPtr.Zero;
        while ((w = FindWindowEx(IntPtr.Zero, w, name, null)) != IntPtr.Zero) {
            int owner;
            GetWindowThreadProcessId(w, out owner);
            if (owner == id) return w;
        }
        return IntPtr.Zero;
    }
    [DllImport("user32.dll")]
    public static extern IntPtr GetDlgItem(IntPtr panel, int child);
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr panel);
    [DllImport("oleacc.dll")]
    static extern int AccessibleObjectFromWindow(IntPtr w, uint id, ref Guid guid,
        [MarshalAs(UnmanagedType.Interface)] out Accessibility.IAccessible accessible);
    public static string Describe(IntPtr w, int expectedRole) {
        Guid guid = typeof(Accessibility.IAccessible).GUID;
        Accessibility.IAccessible node;
        int result = AccessibleObjectFromWindow(w, 0xfffffffc, ref guid, out node);
        Marshal.ThrowExceptionForHR(result);
        string name = node.get_accName(0);
        int role = (int)node.get_accRole(0);
        if (string.IsNullOrEmpty(name) || role != expectedRole)
            throw new Exception("Unexpected accessible role " + role + " for " + name);
        return name;
    }
}
"@

function Invoke-DriftTestInstance([string]$flag) {
    $child = Start-Process -FilePath $exe -ArgumentList "--instance $flag" -PassThru -WindowStyle Hidden
    if (!$child.WaitForExit(5000) -or $child.ExitCode -ne 0) { throw "Second process failed $flag" }
}

$watch = [Diagnostics.Stopwatch]::StartNew()
$first = Start-Process -FilePath $exe -ArgumentList '--instance --portable' -PassThru -WindowStyle Hidden
try {
    while ([DriftWindows]::Locate($first.Id,'DriftSound.Test.3') -eq [IntPtr]::Zero) {
        if ($first.HasExited -or $watch.ElapsedMilliseconds -gt 5000) { throw 'Test host unavailable' }
        Start-Sleep -Milliseconds 10
    }
    "First tray window detected after $($watch.ElapsedMilliseconds) ms, including process launch."
    Invoke-DriftTestInstance '--startup'
    if ([DriftWindows]::Locate($first.Id,'DriftSound.Controls.1') -ne [IntPtr]::Zero) { throw 'Startup opened controls' }
    Invoke-DriftTestInstance ''
    $watch.Restart()
    do {
        $panel = [DriftWindows]::Locate($first.Id,'DriftSound.Controls.1')
        if ($watch.ElapsedMilliseconds -gt 5000) { throw 'Second launch did not open controls' }
        Start-Sleep -Milliseconds 20
    } until ($panel -ne [IntPtr]::Zero -and [DriftWindows]::GetDlgItem($panel,109) -ne [IntPtr]::Zero)
    if ([DriftWindows]::IsWindowVisible($panel)) { throw 'Expected offscreen controls' }
    if ($first.HasExited) { throw 'Original process exited' }
    'Second ordinary launch opened the original hidden controls. Duplicate startup stayed in the tray.'
    foreach ($id in 109,110,200,206,220,221) {
        $handle = [DriftWindows]::GetDlgItem($panel,$id)
        $role = if ($id -ge 220) { 51 } else { 43 }
        "$id $([DriftWindows]::Describe($handle,$role))"
    }
} finally {
    if (!$first.HasExited) {
        $watch.Restart()
        Invoke-DriftTestInstance '--quit'
        if (!$first.WaitForExit(5000) -or $first.ExitCode -ne 0) { throw 'Test process failed to exit' }
        "Test quit completed in $($watch.ElapsedMilliseconds) ms, including command launch."
    }
}
