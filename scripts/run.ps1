# scripts/run.ps1 - configure, build, run and pretty-print oop_tests / oop_bench.
# Compatible with Windows PowerShell 5.1 and PowerShell 7+.

$ErrorActionPreference = 'Continue'
$inv = [System.Globalization.CultureInfo]::InvariantCulture

function Show-Usage {
    Write-Output "Usage:"
    Write-Output "  scripts/run.ps1 test [-NoColor]"
    Write-Output "  scripts/run.ps1 bench [-NoColor]"
    Write-Output "Options:"
    Write-Output "  -NoColor, --no-color   Disable ANSI colors"
    Write-Output "  -Color, --color        Force ANSI colors"
}

# ---- Argument parsing -------------------------------------------------------

$command = $null
$colorPref = $null   # $null = auto, $true = force on, $false = force off

foreach ($rawArg in $args) {
    $a = [string]$rawArg
    $lower = $a.ToLowerInvariant()
    if ($lower -eq 'test' -or $lower -eq 'bench') {
        if ($null -ne $command) {
            Write-Output "error: only one command may be given"
            Show-Usage
            exit 2
        }
        $command = $lower
    } elseif ($lower -eq '-nocolor' -or $lower -eq '--no-color') {
        $colorPref = $false
    } elseif ($lower -eq '-color' -or $lower -eq '--color') {
        $colorPref = $true
    } else {
        Write-Output "error: unknown argument '$a'"
        Show-Usage
        exit 2
    }
}

if ($null -eq $command) {
    Show-Usage
    exit 2
}

# ---- Colors -----------------------------------------------------------------

function Test-OutputRedirected {
    try {
        return [bool][Console]::IsOutputRedirected
    } catch {
        return $false
    }
}

$useColor = $true
if ($null -ne $colorPref) {
    $useColor = [bool]$colorPref
} else {
    if (-not [string]::IsNullOrEmpty($env:NO_COLOR)) {
        $useColor = $false
    } elseif (Test-OutputRedirected) {
        $useColor = $false
    }
}

$esc = [char]27
$bold = ""
$reset = ""
$red = ""
$green = ""
$cyan = ""
$yellow = ""
$magenta = ""
if ($useColor) {
    $bold = "${esc}[1m"
    $reset = "${esc}[0m"
    $red = "${esc}[31m"
    $green = "${esc}[32m"
    $cyan = "${esc}[36m"
    $yellow = "${esc}[33m"
    $magenta = "${esc}[35m"
}

# ---- Helpers ----------------------------------------------------------------

function Unescape-Field {
    param([string]$Text)
    if ($null -eq $Text) { return "" }
    $sb = New-Object System.Text.StringBuilder
    $i = 0
    $n = $Text.Length
    while ($i -lt $n) {
        $ch = $Text[$i]
        if ($ch -eq '\' -and ($i + 1) -lt $n) {
            $next = $Text[$i + 1]
            if ($next -eq '\') { [void]$sb.Append('\'); $i += 2; continue }
            if ($next -eq 't') { [void]$sb.Append([char]9); $i += 2; continue }
            if ($next -eq 'n') { [void]$sb.Append([char]10); $i += 2; continue }
            if ($next -eq 'r') { [void]$sb.Append([char]13); $i += 2; continue }
        }
        [void]$sb.Append($ch)
        $i++
    }
    return $sb.ToString()
}

function ConvertTo-DoubleInv {
    param([string]$Text)
    $v = 0.0
    if ([double]::TryParse($Text, [System.Globalization.NumberStyles]::Float, $inv, [ref]$v)) {
        return $v
    }
    return $null
}

function ConvertTo-IntInv {
    param([string]$Text)
    $v = 0
    if ([int]::TryParse($Text, [System.Globalization.NumberStyles]::Integer, $inv, [ref]$v)) {
        return $v
    }
    return $null
}

function Format-Seconds {
    param([double]$Ns)
    $s = $Ns / 1000000000.0
    return [string]::Format($inv, '{0:F3}s', $s)
}

function Find-Executable {
    param([string]$BuildDir, [string]$Name)
    $candidates = @(
        (Join-Path -Path $BuildDir -ChildPath ($Name + '.exe')),
        (Join-Path -Path $BuildDir -ChildPath $Name),
        (Join-Path -Path (Join-Path -Path $BuildDir -ChildPath 'Debug') -ChildPath ($Name + '.exe')),
        (Join-Path -Path (Join-Path -Path $BuildDir -ChildPath 'Debug') -ChildPath $Name),
        (Join-Path -Path (Join-Path -Path $BuildDir -ChildPath 'Release') -ChildPath ($Name + '.exe')),
        (Join-Path -Path (Join-Path -Path $BuildDir -ChildPath 'Release') -ChildPath $Name)
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) {
            return $c
        }
    }
    return $null
}

