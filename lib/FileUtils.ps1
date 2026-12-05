function Resolve-PipelinePath {
    param([string]$BasePath, [string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path)) { throw 'パスが空です。' }
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $BasePath $Path))
}

function Assert-ChildPath {
    param([string]$Path, [string]$Root)
    $full = [IO.Path]::GetFullPath($Path).TrimEnd('\', '/')
    $base = [IO.Path]::GetFullPath($Root).TrimEnd('\', '/')
    if (-not $full.StartsWith($base + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
        throw "操作対象が許可されたフォルダの内側ではありません: $full (root: $base)"
    }
    # ジャンクションなどを経由して、許可範囲の外へ書き込まない。
    $current = $full
    while ($current) {
        if (Test-Path -LiteralPath $current) {
            $item = Get-Item -LiteralPath $current -Force
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "リンク経由のファイル操作は許可していません: $current"
            }
        }
        $parent = Split-Path $current -Parent
        if ($parent -eq $current) { break }
        $current = $parent
    }
}

function Remove-PipelineDirectory {
    param([string]$Path, [string]$AllowedRoot)
    Assert-ChildPath $Path $AllowedRoot
    if (Test-Path -LiteralPath $Path) { Remove-Item -LiteralPath $Path -Recurse -Force }
}

function Recreate-Directory {
    param([string]$Path, [string]$AllowedRoot)
    Remove-PipelineDirectory $Path $AllowedRoot
    New-Item -ItemType Directory -Path $Path -Force | Out-Null
}

function Copy-ItemWithExclude {
    param(
        [string]$Source, [string]$Destination,
        [string[]]$Exclude = @('.*', 'desktop.ini', 'Thumbs.db', '__MACOSX', '*.pdb')
    )
    $sourceItem = Get-Item -LiteralPath $Source -Force
    $sourceFull = $sourceItem.FullName.TrimEnd('\', '/')
    $destFull = [IO.Path]::GetFullPath($Destination).TrimEnd('\', '/')
    if ($destFull -eq $sourceFull -or $destFull.StartsWith($sourceFull + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw "コピー先をコピー元の内側にできません: $destFull"
    }
    if ($sourceItem.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "リンクはコピーできません: $Source" }
    if (-not $sourceItem.PSIsContainer) {
        New-Item -ItemType Directory -Path (Split-Path $destFull -Parent) -Force | Out-Null
        Copy-Item -LiteralPath $sourceFull -Destination $destFull -Force
        return
    }
    New-Item -ItemType Directory -Path $destFull -Force | Out-Null
    foreach ($item in Get-ChildItem -LiteralPath $sourceFull -Force) {
        $excluded = $false
        foreach ($pattern in $Exclude) { if ($item.Name -like $pattern) { $excluded = $true; break } }
        if ($excluded) { continue }
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "リンクはコピーできません: $($item.FullName)" }
        $target = Join-Path $destFull $item.Name
        if ($item.PSIsContainer) {
            Copy-ItemWithExclude -Source $item.FullName -Destination $target -Exclude $Exclude
        } else {
            Copy-Item -LiteralPath $item.FullName -Destination $target -Force
        }
    }
}

function Expand-AndFlattenArchive {
    param([string]$ZipPath, [string]$TempExtractDir, [string]$Destination, [string]$AllowedRoot, [string[]]$Exclude)
    Recreate-Directory $TempExtractDir $AllowedRoot
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        # 展開前に全エントリを検証し、../ や絶対パスによる領域外への書き込みを防ぐ。
        foreach ($entry in $archive.Entries) {
            $relative = $entry.FullName.Replace('/', '\')
            if ([IO.Path]::IsPathRooted($relative)) { throw "ZIP 内に絶対パスがあります: $relative" }
            $target = Resolve-PipelinePath $TempExtractDir $relative
            Assert-ChildPath $target $TempExtractDir
            if ((($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000) { throw 'ZIP 内のシンボリックリンクは扱えません。' }
        }
    } finally { $archive.Dispose() }
    [IO.Compression.ZipFile]::ExtractToDirectory($ZipPath, $TempExtractDir)
    $items = @(Get-ChildItem -LiteralPath $TempExtractDir -Force)
    $copyRoot = $TempExtractDir
    if ($items.Count -eq 1 -and $items[0].PSIsContainer) { $copyRoot = $items[0].FullName }
    Copy-ItemWithExclude -Source $copyRoot -Destination $Destination -Exclude $Exclude
}

function Publish-PipelineWork {
    param([string]$Stage, [string]$Destination, [string]$AllowedRoot)
    Assert-ChildPath $Stage $AllowedRoot
    Assert-ChildPath $Destination $AllowedRoot
    $backup = $Destination + '.previous-' + [Guid]::NewGuid().ToString('N')
    $hadPrevious = Test-Path -LiteralPath $Destination
    if ($hadPrevious) { Move-Item -LiteralPath $Destination -Destination $backup }
    try { Move-Item -LiteralPath $Stage -Destination $Destination }
    catch {
        if ($hadPrevious) { Move-Item -LiteralPath $backup -Destination $Destination }
        throw
    }
    if ($hadPrevious) { Remove-PipelineDirectory $backup $AllowedRoot }
}
