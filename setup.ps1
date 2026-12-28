# Windows PowerShell 5.1+. Bootstrap Make first, without requiring Make or an IDE.
[CmdletBinding()]
param(
    [string]$PackageDirectory,
    [switch]$Offline,
    [switch]$Repair
)

. "$PSScriptRoot\tools\toolchain.ps1"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tag = $manifest.tag
$releaseUrl = "https://github.com/$($manifest.repository)/releases/download/$tag"
$cache = Join-Path $toolRoot "release\$tag"
if ($PackageDirectory) { $cache = (Get-Item -LiteralPath $PackageDirectory).FullName }

function Confirm-Archive($Package, $File) {
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $File).Hash -ne $Package.sha256) {
        throw "SHA-256 mismatch for $File. Remove the bad archive and retry setup."
    }
}

function Save-ToolArchive([uri]$Url, $File) {
    $curl = Join-Path $env:SystemRoot 'System32\curl.exe'
    if (Test-Path -LiteralPath $curl) {
        # curl uses environment variables but does not read Windows proxy settings.
        $options = @()
        if (!$env:HTTPS_PROXY -and !$env:ALL_PROXY) {
            $proxy = [Net.WebRequest]::GetSystemWebProxy()
            if ($proxy -and !$proxy.IsBypassed($Url)) {
                $address = $proxy.GetProxy($Url)
                if ($address -and !$address.UserInfo) { $options += @('--proxy', $address.AbsoluteUri) }
            }
        }
        for ($i = 1; $i -le 3; $i++) {
            & $curl -q --fail --location --proto '=https' --connect-timeout 25 --speed-limit 1 --speed-time 45 @options --continue-at - --progress-bar --output $File $Url.AbsoluteUri
            if ($LASTEXITCODE -eq 0) { return }
            Write-Warning "Download attempt $i failed (curl $LASTEXITCODE). Retrying..."
            Start-Sleep -Seconds $i
        }
    }
    # Older Windows or a proxy that cannot resume downloads. Start from byte zero.
    $ProgressPreference = 'SilentlyContinue'
    $protocols = [Net.ServicePointManager]::SecurityProtocol
    try {
        [Net.ServicePointManager]::SecurityProtocol = $protocols -bor [Net.SecurityProtocolType]::Tls12
        Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $File
    } finally {
        [Net.ServicePointManager]::SecurityProtocol = $protocols
    }
}

function Get-ToolArchive($Package) {
    $name = "$($Package.name).zip"
    $file = Join-Path $cache $name
    if ([IO.File]::Exists($file)) {
        Confirm-Archive $Package $file
        return $file
    }
    if ($Offline -or $PackageDirectory) { throw "Missing archive: $file" }
    [void][IO.Directory]::CreateDirectory($cache)
    $temp = "$file.$([guid]::NewGuid().ToString('N')).part"
    try {
        Write-Host "Downloading $releaseUrl/$name"
        Save-ToolArchive "$releaseUrl/$name" $temp
        Confirm-Archive $Package $temp
        [IO.File]::Move($temp, $file)
    } finally {
        if ([IO.File]::Exists($temp)) { [IO.File]::Delete($temp) }
    }
    return $file
}

function Move-ToolDirectory($Source, $Destination) {
    # Antivirus and indexers can briefly hold a file open after extraction.
    for ($attempt = 0; ; $attempt++) {
        try {
            [IO.Directory]::Move($Source, $Destination)
            return
        } catch [IO.IOException], [UnauthorizedAccessException] {
            if ($attempt -ge 20 -or [IO.Directory]::Exists($Destination)) { throw }
            Start-Sleep -Milliseconds 500
        }
    }
}

function Install-ToolPackage($Package) {
    $name = $Package.name
    if (!$Repair -and (Test-InstalledPackage $Package)) {
        Write-Host "[$name] Already installed."
        return
    }
    $dir = Join-Path $toolRoot $name
    if ((Test-Path -LiteralPath $dir) -and ![IO.File]::Exists("$dir\.installed-sha256")) {
        throw "Refusing to replace unmanaged directory: $dir. Move it aside before setup."
    }
    $zip = Get-ToolArchive $Package
    Write-Host "[$name] SHA-256 OK. Installing into $dir"
    $id = [guid]::NewGuid().ToString('N')
    $stage = Join-Path $toolRoot ".setup-$id"
    $backup = Join-Path $toolRoot "$name.backup-$id"
    try {
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, $stage)
        if (!(Test-PackageFiles $Package $stage)) { throw "Incomplete archive: $zip" }
        [IO.File]::WriteAllText("$stage\.installed-sha256", $Package.sha256)
        if ([IO.Directory]::Exists($dir)) {
            Move-ToolDirectory $dir $backup
            Write-Host "Previous version saved at $backup"
        }
        try {
            Move-ToolDirectory $stage $dir
        } catch {
            if ([IO.Directory]::Exists($backup)) { Move-ToolDirectory $backup $dir }
            throw
        }
    } finally {
        if ([IO.Directory]::Exists($stage) -and (Resolve-Path -LiteralPath $stage).Path -eq "$toolRoot\.setup-$id") {
            Remove-Item -LiteralPath $stage -Recurse -Force
        }
    }
}

function Initialize-Board {
    if (!(Test-Path -LiteralPath "$projectRoot\SR5E1E3\Makefile" -PathType Leaf)) {
        if ($Offline) { throw 'Offline setup requires an existing SR5E1E3 checkout.' }
        if (!(Get-Command git.exe -ErrorAction SilentlyContinue)) { throw 'Install Git for Windows 2.23+ to download SR5E1E3.' }
        $previousBoard = $env:BOARD
        Push-Location -LiteralPath $projectRoot
        try {
            $env:BOARD = 'SR5E1E3'
            & "$projectRoot\tools\boards.ps1" -Action Download
            if ($LASTEXITCODE -ne 0) { throw 'Board download failed.' }
        } finally {
            $env:BOARD = $previousBoard
            Pop-Location
        }
    }
    if (!(Test-Path -LiteralPath "$projectRoot\SR5E1E3\Makefile" -PathType Leaf) -or
        !(Test-Path -LiteralPath "$projectRoot\SR5E1E3\SDK\ZFEVB_SR5E1E3" -PathType Container)) {
        throw 'Incomplete SR5E1E3 checkout. Check the board repository and SDK.'
    }
}

Write-Host "Setting up SR5E1E3 ($tag)"
[void][IO.Directory]::CreateDirectory($toolRoot)
foreach ($package in $manifest.packages) { Install-ToolPackage $package }
Initialize-Board
Write-Host 'Ready. Run .\build.ps1 to build or .\flash.ps1 to build and program via J-Link.'
