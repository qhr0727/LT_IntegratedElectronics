function Read-Boards {
    $root = Split-Path -Parent $PSScriptRoot
    $json = Get-Content -LiteralPath "$root\submodule.json" -Encoding UTF8 -Raw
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
        $dir = $root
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

function Get-BoardConfig([string]$BoardName) {
    if ([string]::IsNullOrWhiteSpace($BoardName)) { throw 'Specify BOARD=<name>.' }
    $selected = Read-Boards | Where-Object { $_.name -eq $BoardName }
    if (!$selected) { throw "No board matches '$BoardName'. Check submodule.json." }
    return $selected
}
