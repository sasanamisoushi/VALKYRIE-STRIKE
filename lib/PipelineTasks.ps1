function Invoke-PipelineTask {
    param([string]$Message, [scriptblock]$Action)
    Write-Host "--- $Message ---"
    try { & $Action; Write-Host 'OK' -ForegroundColor Green }
    catch { throw "$Message に失敗しました。原因: $($_.Exception.Message)" }
}

function Get-SourceFromGit {
    param([string]$RepoUrl, [string]$CloneDestPath)
    & git clone --depth 1 -- $RepoUrl $CloneDestPath
    if ($LASTEXITCODE -ne 0) { throw "git clone が終了コード $LASTEXITCODE で失敗しました。" }
    $commit = & git -C $CloneDestPath rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw '取得コミットを確認できません。' }
    return [string]$commit
}

function Get-ProgramSpecIds {
    param([hashtable]$Work)
    # 単一IDの従来設定も読み込み、配列と併用した際の重複は除く。
    $ids = @()
    foreach ($id in (@($Work.google_drive_file_id) + @($Work.google_drive_file_ids))) {
        if ([string]::IsNullOrWhiteSpace($id)) { continue }
        if ($id -notmatch '^[a-zA-Z0-9_-]+$') { throw "資料IDの形式が不正です: $id" }
        if ($ids -notcontains $id) { $ids += $id }
    }
    return $ids
}

function Download-ProgramSpec {
    param([string]$SpecId, [string]$WorkPath, [string]$PyScriptPath, [string]$PythonCommand)
    & $PythonCommand $PyScriptPath $SpecId $WorkPath
    if ($LASTEXITCODE -ne 0) { throw "download_file.py が終了コード $LASTEXITCODE で失敗しました。" }
}

function Deploy-ExecutableFromZip {
    param([string]$ZipId, [string]$WorkPath, [string]$ExeFolder, [string]$PyScriptPath,
          [string]$PythonCommand, [string]$TempRoot, [string[]]$Exclude)
    $download = Join-Path $TempRoot 'zip_download'
    New-Item -ItemType Directory -Path $download -Force | Out-Null
    Download-ProgramSpec $ZipId $download $PyScriptPath $PythonCommand
    $zips = @(Get-ChildItem -LiteralPath $download -Filter '*.zip' -File)
    if ($zips.Count -ne 1) { throw "実行版 ZIP は1件必要です。検出数: $($zips.Count)" }
    Expand-AndFlattenArchive -ZipPath $zips[0].FullName -TempExtractDir (Join-Path $TempRoot 'zip_extracted') `
        -Destination (Join-Path $WorkPath $ExeFolder) -AllowedRoot $TempRoot -Exclude $Exclude
}

function Deploy-ExecutableFromLocal {
    param([string]$LocalPath, [string]$WorkPath, [string]$ExeFolder, [string]$RootPath,
          [string]$TempRoot, [string[]]$Exclude)
    $resolved = Resolve-PipelinePath $RootPath $LocalPath
    $destination = Join-Path $WorkPath $ExeFolder
    if ((Test-Path -LiteralPath $resolved -PathType Leaf) -and [IO.Path]::GetExtension($resolved) -eq '.zip') {
        Expand-AndFlattenArchive -ZipPath $resolved -TempExtractDir (Join-Path $TempRoot 'local_zip_extracted') `
            -Destination $destination -AllowedRoot $TempRoot -Exclude $Exclude
    } else { Copy-ItemWithExclude $resolved $destination $Exclude }
}

function Set-ExecutableRuntimeOptions {
    param([string]$ExecutablePath, [hashtable]$Options)
    if (-not (Test-Path -LiteralPath $ExecutablePath -PathType Container)) {
        throw "実行版フォルダがありません: $ExecutablePath"
    }
    $optionsPath = Join-Path $ExecutablePath 'resources\runtime_options.json'
    Assert-ChildPath $optionsPath $ExecutablePath
    New-Item -ItemType Directory -Path (Split-Path $optionsPath -Parent) -Force | Out-Null
    $Options | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $optionsPath -Encoding UTF8
}

function Test-ExecutableSmoke {
    param([string]$WorkPath, [string]$ExeFolder, [string]$TestExecutableName,
          [int]$WaitSeconds = 3, [bool]$Required = $false)
    if ($WaitSeconds -lt 1 -or $WaitSeconds -gt 60) { throw '起動確認の待機時間は1～60秒にしてください。' }
    $exeDir = Join-Path $WorkPath $ExeFolder
    $exePath = $null
    if ($TestExecutableName) {
        $exePath = Resolve-PipelinePath $exeDir $TestExecutableName
        Assert-ChildPath $exePath $exeDir
        # 名前が明示されているのに欠落している場合は、任意設定でもエラー。
        if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) { throw "指定 EXE がありません: $exePath" }
    } elseif (Test-Path -LiteralPath $exeDir) {
        $exes = @(Get-ChildItem -LiteralPath $exeDir -Filter '*.exe' -File)
        if ($exes.Count -gt 0) { $exePath = $exes[0].FullName }
    }
    if (-not $exePath) {
        if ($Required) { throw '起動確認必須ですが EXE がありません。' }
        Write-Host 'EXE がないため起動確認を省略しました。'
        return
    }
    $process = $null
    try {
        $process = Start-Process -FilePath $exePath -WorkingDirectory (Split-Path $exePath -Parent) -PassThru -WindowStyle Hidden
        $exited = $process.WaitForExit($WaitSeconds * 1000)
        if ($exited -and $process.ExitCode -ne 0) { throw "起動確認で終了コード $($process.ExitCode) を検出しました。" }
        Write-Host '起動確認: 待機時間内の異常終了は検出されませんでした（画面操作は別途確認）。'
    } finally {
        if ($process) {
            if (-not $process.HasExited) { $process.Kill(); $process.WaitForExit() }
            $process.Dispose()
        }
    }
}
