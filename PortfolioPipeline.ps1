[CmdletBinding()]
param(
    [string]$TargetWork,
    [string]$ConfigPath = 'config.psd1',
    [string]$PythonCommand,
    [switch]$SkipDownload,
    [switch]$SkipBuild,
    [switch]$SkipSmokeTest,
    [switch]$KeepIntermediate,
    [switch]$ValidateOnly,
    [switch]$EnvironmentOnly,
    [switch]$NoPause
)

[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
$env:PYTHONUTF8 = '1'
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$exitCode = 0
$succeeded = $false
$transcribing = $false
$runRoot = $null
$summaryPath = $null
$records = New-Object System.Collections.Generic.List[object]

try {
    foreach ($module in @('FileUtils', 'ConfigAssert', 'EnvironmentUtils', 'BuildUtils', 'PipelineTasks')) {
        . (Join-Path $root "lib\$module.ps1")
    }
    $configFile = Resolve-PipelinePath $root $ConfigPath
    if (-not (Test-Path -LiteralPath $configFile -PathType Leaf)) { throw "設定がありません: $configFile" }
    $config = Import-PowerShellDataFile -LiteralPath $configFile
    Assert-Config $config $root
    $works = @($config.works)
    if ($TargetWork) {
        $works = @($works | Where-Object { $_.work_folder_name -eq $TargetWork })
        if ($works.Count -eq 0) { throw "対象作品 '$TargetWork' は設定にありません。" }
    }
    Write-Host "設定確認 OK: $($works.Count) 作品"
    if (-not $ValidateOnly) {
        $needDrive = $EnvironmentOnly -and -not $SkipDownload
        if (-not $SkipDownload) {
            foreach ($work in $works) {
                if (@(Get-ProgramSpecIds $work).Count -gt 0 -or $work.google_drive_zip_id) { $needDrive = $true }
            }
        }
        $python = Initialize-PipelineEnvironment -PythonCommand $PythonCommand -NeedDrive $needDrive -RootPath $root
        if (@($works | Where-Object { $_.git_repository_url }).Count -gt 0 -or $EnvironmentOnly) {
            & git --version
            if ($LASTEXITCODE -ne 0) { throw 'Git の動作確認に失敗しました。' }
        }
        if (-not $EnvironmentOnly) {
            $generated = Resolve-PipelinePath $root $config.output.generated_dir
            $intermediate = Resolve-PipelinePath $root $config.output.intermediate_dir
            $submissionRoot = Join-Path $generated $config.output.zip_name
            $runId = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
            $runRoot = Join-Path $intermediate $runId
            Assert-ChildPath $runRoot $root
            Assert-ChildPath $submissionRoot $root
            New-Item -ItemType Directory -Path $runRoot, $submissionRoot -Force | Out-Null
            $logRoot = Join-Path $root 'artifacts\portfolio\Logs'
            New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
            $summaryPath = Join-Path $logRoot "$runId.json"
            Start-Transcript -LiteralPath (Join-Path $logRoot "$runId.log") | Out-Null
            $transcribing = $true
            Write-Host "中間領域: $runRoot"
            $projFolder = if ($config.output.project_folder_name) { $config.output.project_folder_name } else { 'ソースコード' }
            $execFolder = if ($config.output.executable_folder_name) { $config.output.executable_folder_name } else { '実行ファイル' }
            if ($projFolder -eq $execFolder) { throw 'ソースと実行版のフォルダ名を分けてください。' }
            $exclude = if ($config.ContainsKey('exclude')) { @($config.exclude) } else { @('.*', 'desktop.ini', 'Thumbs.db', '__MACOSX', '*.pdb') }
            $downloadScript = Join-Path $root 'lib\download_file.py'
            foreach ($work in $works) {
                $name = $work.work_folder_name
                $record = [ordered]@{ work = $name; status = 'started'; source = ''; commit = ''; build = 'not-configured'; smoke = 'not-run'; download = 'not-configured'; document_ids = @(Get-ProgramSpecIds $work) }
                $records.Add($record)
                $workTemp = Join-Path $runRoot $name
                New-Item -ItemType Directory -Path $workTemp -Force | Out-Null
                $stage = Join-Path $generated ('.stage-' + $runId + '-' + $name)
                Assert-ChildPath $stage $root
                New-Item -ItemType Directory -Path $stage -Force | Out-Null
                try {
                    $source = Join-Path $workTemp 'Acquired'
                    if ($work.git_repository_url) {
                        $record.source = $work.git_repository_url
                        Invoke-PipelineTask "$name : Git 取得" {
                            $record.commit = Get-SourceFromGit $work.git_repository_url $source
                        }
                    } else {
                        $record.source = Resolve-PipelinePath $root $work.local_source_path
                        Invoke-PipelineTask "$name : ローカル収集" {
                            Copy-ItemWithExclude -Source $record.source -Destination $source -Exclude $exclude
                        }
                    }
                    $sourceRoot = $source
                    if ($work.source_subdirectory) {
                        $sourceRoot = Resolve-PipelinePath $source $work.source_subdirectory
                        Assert-ChildPath $sourceRoot $source
                    }
                    Invoke-PipelineTask "$name : 提出ソース配置" {
                        Copy-ItemWithExclude $sourceRoot (Join-Path $stage $projFolder) $exclude
                    }
                    if ($SkipDownload) { $record.download = 'skipped' }
                    else {
                        foreach ($specId in @(Get-ProgramSpecIds $work)) {
                            Invoke-PipelineTask "$name : 資料ダウンロード" {
                                Download-ProgramSpec $specId $stage $downloadScript $python
                            }
                            $record.download = 'passed'
                        }
                        if ($work.google_drive_zip_id) {
                            Invoke-PipelineTask "$name : 実行 ZIP 取得・展開" {
                                Deploy-ExecutableFromZip $work.google_drive_zip_id $stage $execFolder $downloadScript $python $workTemp $exclude
                            }
                            $record.download = 'passed'
                        }
                    }
                    if ($work.local_executable_path) {
                        Invoke-PipelineTask "$name : ローカル実行版配置" {
                            Deploy-ExecutableFromLocal $work.local_executable_path $stage $execFolder $root $workTemp $exclude
                        }
                    }
                    if ($work.project_msbuild_target_path) {
                        if ($SkipBuild) { $record.build = 'skipped' }
                        else {
                            Invoke-PipelineTask "$name : MSBuild・成果物配置" {
                                Invoke-MSBuildAndDeploy $work $sourceRoot (Join-Path $workTemp 'Build') (Join-Path $stage $execFolder) $exclude
                            }
                            $record.build = 'passed'
                        }
                    }
                    if ($work.ContainsKey('runtime_options') -and
                        -not ($SkipBuild -and -not (Test-Path -LiteralPath (Join-Path $stage $execFolder) -PathType Container))) {
                        Invoke-PipelineTask "$name : 実行版設定の適用" {
                            Set-ExecutableRuntimeOptions (Join-Path $stage $execFolder) $work.runtime_options
                        }
                        $record['runtime_options'] = $work.runtime_options
                    }
                    if ($SkipSmokeTest) { $record.smoke = 'skipped' }
                    else {
                        Invoke-PipelineTask "$name : 起動確認" {
                            $waitSeconds = if ($work.smoke_wait_seconds) { [int]$work.smoke_wait_seconds } else { 3 }
                            Test-ExecutableSmoke $stage $execFolder $work.test_executable_name $waitSeconds ([bool]$work.smoke_test_required)
                        }
                        $record.smoke = 'completed'
                    }
                    $record.status = 'passed'
                    $record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $stage '収集記録.json') -Encoding UTF8
                    Publish-PipelineWork $stage (Join-Path $submissionRoot $name) $generated
                } catch {
                    $record.status = 'failed'
                    $record['error'] = $_.Exception.Message
                    throw
                } finally {
                    if (Test-Path -LiteralPath $stage) {
                        Move-Item -LiteralPath $stage -Destination (Join-Path $workTemp 'Unpublished')
                    }
                }
            }
            Write-Host "成果物: $submissionRoot"
        }
    }
    $succeeded = $true
    Write-Host '--- 完了 ---' -ForegroundColor Green
} catch {
    $exitCode = 1
    Write-Host "失敗: $($_.Exception.Message)" -ForegroundColor Red
    if ($runRoot) { Write-Host "ログと中間ファイルを保持します: $runRoot" }
} finally {
    if ($summaryPath) {
        [ordered]@{ succeeded = $succeeded; target = $TargetWork; skip_download = [bool]$SkipDownload;
            skip_build = [bool]$SkipBuild; skip_smoke = [bool]$SkipSmokeTest; works = @($records.ToArray()) } |
            ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $summaryPath -Encoding UTF8
    }
    if ($transcribing) { Stop-Transcript | Out-Null }
    if ($succeeded -and -not $KeepIntermediate -and $runRoot) {
        Remove-PipelineDirectory $runRoot $root
    }
    if (-not $NoPause) { Read-Host '終了するには Enter キーを押してください...' | Out-Null }
}
exit $exitCode
