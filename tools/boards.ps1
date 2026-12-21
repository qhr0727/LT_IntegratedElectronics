param(
    [Parameter(Mandatory)][ValidateSet('Download', 'Build')][string]$Action,
    [string]$MakeCommand = 'make'
)

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

function Invoke-Git {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw "Git failed (exit $LASTEXITCODE) in $PWD." }
}

function Read-Boards {
    $json = Get-Content -LiteralPath 'submodule.json' -Encoding UTF8 -Raw
    if ($json -notmatch '^\s*\[') { throw 'submodule.json must contain an array.' }
    $boards = ConvertFrom-Json -InputObject $json
    $paths = @{}
    foreach ($board in $boards) {
        $name = $board.name
        $path = $board.path
        if ($name -isnot [string] -or $name -notmatch '^[a-z0-9_-]+$' -or $paths.ContainsKey($name)) {
            throw "Invalid or duplicate board name '$name'."
        }
        if ($path -isnot [string] -or $path -notmatch '^[a-z0-9_][a-z0-9_.-]*(/[a-z0-9_][a-z0-9_.-]*)*$' -or $path -match '\.(/|$)') {
            throw "[$name] Use a relative path inside the main repository, with forward slashes."
        }
        foreach ($other in $paths.Values) {
            if ("$path/" -like "$other/*" -or "$other/" -like "$path/*") {
                throw "Overlapping board paths '$path' and '$other'."
            }
        }
        $paths[$name] = $path
        $dir = $PWD.Path
        foreach ($part in $path.Split('/')) {
            $dir = Join-Path $dir $part
            if ((Test-Path -LiteralPath $dir) -and
                ((Get-Item -LiteralPath $dir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "[$name] Refusing linked directory '$dir'."
            }
        }
        if ($board.url -isnot [string] -or !$board.url -or $board.url -match '^-|[\r\n]|^[\w-]+::' -or
            $board.branch -isnot [string] -or !$board.branch -or $board.branch -match '^-') {
            throw "[$name] Specify a repository URL and branch."
        }
        if ($board.commit -and ($board.commit -isnot [string] -or $board.commit -notmatch '^([0-9a-f]{7,40}|[0-9a-f]{64})$')) {
            throw "[$name] Expected a Git commit hash."
        }
        $board
    }
}

function Sync-Board($board) {
    $name = $board.name
    $path = $board.path
    $branch = $board.branch
    $url = $board.url
    $pin = $board.commit
    Write-Host "[$name] $path ($branch)"
    Invoke-Git check-ref-format "refs/heads/$branch"
    $new = !(Test-Path -LiteralPath "$path/.git")
    if ($new) {
        # Git will refuse to clone into a non-empty directory.
        Invoke-Git clone '--' $url $path
    } else {
        $origin = Invoke-Git -C $path config --local --get remote.origin.url
        if ($origin -cne $url) { throw "[$name] origin differs from submodule.json. Check '$path'." }
        Invoke-Git -C $path fetch origin 'refs/heads/*:refs/remotes/origin/*'
    }

    $remoteRefs = Invoke-Git -C $path for-each-ref '--format=%(refname)' refs/remotes/origin
    if (!$remoteRefs -and !$pin) {
        Write-Warning "[$name] No branches on origin. Downloaded repository has no branch to build yet."
        return
    }
    if (!$pin -and $remoteRefs -cnotcontains "refs/remotes/origin/$branch") {
        throw "[$name] No branch '$branch' on origin. Check submodule.json."
    }
    $head = & git -C $path rev-parse --verify --quiet HEAD
    $current = Invoke-Git -C $path branch --show-current
    $target = if ($pin) {
        Invoke-Git -C $path rev-parse --verify "$pin^{commit}"
    } else {
        Invoke-Git -C $path rev-parse --verify "refs/remotes/origin/$branch"
    }
    if ($head -eq $target -and (($pin -and !$current) -or (!$pin -and $current -ceq $branch))) {
        Write-Host "[$name] Already at $head. Local files left intact."
        return
    }
    if (Invoke-Git -C $path status --porcelain) {
        throw "[$name] Local changes in '$path'. Save them before updating. No checkout performed."
    }
    if ($head -and !$current) {
        $refs = Invoke-Git -C $path for-each-ref '--contains=HEAD' '--format=%(refname)' refs/heads refs/remotes refs/tags
        if (!$refs) { throw "[$name] Save detached HEAD on a local branch first." }
    }
    if ($pin) {
        Invoke-Git -C $path switch --detach $target
    } else {
        if (!$head -or !$current -or $current -cne $branch) {
            if ($head -and $current -and !$new) {
                throw "[$name] On '$current'. Switch to '$branch' before updating."
            }
            Invoke-Git -C $path switch $branch
        }
        Invoke-Git -C $path merge --ff-only $target
    }
    Write-Host "[$name] HEAD $(Invoke-Git -C $path rev-parse HEAD)"
}

try {
    $boards = @(Read-Boards)
    if ($env:BOARD) { $boards = @($boards | Where-Object { $_.name -eq $env:BOARD }) }
    if (!$boards.Count) { throw "No board matches '$env:BOARD'. Check submodule.json." }

    if ($Action -eq 'Download') {
        foreach ($board in $boards) { Sync-Board $board }
    } else {
        if (!$env:BOARD) { throw 'Specify a board, e.g. make all BOARD=SR5E1E3' }
        $path = $boards[0].path
        if (!(Test-Path -LiteralPath "$path/Makefile" -PathType Leaf)) {
            throw "Missing $path/Makefile. Run make download BOARD=$env:BOARD and check the board repository."
        }
        # Keep builds offline. GNU Make forwards command-line variables via MAKEFLAGS.
        & $MakeCommand -C $path all
        exit $LASTEXITCODE
    }
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}
