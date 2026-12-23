# Proves a release's Windows archive (BRIEF-S7-16, design section 20) on the machine it is run on:
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File packaging\prove_archive.ps1 -Archive <archive> [-Offline]
#
# It runs in the PowerShell that Windows carries, version 5.1, with a PATH of Windows' own directories, so that
# nothing of MSYS2 can help the programs. It unpacks the archive into a clean directory, whose name has a space
# in it, and there, printing a line for each step,
#
#   1. asks each program its version, which must be the one in the archive's name;
#   2. runs `validate` and `test` on the three examples;
#   3. plays the stage-one scene's test case through the client, with --scripted: what it prints must be
#      tests\acceptance\expected_client_gate_guard.txt, beside this script's directory in the repository;
#   4. starts the relay on the same test case and fetches its page through a player's link;
#   5. unless -Offline is given, runs `check-key` with a key that is wrong on purpose, which the provider must
#      refuse with a 401. It costs nothing, and shows that HTTPS works from the archive.
#
# It stops at the first step that fails, with exit code 1; 2 is a mistake in the command line. No step but 5
# reaches beyond this machine, and ANTHROPIC_API_KEY is never read. packaging/prove_archive.sh does the same on
# Linux.
param([string]$Archive, [switch]$Offline)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

if (-not $Archive -or $args.Count -gt 0 -or -not (Test-Path -LiteralPath $Archive -PathType Leaf)) {
    [Console]::Error.WriteLine('usage: prove_archive.ps1 -Archive <archive>.zip [-Offline]')
    exit 2
}
$Archive = (Resolve-Path -LiteralPath $Archive).ProviderPath
$name = [IO.Path]::GetFileNameWithoutExtension($Archive)
$version = $name -replace '^mythosline-', '' -replace '-windows-.*$', ''
$repository = Split-Path -Parent $PSScriptRoot
$expected = Join-Path $repository 'tests\acceptance\expected_client_gate_guard.txt'
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:ANTHROPIC_API_KEY = $null
$utf8 = New-Object Text.UTF8Encoding $false
# In a console set to UTF-8, .NET would begin what it writes to a program with a byte order mark. The same
# encoding without the mark takes its place.
if ([Console]::InputEncoding.CodePage -eq 65001) { [Console]::InputEncoding = $utf8 }

# Starts a program with pipes for its three streams, read as UTF-8. No argument here holds a quote or ends in
# a backslash, so quotes around each are enough.
function Start-Program([string]$program, [string[]]$arguments) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $program
    $info.Arguments = ($arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $utf8
    $info.StandardErrorEncoding = $utf8
    return [Diagnostics.Process]::Start($info)
}

# Runs a program to its end, with `$lines` typed into it, and returns its exit code and what it printed.
function Invoke-Program([string]$program, [string[]]$arguments, [string]$lines = '') {
    $process = Start-Program $program $arguments
    $out = $process.StandardOutput.ReadToEndAsync()
    $err = $process.StandardError.ReadToEndAsync()
    $bytes = $utf8.GetBytes($lines)
    $process.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    $process.StandardInput.Close()
    $process.WaitForExit()
    return [pscustomobject]@{ Code = $process.ExitCode; Out = $out.Result; Err = $err.Result }
}

function Stop-Proof([string]$what, $ran) {
    $text = "FAILED: $what"
    if ($ran) { $text += "`n--- exit code $($ran.Code), standard output ---`n$($ran.Out)`n--- standard error ---`n$($ran.Err)" }
    throw $text
}

# The same for the relay, which may still be running: its standard error is whole only once it has ended.
function Stop-Relay([string]$what) {
    if (-not $relay.HasExited) { $relay.Kill() }
    throw "FAILED: ${what}`n--- standard error ---`n$($err.Result)"
}

