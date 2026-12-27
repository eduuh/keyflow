<#
.SYNOPSIS
  Lets keyboards and mice reconnect without exhausting Interception's 10 slots.

.DESCRIPTION
  Windows names each keyboard \Device\KeyboardClassN and keeps counting up as
  devices reconnect. Interception only serves N = 0-9, so later devices go dead.
  This adds aliases (KeyboardClass12 -> KeyboardClass2, ...) so that a new device
  lands on a free number below 10. Nothing on disk or in the driver changes, and
  the aliases disappear when Windows restarts.

  Technique from https://github.com/hygorostrowskij/interception-driver-fix.

  Run from an elevated PowerShell. Creating the aliases needs a privilege only
  SYSTEM has, so the script runs itself through a scheduled task.

.PARAMETER Action
  Apply (default) adds the aliases until Windows restarts; Undo removes them.
  Install also re-adds them at every startup; Uninstall reverses that.
  Status changes nothing and needs no elevation.
#>
[CmdletBinding()]
param(
    [ValidateSet('Apply', 'Undo', 'Install', 'Uninstall', 'Status')][string]$Action = 'Apply',
    [int]$Limit = 1000,
    [string]$ResultPath # Internal: set when running as SYSTEM.
)
$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public static class KeyflowObjects {
    [StructLayout(LayoutKind.Sequential)]
    struct UnicodeString { public ushort Length, MaximumLength; public IntPtr Buffer; }
    [StructLayout(LayoutKind.Sequential)]
    struct ObjectAttributes {
        public int Length; public IntPtr Root, Name; public uint Attributes; public IntPtr Sd, Qos;
    }

    [DllImport("ntdll.dll")] static extern int NtCreateSymbolicLinkObject(out IntPtr h, uint access, ref ObjectAttributes oa, ref UnicodeString target);
    [DllImport("ntdll.dll")] static extern int NtOpenSymbolicLinkObject(out IntPtr h, uint access, ref ObjectAttributes oa);
    [DllImport("ntdll.dll")] static extern int NtMakeTemporaryObject(IntPtr h);
    [DllImport("ntdll.dll")] static extern int NtOpenDirectoryObject(out IntPtr h, uint access, ref ObjectAttributes oa);
    [DllImport("ntdll.dll")] static extern int NtQueryDirectoryObject(IntPtr h, IntPtr buffer, int size, bool single, bool restart, ref uint context, out uint returned);
    [DllImport("ntdll.dll")] static extern int RtlAdjustPrivilege(uint privilege, bool enable, bool thread, out bool previous);
    [DllImport("ntdll.dll")] public static extern int NtClose(IntPtr h);

    const uint Permanent = 0x10, CaseInsensitive = 0x40;
    const uint LinkAllAccess = 0xF0001, Delete = 0x10000, DirectoryQuery = 1;
    const uint SeCreatePermanentPrivilege = 16;
    public const int NameCollision = unchecked((int)0xC0000035);
    public const int TypeMismatch = unchecked((int)0xC0000024);
    public const int NotFound = unchecked((int)0xC0000034);

    static UnicodeString Str(string s) {
        return new UnicodeString {
            Length = (ushort)(s.Length * 2), MaximumLength = (ushort)(s.Length * 2 + 2),
            Buffer = Marshal.StringToHGlobalUni(s)
        };
    }

    delegate int Call(ref ObjectAttributes oa);

    static int With(string path, uint attributes, Call call) {
        var name = Str(path);
        IntPtr pointer = Marshal.AllocHGlobal(Marshal.SizeOf(typeof(UnicodeString)));
        try {
            Marshal.StructureToPtr(name, pointer, false);
            var oa = new ObjectAttributes { Name = pointer, Attributes = attributes };
            oa.Length = Marshal.SizeOf(typeof(ObjectAttributes));
            return call(ref oa);
        } finally {
            Marshal.FreeHGlobal(pointer);
            Marshal.FreeHGlobal(name.Buffer);
        }
    }

    public static int EnablePermanent() {
        bool previous;
        return RtlAdjustPrivilege(SeCreatePermanentPrivilege, true, false, out previous);
    }

    // The caller closes the handle. A non-permanent link vanishes with it.
    public static int Create(string link, string target, bool permanent, out IntPtr handle) {
        IntPtr created = IntPtr.Zero;
        var destination = Str(target);
        try {
            int status = With(link, permanent ? Permanent : 0, delegate(ref ObjectAttributes oa) {
                return NtCreateSymbolicLinkObject(out created, LinkAllAccess, ref oa, ref destination);
            });
            handle = created;
            return status;
        } finally { Marshal.FreeHGlobal(destination.Buffer); }
    }

    // Opens only symbolic links, so a real device can never be removed.
    public static int Remove(string link) {
        IntPtr handle = IntPtr.Zero;
        int status = With(link, 0, delegate(ref ObjectAttributes oa) {
            return NtOpenSymbolicLinkObject(out handle, Delete, ref oa);
        });
        if (status < 0) return status;
        status = NtMakeTemporaryObject(handle);
        NtClose(handle);
        return status;
    }

    // Returns "Type<TAB>Name" for each entry.
    public static List<string> List(string path) {
        var entries = new List<string>();
        IntPtr handle = IntPtr.Zero;
        int status = With(path, CaseInsensitive, delegate(ref ObjectAttributes oa) {
            return NtOpenDirectoryObject(out handle, DirectoryQuery, ref oa);
        });
        if (status < 0) throw new InvalidOperationException("Cannot list " + path + ": 0x" + status.ToString("X8"));
        IntPtr buffer = Marshal.AllocHGlobal(4096);
        try {
            uint context = 0, returned;
            bool restart = true;
            int size = Marshal.SizeOf(typeof(UnicodeString));
            while (NtQueryDirectoryObject(handle, buffer, 4096, true, restart, ref context, out returned) == 0) {
                restart = false;
                var name = (UnicodeString)Marshal.PtrToStructure(buffer, typeof(UnicodeString));
                var type = (UnicodeString)Marshal.PtrToStructure(IntPtr.Add(buffer, size), typeof(UnicodeString));
                entries.Add(Marshal.PtrToStringUni(type.Buffer, type.Length / 2) + "\t" + Marshal.PtrToStringUni(name.Buffer, name.Length / 2));
            }
        } finally { Marshal.FreeHGlobal(buffer); NtClose(handle); }
        return entries;
    }
}
'@

