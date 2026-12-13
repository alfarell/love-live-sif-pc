# shadPS4 capture helper (M4/G0/M8 method, rebuilt for M10). Keys go only to the shadPS4 window (PostMessage);
# pictures are only of that window (PrintWindow). Never global input, never a screen capture.
#   start [PATCH.xml]          launch the user's shadPS4 build (see $exe) in work\shadps4-run (needs its user\ folder,
#                              so the user's %APPDATA%\shadPS4 is never used)
#   key NAME [holdMs]          one key press; NAME: cross circle triangle square l1 r1 l2 r2 options up down left right
#   keys NAME,NAME,... [gapMs] several presses in a row
#   shot FILE.png              one picture of the window
#   series DIR COUNT GAPMS     COUNT pictures, GAPMS apart, named NNNN_<ms since start>.jpg
#   stop                       close the shadPS4 window (WM_CLOSE)
param([Parameter(Mandatory)][string]$Cmd, [string]$A, [string]$B, [string]$C)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)   # project root
$run = Join-Path $root 'work\shadps4-run'
# The user's own build under work\ref\shadPS4 (read-only; it renders the 3D models correctly). The old work\shadps4-build drew them black.
# shadPS4 keeps its data in <working folder>\user (src/common/path_util.cpp), so nothing is written next to the exe.
$exe = Join-Path $root 'work\ref\shadPS4\Build\x64-Clang-Release\shadps4.exe'
$game = Join-Path $root 'work\game\CUSA24620\eboot.bin'

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Drawing; using System.Drawing.Imaging;
public static class Shad {
  [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  static IntPtr Lp(uint vk, bool up, bool ext) {
    uint sc = MapVirtualKey(vk, 0);
    uint l = 1u | (sc << 16) | (ext ? 1u << 24 : 0u);
    if (up) l |= (1u << 30) | (1u << 31);
    return (IntPtr)(int)l;
  }
  public static void Key(IntPtr h, uint vk, bool ext, int holdMs) {
    PostMessage(h, 0x100, (IntPtr)vk, Lp(vk, false, ext));
    System.Threading.Thread.Sleep(holdMs);
    PostMessage(h, 0x101, (IntPtr)vk, Lp(vk, true, ext));
  }
  public static void Close(IntPtr h) { PostMessage(h, 0x10, IntPtr.Zero, IntPtr.Zero); }
  public static Bitmap Shot(IntPtr h) {
    RECT r; GetClientRect(h, out r);
    int w = Math.Max(1, r.R - r.L), ht = Math.Max(1, r.B - r.T);
    Bitmap bmp = new Bitmap(w, ht, PixelFormat.Format32bppArgb);
    using (Graphics g = Graphics.FromImage(bmp)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 3); g.ReleaseHdc(dc); }
    return bmp;
  }
}
'@

# shadPS4's keyboard bindings (work\shadps4-run\user\input_config\default.ini)
$vk = @{ cross = 0x4E; circle = 0x42; triangle = 0x43; square = 0x56; l1 = 0x51; r1 = 0x55; l2 = 0x45; r2 = 0x4F
         options = 0x0D; touchpad = 0x20; up = 0x26; down = 0x28; left = 0x25; right = 0x27 }
$ext = @('up', 'down', 'left', 'right')

function Window {
    $p = Get-Process shadps4 -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $p) { throw 'no shadPS4 window' }
    $p.MainWindowHandle
}
function Press([string]$name, [int]$hold) {
    if (-not $vk.ContainsKey($name)) { throw "unknown key $name" }
    [Shad]::Key((Window), [uint32]$vk[$name], $ext -contains $name, $hold)
}

switch ($Cmd) {
    'start' {
        if (-not (Test-Path (Join-Path $run 'user'))) { throw "missing $run\user: refusing to start (it would use %APPDATA%\shadPS4)" }
        if (Get-Process shadps4 -ErrorAction SilentlyContinue) { throw 'shadPS4 is already running' }
        $args2 = @('-g', "`"$game`"")
        if ($A) { $args2 += @('-p', "`"$((Resolve-Path $A).Path)`"") }   # optional patch XML (shadPS4 memory patcher)
        $p = Start-Process -FilePath $exe -ArgumentList $args2 -WorkingDirectory $run -PassThru
        Set-Content -Path (Join-Path $run 'pid.txt') -Value $p.Id
        "started pid $($p.Id)"
    }
    'key' { Press $A ($(if ($B) { [int]$B } else { 80 })) }
    'keys' {
        $gap = if ($B) { [int]$B } else { 400 }
        foreach ($k in $A.Split(',')) { Press $k.Trim() 80; Start-Sleep -Milliseconds $gap }
    }
    'shot' { $bmp = [Shad]::Shot((Window)); $bmp.Save($A, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose(); "saved $A" }
    'series' {
        New-Item -ItemType Directory -Force $A | Out-Null
        $h = Window; $sw = [Diagnostics.Stopwatch]::StartNew()
        for ($i = 0; $i -lt [int]$B; $i++) {
            $bmp = [Shad]::Shot($h)
            $bmp.Save((Join-Path $A ('{0:D4}_{1:D6}.jpg' -f $i, $sw.ElapsedMilliseconds)), [System.Drawing.Imaging.ImageFormat]::Jpeg)
            $bmp.Dispose()
            $next = ($i + 1) * [int]$C
            $wait = $next - $sw.ElapsedMilliseconds
            if ($wait -gt 0) { Start-Sleep -Milliseconds $wait }
        }
        "$B pictures in $A"
    }
    'stop' { [Shad]::Close((Window)); 'close sent' }
    'run' {
        # a sequence file, one step per line: wait MS | key NAME [holdMs] | keys A,B,.. [gapMs] | shot FILE | series DIR N GAPMS
        foreach ($line in Get-Content $A) {
            $t = $line.Trim()
            if (-not $t -or $t.StartsWith('#')) { continue }
            $op, $rest = $t -split '\s+', 2
            switch ($op) {
                'wait' { Start-Sleep -Milliseconds ([int]$rest) }
                'shot' { & $PSCommandPath shot $rest }
                'series' { $m = [regex]::Match($rest, '^(.*)\s+(\d+)\s+(\d+)$'); & $PSCommandPath series $m.Groups[1].Value $m.Groups[2].Value $m.Groups[3].Value }
                default { $w = @($op) + @($rest -split '\s+' | Where-Object { $_ }); & $PSCommandPath @w }
            }
        }
    }
    default { throw "unknown command $Cmd" }
}