$relay = $null
$proven = $false
$work = Join-Path ([IO.Path]::GetTempPath()) ('mythosline proof ' + [IO.Path]::GetRandomFileName().Substring(0, 6))
try {
    try { Expand-Archive -LiteralPath $Archive -DestinationPath $work } catch { Stop-Proof "the archive cannot be unpacked. $_" }
    $unpacked = @(Get-ChildItem -LiteralPath $work -Force)
    if ($unpacked.Count -ne 1 -or $unpacked[0].Name -ne $name) { Stop-Proof "the archive holds something but the directory $name" }
    $bin = Join-Path $work "$name\bin"
    $share = Join-Path $work "$name\share\mythosline"
    $engine = Join-Path $bin 'mythosline.exe'
    $sample = Join-Path $share 'examples\v5_sample'
    $scene = Join-Path $sample 'scenes\tests\gate_guard.toml'
    Write-Output "unpacked $name"

    # 1. The versions.
    $escaped = [Regex]::Escape($version)
    foreach ($program in 'mythosline', 'mythosline-client', 'mythosline-relay') {
        $ran = Invoke-Program (Join-Path $bin "$program.exe") @('--version')
        $line = "^$program $escaped`n`$"
        if ($program -eq 'mythosline') { $line = "^mythosline $escaped \(protocol [0-9]+, save format [0-9]+\)`n`$" }
        if ($ran.Code -ne 0 -or $ran.Out -cnotmatch $line) { Stop-Proof "$program --version does not say version $version" $ran }
        Write-Output $ran.Out.TrimEnd()
    }

    # 2. The examples.
    foreach ($example in 'v5_starter', 'v5_sample', 'v5_coterie') {
        foreach ($command in 'validate', 'test') {
            $ran = Invoke-Program $engine @($command, (Join-Path $share "examples\$example"))
            if ($ran.Code -ne 0) { Stop-Proof "$command $example" $ran }
            Write-Output "$command ${example}: $($ran.Out.TrimEnd().Split("`n")[-1])"
        }
    }

    # 3. A scene through the client.
    $line = "I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.`n"
    $ran = Invoke-Program (Join-Path $bin 'mythosline-client.exe') @($engine, $sample, '--scripted', $scene) $line
    if ($ran.Code -ne 0) { Stop-Proof 'the client' $ran }
    $wanted = [IO.File]::ReadAllText($expected, $utf8).Replace("`r`n", "`n")
    if ($ran.Out -cne $wanted) { Stop-Proof "the client did not print what $expected holds" $ran }
    Write-Output "the client played the scene: $($ran.Out.TrimEnd().Split("`n")[-1])"

    # 4. The relay. It runs until its host types /quit.
    $relay = Start-Program (Join-Path $bin 'mythosline-relay.exe') @('--port', '0', $engine, $sample, '--scripted', $scene)
    $err = $relay.StandardError.ReadToEndAsync()
    $first = $relay.StandardOutput.ReadLineAsync()
    if (-not $first.Wait(30000)) { Stop-Relay 'the relay printed no link in 30 seconds' }
    if ($first.Result -cnotmatch '^character\.player (http://\S+)$') { Stop-Relay "the relay printed '$($first.Result)', not a link" }
    $web = New-Object Net.WebClient
    $web.Proxy = $null
    $page = $web.DownloadData($Matches[1])
    $installed = [IO.File]::ReadAllBytes((Join-Path $share 'page.html'))
    if ([Convert]::ToBase64String($page) -cne [Convert]::ToBase64String($installed)) { Stop-Relay "the page the relay served is not the archive's page.html" }
    $quit = $utf8.GetBytes("/quit`n")
    $relay.StandardInput.BaseStream.Write($quit, 0, $quit.Length)
    $relay.StandardInput.Close()
    if (-not $relay.WaitForExit(30000)) { Stop-Relay 'the relay did not stop in 30 seconds after /quit' }
    if ($relay.ExitCode -ne 0) { Stop-Relay "the relay stopped with exit code $($relay.ExitCode)" }
    Write-Output "the relay served its page: $($page.Length) bytes"

    # 5. A key that is wrong on purpose, for this one command.
    if ($Offline) {
        Write-Output 'check-key: left out (-Offline)'
    } else {
        $env:ANTHROPIC_API_KEY = 'not-a-real-key'
        $ran = Invoke-Program $engine @('check-key')
        $env:ANTHROPIC_API_KEY = $null
        if ($ran.Code -ne 1 -or $ran.Out -cnotmatch '^refused: Anthropic API error 401: ') { Stop-Proof 'check-key with a wrong key was not refused by the provider' $ran }
        Write-Output "check-key with a wrong key: $($ran.Out.TrimEnd())"
    }
    Write-Output "$name is proven on this machine"
    $proven = $true
} catch {
    # An error's message can be empty, so what decides the exit code is $proven alone.
    [Console]::Error.WriteLine("$_")
} finally {
    if ($relay -and -not $relay.HasExited) { $relay.Kill(); $relay.WaitForExit() }
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction Continue }
}
if (-not $proven) { exit 1 }
exit 0