function Write-DetailMessage {
    param([string]$Message)
    if ($null -eq $Message) { return }
    $msgLines = $Message -split "`r?`n"
    foreach ($ml in $msgLines) {
        $m = $ml.TrimEnd("`r")
        Write-Output ("    {0}{1}{2}" -f $red, $m, $reset)
    }
}

# ---- Repo root / build configuration ----------------------------------------

$scriptDir = $PSScriptRoot
if ([string]::IsNullOrEmpty($scriptDir)) {
    $scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
}
$root = [System.IO.Path]::GetFullPath((Split-Path -Parent $scriptDir))

if ($command -eq 'test') {
    $buildDir = Join-Path -Path $root -ChildPath 'build'
    $config = 'Debug'
    $exeName = 'oop_tests'
} else {
    $buildDir = Join-Path -Path $root -ChildPath 'build-release'
    $config = 'Release'
    $exeName = 'oop_bench'
}

# ---- Configure & build ------------------------------------------------------

if ($null -eq (Get-Command cmake -ErrorAction SilentlyContinue)) {
    [Console]::Error.WriteLine("run.ps1: cmake was not found on PATH")
    exit 1
}

$configureCode = 0
try {
    & cmake -S $root -B $buildDir "-DCMAKE_BUILD_TYPE=$config"
    $configureCode = $LASTEXITCODE
} catch {
    [Console]::Error.WriteLine("run.ps1: failed to run cmake configure: " + $_.Exception.Message)
    exit 1
}
if ($configureCode -ne 0) {
    exit $configureCode
}

$buildCode = 0
try {
    & cmake --build $buildDir --config $config
    $buildCode = $LASTEXITCODE
} catch {
    [Console]::Error.WriteLine("run.ps1: failed to run cmake build: " + $_.Exception.Message)
    exit 1
}
if ($buildCode -ne 0) {
    exit $buildCode
}

# ---- Locate executable ------------------------------------------------------

$exe = Find-Executable -BuildDir $buildDir -Name $exeName
if ($null -eq $exe) {
    [Console]::Error.WriteLine(("run.ps1: could not find executable '{0}' under '{1}'" -f $exeName, $buildDir))
    exit 1
}

# ---- Run --------------------------------------------------------------------

$outFile = [System.IO.Path]::GetTempFileName()
$errFile = [System.IO.Path]::GetTempFileName()
$code = 1
$runFailed = $false

