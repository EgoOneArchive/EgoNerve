$ErrorActionPreference = 'Stop'

function ChildPath([string]$Path, [string]$Parent) {
    $full = [IO.Path]::GetFullPath($Path)
    $base = [IO.Path]::GetFullPath($Parent).TrimEnd('\') + '\'
    if (-not $full.StartsWith($base, [StringComparison]::OrdinalIgnoreCase)) { throw 'Installation path escapes its root' }
    return $full
}

function NoLinks([string]$Path) {
    $items = @((Get-Item -LiteralPath $Path -Force)) + @(Get-ChildItem -LiteralPath $Path -Recurse -Force)
    foreach ($item in $items) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw ('Linked installation path refused: ' + $item.FullName) }
    }
}

function SafeAncestors([string]$Path) {
    $current = [IO.Path]::GetFullPath($Path)
    while ($current) {
        if (Test-Path -LiteralPath $current) {
            if ((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw ('Linked installation root refused: ' + $current) }
        }
        $current = [IO.Path]::GetDirectoryName($current)
    }
}

function TreeHashes([string]$Path) {
    NoLinks $Path
    $hashes = @{}
    foreach ($file in Get-ChildItem -LiteralPath $Path -Recurse -Force -File) {
        $relative = $file.FullName.Substring($Path.TrimEnd('\').Length + 1).Replace('\','/')
        $hashes[$relative] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    return $hashes
}

function VerifyTree([string]$Path, $Expected) {
    $actual = TreeHashes $Path
    if ($actual.Count -ne $Expected.Count) { throw 'VST3 file count mismatch' }
    foreach ($name in $Expected.Keys) {
        if (-not $actual.ContainsKey($name) -or $actual[$name] -ne $Expected[$name]) { throw ('VST3 hash mismatch: ' + $name) }
    }
}

$stage = $null
$old = $null
$destination = $null
$backup = $null
try {
    $package = [IO.Path]::GetFullPath($env:EGO_PACKAGE)
    $manifest = Get-Content -LiteralPath (Join-Path $package 'SHA256.json') -Raw | ConvertFrom-Json
    $expected = @{}
    foreach ($item in $manifest.files.PSObject.Properties) { $expected[$item.Name] = $item.Value }
    if (-not $expected.ContainsKey('Contents/x86_64-win/EgoNerve.vst3')) { throw 'VST3 manifest incomplete' }
    $source = ChildPath (Join-Path $package 'EgoNerve.vst3') $package
    VerifyTree $source $expected

    $vstRoot = $env:EGO_VST_ROOT
    if (-not $vstRoot) { $vstRoot = Join-Path $env:CommonProgramFiles 'VST3' }
    $vstRoot = [IO.Path]::GetFullPath($vstRoot)
    $backupRoot = $env:EGO_BACKUP_ROOT
    if (-not $backupRoot) { $backupRoot = Join-Path $env:LOCALAPPDATA 'EgoOneHelper\Backups' }
    $backupRoot = [IO.Path]::GetFullPath($backupRoot)
    if ($env:EGO_INSTALL_TEST_ROOT) {
        $vstRoot = ChildPath $vstRoot $env:EGO_INSTALL_TEST_ROOT
        $backupRoot = ChildPath $backupRoot $env:EGO_INSTALL_TEST_ROOT
    } else {
        $principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
        if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Run install.bat to allow administrator access' }
    }
    if (-not $env:EGO_INSTALL_TEST_ROOT -and (Get-Process FL64,FL -ErrorAction SilentlyContinue)) { throw 'Close FL Studio before installing EgoNerve' }
    SafeAncestors $vstRoot
    SafeAncestors $backupRoot
    New-Item -ItemType Directory -Path $vstRoot -Force | Out-Null
    $destination = ChildPath (Join-Path $vstRoot 'EgoNerve.vst3') $vstRoot
    if (Test-Path -LiteralPath $destination -PathType Leaf) { throw 'EgoNerve.vst3 destination must be a bundle directory' }
    $id = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8)
    if (Test-Path -LiteralPath $destination) {
        $prior = TreeHashes $destination
        $backup = ChildPath (Join-Path $backupRoot ('EgoNerve-before-' + $manifest.version + '-' + $id)) $backupRoot
        New-Item -ItemType Directory -Path $backup -Force | Out-Null
        Copy-Item -LiteralPath $destination -Destination (Join-Path $backup 'EgoNerve.vst3') -Recurse
        VerifyTree (Join-Path $backup 'EgoNerve.vst3') $prior
    }
    $stage = ChildPath (Join-Path $vstRoot ('.EgoNerve-stage-' + $id + '.vst3')) $vstRoot
    Copy-Item -LiteralPath $source -Destination $stage -Recurse
    VerifyTree $stage $expected
    if (Test-Path -LiteralPath $destination) {
        $old = ChildPath (Join-Path $vstRoot ('.EgoNerve-old-' + $id + '.vst3')) $vstRoot
        Move-Item -LiteralPath $destination -Destination $old
    }
    try {
        Move-Item -LiteralPath $stage -Destination $destination
        $stage = $null
        VerifyTree $destination $expected
    } catch {
        if (Test-Path -LiteralPath $destination) { Remove-Item -LiteralPath (ChildPath $destination $vstRoot) -Recurse -Force }
        if ($old -and (Test-Path -LiteralPath $old)) { Move-Item -LiteralPath $old -Destination $destination; $old = $null }
        throw
    }
    if ($old) { Remove-Item -LiteralPath (ChildPath $old $vstRoot) -Recurse -Force; $old = $null }
    Write-Output ('Installed EgoNerve ' + $manifest.version + ': ' + $destination)
    if ($backup) { Write-Output ('Backup: ' + $backup) }
    exit 0
} catch {
    Write-Output ('EgoNerve installation failed: ' + $_.Exception.Message)
    exit 1
} finally {
    if ($stage -and (Test-Path -LiteralPath $stage)) { Remove-Item -LiteralPath (ChildPath $stage $vstRoot) -Recurse -Force }
}
