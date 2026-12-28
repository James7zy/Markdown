# Runs in the Windows VM, started by scripts/test-windows-vm.sh: the unit tests and the GUI self-test, natively.
# Works in a temporary folder and removes it; installs nothing and stops only the programs it started. ASCII only.
$share = Split-Path -Parent $MyInvocation.MyCommand.Path
$host.UI.RawUI.WindowTitle = 'markdow gate'
$enc = New-Object Text.UTF8Encoding $false
$work = Join-Path $env:LOCALAPPDATA "Temp\markdow-gate-$PID"
function Say($text) { [IO.File]::AppendAllText("$share\out\result.txt", "$text`n", $enc); Write-Host $text }
function Run($exe, $arguments, $seconds, $log, $tick, $pause = 200) {  # its exit code, or "timeout"
  $o = @{ FilePath = $exe; PassThru = $true; WorkingDirectory = $work }
  if ($arguments) { $o.ArgumentList = $arguments }
  if ($log) { $o.RedirectStandardOutput = $log; $o.RedirectStandardError = "$log.err"; $o.NoNewWindow = $true }
  $p = Start-Process @o; $null = $p.Handle; $clock = [Diagnostics.Stopwatch]::StartNew()
  try {
    while (-not $p.HasExited -and $clock.Elapsed.TotalSeconds -lt $seconds) { if ($tick) { & $tick }; Start-Sleep -Milliseconds $pause }
    if ($p.HasExited) { return $p.ExitCode }
    return 'timeout'
  } finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id } }
}
$key = 'HKCU:\Software\markdow-self-test'  # the self-test's own settings
$text = Get-Clipboard -Raw -ErrorAction SilentlyContinue  # the self-test copies and pastes; text is put back, other contents are lost
try {
  Remove-Item -Recurse $key -ErrorAction SilentlyContinue  # left by a run that was cut off
  Say "started $([Environment]::OSVersion.Version)"
  New-Item -ItemType Directory -Force $work, "$share\out\shots" | Out-Null
  Copy-Item "$share\gate.zip" $work
  Add-Type -AssemblyName System.IO.Compression.FileSystem, System.Drawing, System.Windows.Forms
  [IO.Compression.ZipFile]::ExtractToDirectory("$work\gate.zip", $work)
  foreach ($exe in 'markdow-unit', 'markdow-replace-allocation', 'markdow-source-runs-allocation') {
    $rc = Run "$work\bin\$exe.exe" $null 180 "$work\$exe.log"
    Copy-Item "$work\$exe.log", "$work\$exe.log.err" "$share\out"
    Say "rc $exe $rc"
  }
  $script = [IO.File]::ReadAllText("$work\fx\script.txt", $enc).Replace('@DIR@', ("$work\fx" -replace '\\', '/'))
  [IO.File]::WriteAllText("$work\fx\script.txt", $script, $enc)
  [IO.File]::WriteAllText("$work\gui.log", '')
  $seen = @{}
  $rc = Run "$work\bin\markdow.exe" @('--self-test', "`"$work\fx\script.txt`"", "`"$work\gui.log`"") 420 $null {
    $f = [IO.File]::Open("$work\gui.log", 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $f, $enc; $log = $r.ReadToEnd(); $r.Close()
    foreach ($m in [regex]::Matches($log, '(?m)^shot ([a-z0-9-]+)\r?$')) {
      $n = $m.Groups[1].Value; if ($seen[$n]) { continue }; $seen[$n] = 1
      $b = New-Object Drawing.Bitmap ([Windows.Forms.Screen]::PrimaryScreen.Bounds.Width), ([Windows.Forms.Screen]::PrimaryScreen.Bounds.Height)
      $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen(0, 0, 0, 0, $b.Size); $b.Save("$share\out\shots\$n.png"); $g.Dispose(); $b.Dispose()
    }
  }
  Copy-Item "$work\gui.log" "$share\out"
  Say "rc markdow $rc"
  foreach ($pair in @('preview.md', 'out\complete.md'), @('expected.md', 'out\recovered.md')) {  # as test-gui.sh compares them
    $a, $b = $pair | ForEach-Object { (Get-FileHash "$work\fx\$_" -ErrorAction SilentlyContinue).Hash }
    Say "bytes $($pair[1]) $(if ($a -and $a -eq $b) { 'same' } else { 'DIFFERENT' })"
  }
  # It cleans up after itself, but not when it is stopped, here for taking too long or earlier.
  function Restore { $back = Run "$work\bin\markdow-starts.exe" @('--restore') 20 $null; if ("$back" -ne '0') { Say "the settings were not put back: $back" } }
  Restore
  $mine = @("$env:LOCALAPPDATA\markdow", 'HKCU:\Software\markdow' | Where-Object { -not (Test-Path $_) })
  $rc = Run "$work\bin\markdow-starts.exe" @("`"$work\bin\markdow.exe`"", "`"$work`"") 600 "$work\markdow-starts.log"
  Copy-Item "$work\markdow-starts.log", "$work\markdow-starts.log.err" "$share\out"
  if ("$rc" -notin '0', '1', '2') {
    Start-Sleep 3; Restore
    $mine | Where-Object { Test-Path $_ } | Remove-Item -Recurse -Force
  }
  Say "rc markdow-starts $rc"
  if (Test-Path "$work\bin\markdow-large.exe") {  # only with --large
    $rc = Run "$work\bin\markdow-large.exe" @("`"$work\bin\markdow.exe`"", "`"$work`"") 400 "$work\markdow-large.log"
    Copy-Item "$work\markdow-large.log", "$work\markdow-large.log.err" "$share\out"
    Say "rc markdow-large $rc"
  }
  # A start with the dark theme in front of black: the brightest of some points on the screen, from the start on (MKD-89).
  try {
    [IO.File]::WriteAllText("$work\dark.txt", "pause 1500`nquit`n"); [IO.File]::WriteAllText("$work\dark.log", '')
    Add-Type -Namespace Gate -Name Front -MemberDefinition '[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p); [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(long p); [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y); [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, int d, IntPtr e);'
    function Owner($window) { [uint32]$id = 0; $null = [Gate.Front]::GetWindowThreadProcessId($window, [ref]$id); (Get-Process -Id $id -ErrorAction SilentlyContinue).Name }
    foreach ($try in 1, 2) {
      $null = New-Item -Force "$key\Settings"; Set-ItemProperty "$key\Settings" Theme 2 -Type DWord  # the self-test removes it at its end
      $black = New-Object Windows.Forms.Form -Property @{ BackColor = 'Black'; FormBorderStyle = 'None'; WindowState = 'Maximized' }
      $black.TopMost = $try -eq 2  # the second time above everything until it is clicked, which Windows never refuses the front
      $black.Show(); $black.Activate(); foreach ($i in 1..10) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 50 }
      $front = [Gate.Front]::GetForegroundWindow() -eq $black.Handle
      if ($try -eq 2) {
        $there = [Gate.Front]::WindowFromPoint(400 + 300 * 4294967296)  # never click on another program
        if ($there -eq $black.Handle) { $null = [Gate.Front]::SetCursorPos(400, 300); [Gate.Front]::mouse_event(2, 0, 0, 0, 0); [Gate.Front]::mouse_event(4, 0, 0, 0, 0) }
        else { Say "above black at the dark start: $(Owner $there)" }
        foreach ($i in 1..6) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 50 }; $black.TopMost = $false
      }
      $b = New-Object Drawing.Bitmap 600, 300; $g = [Drawing.Graphics]::FromImage($b); $light = @(); $over = $null; $above = @()
      $ended = Run "$work\bin\markdow.exe" @('--self-test', "`"$work\dark.txt`"", "`"$work\dark.log`"", 'shown') 20 $null {
        $g.CopyFromScreen(400, 300, 0, 0, $b.Size)
        $script:light += (@(50, 300, 550) | ForEach-Object { $x = $_; 20, 150, 280 | ForEach-Object { $b.GetPixel($x, $_).G } } | Measure-Object -Maximum).Maximum
        if ($light.Count -eq 1 -and $light[0] -notin 0, 30) { $script:above = @(450, 700, 950 | ForEach-Object { $x = $_; 320, 450, 580 | ForEach-Object { Owner ([Gate.Front]::WindowFromPoint($x + $_ * 4294967296)) } } | Sort-Object -Unique) }
        if ($light.Count -eq 10) { $script:over = Owner ([Gate.Front]::GetForegroundWindow()) }
      } 5
      # Once more only if the first picture, taken while ours is still starting, is neither of black nor of the dark window, and what was
      # there then was not ours.
      if ("$ended" -ne '0' -or $light[0] -in 0, 30 -or $above -contains 'markdow') { break }
      Say "covered at the dark start: brightness $($light[0]), brightest $(($light | Measure-Object -Maximum).Maximum), of the window $(@($light | Where-Object { $_ -eq 30 }).Count) of $($light.Count), black was in front $front, above it $($above -join ' '), in front meanwhile $over"; $black.Close()
    }
    Say "dark start rc $ended, first $($light[0]), brightest $(($light | Measure-Object -Maximum).Maximum), pictures $($light.Count), of the window $(@($light | Where-Object { $_ -eq 30 }).Count)"
  } catch { Say "dark start $_" } finally { if ($black) { $black.Close() } }
} catch { Say "error $_" }
Remove-Item -Recurse $key -ErrorAction SilentlyContinue
if ($text) { Set-Clipboard $text -ErrorAction SilentlyContinue }
Set-Location $env:TEMP
for ($i = 0; $i -lt 40 -and (Test-Path $work); ++$i) {  # a program that has just ended may still be looked at
  Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
  if (Test-Path $work) { Start-Sleep -Milliseconds 500 }
}
Say $(if (Test-Path $work) { "left $work" } else { 'clean' })
Say 'finished'
