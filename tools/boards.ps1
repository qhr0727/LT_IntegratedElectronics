param(
    [Parameter(Mandatory)][ValidateSet('Download', 'Build', 'Install')][string]$Action,
    [string]$MakeCommand = 'make',
    [switch]$Force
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

function Set-BoardToRemote($board, $head, $current, $target) {
    $path = $board.path
    $branch = $board.branch
    $name = $board.name
    Write-Warning "[$name] Discarding local changes and syncing to origin/$branch ($target)."

    # Protect commits that resetting this branch or leaving detached HEAD would orphan.
    $tip = & git -C $path rev-parse --verify --quiet "refs/heads/$branch"
    $oldTips = @($tip)
    if (!$current -and $head) { $oldTips += $head }
    foreach ($old in ($oldTips | Select-Object -Unique)) {
        if ($old -and $old -ne $target -and (Invoke-Git -C $path rev-list -1 $old --not $target)) {
            $backup = "backup/download-$($old.Substring(0,12))"
            $saved = & git -C $path rev-parse --verify --quiet "refs/heads/$backup"
            if ($saved -ne $old) { Invoke-Git -C $path branch $backup $old }
            Write-Host "[$name] Previous commits kept on $backup."
        }
    }

    # Also discard staged additions and tracked edits when HEAD is already up to date.
    if ($head -and (Invoke-Git -C $path status --porcelain --untracked-files=no)) {
        # A staged deletion can leave an untracked copy on disk (git rm --cached).
        # restore would overwrite it before switch gets to check for conflicts.
        if (Invoke-Git -C $path ls-files --killed) {
            throw "[$name] An untracked file or directory blocks restoring tracked files."
        }
        $deleted = Invoke-Git -C $path -c core.quotePath=false diff --cached --name-only --no-renames --diff-filter=D HEAD --
        if ($deleted) {
            # Include ignored build output in the check.
            $others = @(Invoke-Git -C $path -c core.quotePath=false ls-files --others)
            foreach ($file in $deleted) {
                if (($others -contains $file) -or ($others -like "$([System.Management.Automation.WildcardPattern]::Escape($file))/*")) {
                    throw "[$name] Move the untracked copy of '$file' before forcing a download."
                }
            }
        }
        Invoke-Git -C $path restore --source=HEAD --staged --worktree -- .
    }
    Invoke-Git -C $path switch --no-overwrite-ignore -C $branch $target
    Write-Host "[$name] HEAD $target"
}

function Sync-Board($board) {
    $name = $board.name
    $path = $board.path
    $branch = $board.branch
    $url = $board.url
    $pin = if (!$Force) { $board.commit }
    Write-Host "[$name] $path ($branch)"
    Invoke-Git check-ref-format "refs/heads/$branch"
    $new = !(Test-Path -LiteralPath "$path/.git")
    if ($new) {
        # Git will refuse to clone into a non-empty directory.
        Invoke-Git clone '--' $url $path
    } else {
        $origin = Invoke-Git -C $path config --local --get remote.origin.url
        if ($origin -cne $url) { throw "[$name] origin differs from submodule.json. Check '$path'." }
        if ($Force) {
            $top = Invoke-Git -C $path rev-parse --show-toplevel
            if ([IO.Path]::GetFullPath($top) -ne (Resolve-Path -LiteralPath $path).Path) {
                throw "[$name] Refusing to overwrite a different working tree."
            }
            # Do not use stale remote refs if the branch was deleted.
            Invoke-Git -C $path fetch --prune origin '+refs/heads/*:refs/remotes/origin/*'
        } else {
            Invoke-Git -C $path fetch origin 'refs/heads/*:refs/remotes/origin/*'
        }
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
    if ($Force) {
        Set-BoardToRemote $board $head $current $target
        return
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
    if ($Force -and ($env:GIT_DIR -or $env:GIT_WORK_TREE -or $env:GIT_INDEX_FILE)) {
        throw 'Clear Git working tree and index overrides before forcing a download.'
    }
    $boards = @(Read-Boards)
    if ($env:BOARD) { $boards = @($boards | Where-Object { $_.name -eq $env:BOARD }) }
    if (!$boards.Count) { throw "No board matches '$env:BOARD'. Check submodule.json." }

    if ($Action -eq 'Download') {
        foreach ($board in $boards) { Sync-Board $board }
    } else {
        $target = if ($Action -eq 'Install') { 'install' } else { 'all' }
        if (!$env:BOARD) { throw "Specify a board, e.g. make $target BOARD=SR5E1E3" }
        $path = $boards[0].path
        if (!(Test-Path -LiteralPath "$path/Makefile" -PathType Leaf)) {
            throw "Missing $path/Makefile. Run make download BOARD=$env:BOARD and check the board repository."
        }
        # Keep builds offline. GNU Make forwards command-line variables via MAKEFLAGS.
        & $MakeCommand -C $path $target
        exit $LASTEXITCODE
    }
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}
