function Find-PipelinePython {
    param([string]$Requested)
    if ($Requested) {
        & $Requested --version | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "Python が実行できません: $Requested" }
        return $Requested
    }
    $candidates = @()
    $command = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($command -and $command.Source -notmatch '\\Microsoft\\WindowsApps\\') { $candidates += $command.Source }
    $candidates += Join-Path $env:USERPROFILE '.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
    $candidates += @(Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python*\python.exe') -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty FullName)
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            & $candidate --version | Out-Host
            if ($LASTEXITCODE -eq 0) { return $candidate }
        }
    }
    throw '実行可能な Python がありません。Python をインストールするか -PythonCommand で python.exe を指定してください。'
}

function Initialize-PipelineEnvironment {
    param([string]$PythonCommand, [bool]$NeedDrive, [string]$RootPath)
    $python = Find-PipelinePython $PythonCommand
    Write-Host "Python: $python"
    if (-not $NeedDrive) { return $python }
    $requirements = Join-Path $RootPath 'requirements.txt'
    if (-not (Test-Path -LiteralPath $requirements -PathType Leaf)) { throw 'requirements.txt がありません。' }
    $venv = Join-Path $RootPath 'artifacts\portfolio\.venv'
    $venvPython = Join-Path $venv 'Scripts\python.exe'
    if (-not (Test-Path -LiteralPath $venvPython)) {
        & $python -m venv $venv | Out-Host
        if ($LASTEXITCODE -ne 0) { throw 'Python 仮想環境を作成できません。' }
    }
    $previous = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & $venvPython -c 'import googleapiclient, google_auth_oauthlib, google_auth_httplib2' 2>$null
        $installed = $LASTEXITCODE -eq 0
    } finally { $ErrorActionPreference = $previous }
    if (-not $installed) {
        & $venvPython -m pip install -r $requirements --disable-pip-version-check | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "pip install が終了コード $LASTEXITCODE で失敗しました。" }
    }
    & $venvPython -c 'import googleapiclient, google_auth_oauthlib, google_auth_httplib2'
    if ($LASTEXITCODE -ne 0) { throw '導入後のライブラリ読み込みに失敗しました。' }
    return $venvPython
}