function Show-Status {
    $entries = [KeyflowObjects]::List('\Device')
    foreach ($class in 'KeyboardClass', 'PointerClass') {
        $devices = @($entries | Where-Object { $_ -match "^Device\t$class\d+$" } |
                ForEach-Object { [int]($_ -replace '^.*\D') } | Sort-Object)
        $aliases = @($entries | Where-Object { $_ -match "^SymbolicLink\t$class\d+$" }).Count
        $dead = @($devices | Where-Object { $_ -ge 10 })
        "${class}: in use [$($devices -join ', ')], aliases $aliases" +
        $(if ($dead) { "; out of Interception's reach: $($dead -join ', ') (reconnect to fix)" })
    }
}

function Invoke-Change {
    if ($Action -eq 'Apply') {
        $status = [KeyflowObjects]::EnablePermanent()
        if ($status -lt 0) { throw ('Cannot enable SeCreatePermanentPrivilege: 0x{0:X8}' -f $status) }
    }
    foreach ($class in 'KeyboardClass', 'PointerClass') {
        for ($n = 10; $n -lt $Limit; $n++) {
            $link = "\Device\$class$n"
            if ($Action -eq 'Apply') {
                $handle = [IntPtr]::Zero
                $status = [KeyflowObjects]::Create($link, "\Device\$class$($n % 10)", $true, [ref]$handle)
                if ($status -ge 0) { [void][KeyflowObjects]::NtClose($handle) }
                # A live device or an earlier alias already owns this name.
                $expected = [KeyflowObjects]::NameCollision, [KeyflowObjects]::TypeMismatch
            } else {
                $status = [KeyflowObjects]::Remove($link)
                $expected = [KeyflowObjects]::NotFound, [KeyflowObjects]::TypeMismatch
            }
            if ($status -lt 0 -and $status -notin $expected) {
                throw ('{0} failed for {1}: 0x{2:X8}' -f $Action, $link, $status)
            }
        }
    }
}

if ($Action -eq 'Status') { Show-Status; return }

if ($ResultPath) {
    try { Invoke-Change; 'OK' | Set-Content $ResultPath } catch { "$_" | Set-Content $ResultPath }
    return
}

$identity = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $identity.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this from an elevated PowerShell (Run as administrator).'
}

$startupTask = 'Keyflow keyboard slots'
$installDir = Join-Path $env:ProgramFiles 'Keyflow'
$installedScript = Join-Path $installDir 'keyboard-slots.ps1'

# Registers a SYSTEM task that runs $Script, runs it now and waits for its result.
function Invoke-SystemTask([string]$Name, [string]$Script, [string]$TaskAction, [string]$Result, [switch]$AtStartup) {
    $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$Script`" -Action $TaskAction -Limit $Limit -ResultPath `"$Result`""
    $task = @{
        TaskName = $Name
        Action   = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Argument $arguments
        # By default a task does not start on battery power.
        Settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
        User     = 'SYSTEM'
        RunLevel = 'Highest'
        Force    = $true
    }
    if ($AtStartup) { $task.Trigger = New-ScheduledTaskTrigger -AtStartup }
    Remove-Item $Result -ErrorAction Ignore
    Register-ScheduledTask @task | Out-Null
    try {
        Start-ScheduledTask -TaskName $Name
        $deadline = (Get-Date).AddSeconds(60)
        while (-not (Test-Path $Result) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 250 }
        Start-Sleep -Milliseconds 250
        $outcome = if (Test-Path $Result) { "$(Get-Content $Result -Raw)".Trim() } else { 'timed out' }
    } finally {
        if (-not $AtStartup) {
            Unregister-ScheduledTask -TaskName $Name -Confirm:$false
            Remove-Item $Result -ErrorAction Ignore
        }
    }
    if ($outcome -ne 'OK') { throw "$TaskAction failed: $outcome" }
}

$temporary = "KeyflowKeyboardSlots-$PID"
$temporaryResult = Join-Path $env:TEMP "$temporary.txt"
switch ($Action) {
    'Install' {
        # The startup task runs as SYSTEM, so its script must live where only
        # administrators can change it.
        New-Item -ItemType Directory -Force $installDir | Out-Null
        if ($PSCommandPath -ne $installedScript) { Copy-Item $PSCommandPath $installedScript -Force }
        Invoke-SystemTask $startupTask $installedScript 'Apply' (Join-Path $installDir 'keyboard-slots.log') -AtStartup
    }
    'Uninstall' {
        if (Get-ScheduledTask -TaskName $startupTask -ErrorAction Ignore) {
            Unregister-ScheduledTask -TaskName $startupTask -Confirm:$false
        }
        Invoke-SystemTask $temporary $PSCommandPath 'Undo' $temporaryResult
        Remove-Item $installedScript, (Join-Path $installDir 'keyboard-slots.log') -ErrorAction Ignore
    }
    default { Invoke-SystemTask $temporary $PSCommandPath $Action $temporaryResult }
}
"$Action succeeded."
Show-Status