try {
    Push-Location -LiteralPath $root
    try {
        & $exe '--machine' > $outFile 2> $errFile
        $code = $LASTEXITCODE
        if ($null -eq $code) { $code = 1 }
    } catch {
        [Console]::Error.WriteLine(("run.ps1: failed to run '{0}': {1}" -f $exe, $_.Exception.Message))
        $code = 1
        $runFailed = $true
    } finally {
        Pop-Location
    }

    if (-not $runFailed) {
        $outLines = @(Get-Content -LiteralPath $outFile -ErrorAction SilentlyContinue)
        $sawSummary = $false

        if ($command -eq 'test') {
            $pendingDetails = New-Object System.Collections.ArrayList

            foreach ($rawLine in $outLines) {
                if ($null -eq $rawLine) { continue }
                $line = ([string]$rawLine).TrimEnd("`r")
                if ($line.Length -eq 0) { continue }
                $parts = $line.Split("`t")
                $tag = $parts[0]

                if ($tag -eq 'OOP_TEST_RUN') {
                    $name = ""
                    if ($parts.Length -ge 2) { $name = Unescape-Field $parts[1] }
                    Write-Output ("{0}{1}RUN  {2}{3}" -f $bold, $cyan, $name, $reset)
                } elseif ($tag -eq 'OOP_TEST_DETAIL') {
                    $msg = ""
                    if ($parts.Length -ge 2) {
                        $rest = ($parts[1..($parts.Length - 1)]) -join "`t"
                        $msg = Unescape-Field $rest
                    }
                    [void]$pendingDetails.Add($msg)
                } elseif ($tag -eq 'OOP_TEST_PASS' -or $tag -eq 'OOP_TEST_FAIL') {
                    $name = ""
                    if ($parts.Length -ge 2) { $name = Unescape-Field $parts[1] }
                    $elapsed = 0.0
                    if ($parts.Length -ge 3) {
                        $parsed = ConvertTo-DoubleInv $parts[2]
                        if ($null -ne $parsed) { $elapsed = $parsed }
                    }
                    $secText = Format-Seconds $elapsed
                    if ($tag -eq 'OOP_TEST_PASS') {
                        Write-Output ("{0}{1}PASS {2} ({3}){4}" -f $bold, $green, $name, $secText, $reset)
                    } else {
                        Write-Output ("{0}{1}FAIL {2} ({3}){4}" -f $bold, $red, $name, $secText, $reset)
                    }
                    foreach ($detail in $pendingDetails) {
                        Write-DetailMessage ([string]$detail)
                    }
                    $pendingDetails.Clear()
                } elseif ($tag -eq 'OOP_TEST_SUMMARY') {
                    $total = 0
                    $passed = 0
                    $failed = 0
                    $totalNs = 0.0
                    if ($parts.Length -ge 2) {
                        $v = ConvertTo-IntInv $parts[1]
                        if ($null -ne $v) { $total = $v }
                    }
                    if ($parts.Length -ge 3) {
                        $v = ConvertTo-IntInv $parts[2]
                        if ($null -ne $v) { $passed = $v }
                    }
                    if ($parts.Length -ge 4) {
                        $v = ConvertTo-IntInv $parts[3]
                        if ($null -ne $v) { $failed = $v }
                    }
                    if ($parts.Length -ge 5) {
                        $v = ConvertTo-DoubleInv $parts[4]
                        if ($null -ne $v) { $totalNs = $v }
                    }
                    $timeText = Format-Seconds $totalNs
                    $summaryText = "Summary: {0} passed, {1} failed, {2} total in {3}" -f $passed, $failed, $total, $timeText
                    Write-Output ""
                    if ($failed -eq 0) {
                        Write-Output ("{0}{1}{2}{3}" -f $bold, $green, $summaryText, $reset)
                    } else {
                        Write-Output ("{0}{1}{2}{3}" -f $bold, $red, $summaryText, $reset)
                    }
                    $sawSummary = $true
                } elseif ($tag -eq 'OOP_TEST') {
                    # protocol header; nothing to print
                } else {
                    Write-Output $line
                }
            }

            foreach ($detail in $pendingDetails) {
                Write-DetailMessage ([string]$detail)
            }
        } else {
            $groupCount = 0
            foreach ($rawLine in $outLines) {
                if ($null -eq $rawLine) { continue }
                $line = ([string]$rawLine).TrimEnd("`r")
                if ($line.Length -eq 0) { continue }
                $parts = $line.Split("`t")
                $tag = $parts[0]

                if ($tag -eq 'OOP_BENCH_GROUP') {
                    $title = ""
                    if ($parts.Length -ge 2) {
                        $title = Unescape-Field (($parts[1..($parts.Length - 1)]) -join "`t")
                    }
                    if ($groupCount -gt 0) { Write-Output "" }
                    Write-Output ("{0}{1}== {2} =={3}" -f $bold, $cyan, $title, $reset)
                    $groupCount++
                } elseif ($tag -eq 'OOP_BENCH_CASE') {
                    $name = ""
                    if ($parts.Length -ge 2) { $name = Unescape-Field $parts[1] }
                    $nsVal = 0.0
                    $mopsVal = 0.0
                    if ($parts.Length -ge 3) {
                        $v = ConvertTo-DoubleInv $parts[2]
                        if ($null -ne $v) { $nsVal = $v }
                    }
                    if ($parts.Length -ge 4) {
                        $v = ConvertTo-DoubleInv $parts[3]
                        if ($null -ne $v) { $mopsVal = $v }
                    }
                    $shown = $nsVal
                    $unit = 'ns'
                    $unitColor = $cyan
                    if ($shown -ge 1000.0) {
                        $shown /= 1000.0
                        $unit = 'us'
                        $unitColor = $green
                    }
                    if ($shown -ge 1000.0) {
                        $shown /= 1000.0
                        $unit = 'ms'
                        $unitColor = $yellow
                    }
                    if ($shown -ge 1000.0) {
                        $shown /= 1000.0
                        $unit = 's'
                        $unitColor = $magenta
                    }
                    $nsText = $shown.ToString('F2', $inv).PadLeft(10)
                    $mopsText = $mopsVal.ToString('F3', $inv).PadLeft(10)
                    $paddedName = $name.PadRight(52)
                    $lineText = "  {0}{1}{2} {3}{4} {5}/op{6} {7}{8} Mops/s{9}" -f $bold, $paddedName, $reset, $unitColor, $nsText, $unit, $reset, $yellow, $mopsText, $reset
                    Write-Output $lineText
                } elseif ($tag -eq 'OOP_BENCH_FAIL') {
                    $name = ""
                    $reason = ""
                    if ($parts.Length -ge 2) { $name = Unescape-Field $parts[1] }
                    if ($parts.Length -ge 3) {
                        $reason = Unescape-Field (($parts[2..($parts.Length - 1)]) -join "`t")
                    }
                    Write-Output ("{0}{1}FAIL {2}: {3}{4}" -f $bold, $red, $name, $reason, $reset)
                } elseif ($tag -eq 'OOP_BENCH_SUMMARY') {
                    $total = 0
                    $passed = 0
                    $failed = 0
                    $totalNs = 0.0
                    if ($parts.Length -ge 2) {
                        $v = ConvertTo-IntInv $parts[1]
                        if ($null -ne $v) { $total = $v }
                    }
                    if ($parts.Length -ge 3) {
                        $v = ConvertTo-IntInv $parts[2]
                        if ($null -ne $v) { $passed = $v }
                    }
                    if ($parts.Length -ge 4) {
                        $v = ConvertTo-IntInv $parts[3]
                        if ($null -ne $v) { $failed = $v }
                    }
                    if ($parts.Length -ge 5) {
                        $v = ConvertTo-DoubleInv $parts[4]
                        if ($null -ne $v) { $totalNs = $v }
                    }
                    $timeText = Format-Seconds $totalNs
                    $summaryText = "Summary: {0} benchmarks, {1} passed, {2} failed in {3}" -f $total, $passed, $failed, $timeText
                    Write-Output ""
                    if ($failed -eq 0) {
                        Write-Output ("{0}{1}{2}{3}" -f $bold, $green, $summaryText, $reset)
                    } else {
                        Write-Output ("{0}{1}{2}{3}" -f $bold, $red, $summaryText, $reset)
                    }
                    $sawSummary = $true
                } elseif ($tag -eq 'OOP_BENCH') {
                    # protocol header; nothing to print
                } else {
                    Write-Output $line
                }
            }
        }

        if (-not $sawSummary) {
            Write-Output ("{0}{1}No summary line found; program output may be incomplete (exit code {2}).{3}" -f $bold, $red, $code, $reset)
        }
    }

    # ---- stderr -------------------------------------------------------------

    $errRaw = Get-Content -LiteralPath $errFile -Raw -ErrorAction SilentlyContinue
    if ($null -ne $errRaw -and ([string]$errRaw).Trim().Length -gt 0) {
        Write-Output ("{0}{1}stderr:{2}" -f $bold, $red, $reset)
        $errLines = @(Get-Content -LiteralPath $errFile -ErrorAction SilentlyContinue)
        foreach ($el in $errLines) {
            if ($null -eq $el) { continue }
            $et = ([string]$el).TrimEnd("`r")
            if ($et.Length -eq 0) { continue }
            Write-Output ("{0}{1}{2}" -f $red, $et, $reset)
        }
    }
} finally {
    Remove-Item -LiteralPath $outFile -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $errFile -Force -ErrorAction SilentlyContinue
}

exit $code
