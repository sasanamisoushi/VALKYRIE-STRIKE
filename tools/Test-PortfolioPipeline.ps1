[CmdletBinding()]
param([switch]$KeepTestData)
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$env:PYTHONUTF8 = '1'
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
. (Join-Path $root 'lib\FileUtils.ps1')
. (Join-Path $root 'lib\ConfigAssert.ps1')
. (Join-Path $root 'lib\BuildUtils.ps1')
. (Join-Path $root 'lib\PipelineTasks.ps1')
$testRoot = Join-Path $root ('artifacts\portfolio\Tests\' + [Guid]::NewGuid().ToString('N'))
$source = Join-Path $testRoot 'Input'
New-Item -ItemType Directory -Path (Join-Path $source 'nested'), (Join-Path $source '.vscode') -Force | Out-Null
$passed = 0
function Check {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw "検証失敗: $Message" }
    $script:passed++
    Write-Host "PASS: $Message"
}
function Expect-Failure {
    param([scriptblock]$Action, [string]$Message)
    $failed = $false
    try { & $Action | Out-Null } catch { $failed = $true }
    Check $failed $Message
}
function Write-TestConfig {
    param([string]$Path, [string]$Repo = '', [bool]$BrokenBuild = $false)
    $localSetting = if ($Repo) { "git_repository_url = '$Repo'" } else { "local_source_path = '$source'" }
    $target = if ($BrokenBuild) { 'Missing.csproj' } else { 'Smoke.csproj' }
    @"
@{
 output = @{ zip_name = 'Submission'; generated_dir = '$testRoot\Generated'; intermediate_dir = '$testRoot\Intermediate' }
 works = @(@{ work_folder_name = '01_Test'; $localSetting
 project_msbuild_target_path = '$target'; project_msbuild_configuration = 'Release'; project_msbuild_platform = 'x64'
 project_build_output_relative_path = 'bin\Release'; test_executable_name = 'Smoke.exe'; smoke_test_required = `$true; smoke_wait_seconds = 1
 runtime_options = @{ allowAttractDemo = `$false; playClearCinematicDemo = `$false } })
}
"@ | Set-Content -LiteralPath $Path -Encoding UTF8
}
function Run-Pipeline {
    param([string[]]$Extra)
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'PortfolioPipeline.ps1') -ConfigPath $configPath -NoPause @Extra
    return $LASTEXITCODE
}

try {
    $documentIds = @(Get-ProgramSpecIds @{ google_drive_file_ids = @('first_id', 'second_id') })
    Check (($documentIds.Count -eq 2) -and $documentIds[0] -eq 'first_id' -and $documentIds[1] -eq 'second_id') '複数の資料IDを順序どおり処理'
    $documentIds = @(Get-ProgramSpecIds @{ google_drive_file_id = 'legacy_id'; google_drive_file_ids = @('legacy_id', 'next_id') })
    Check (($documentIds.Count -eq 2) -and $documentIds[0] -eq 'legacy_id') '単一資料設定との互換性と重複排除'
    Check (@(Get-ProgramSpecIds @{}).Count -eq 0) '資料未指定時はダウンロードなし'
    Expect-Failure { Get-ProgramSpecIds @{ google_drive_file_ids = @('https://drive.google.com/file/d/id/view') } } 'ファイルID欄のURL誤入力を検出'
    'keep-source' | Set-Content -LiteralPath (Join-Path $source 'nested\main.cpp') -Encoding UTF8
    'keep-image' | Set-Content -LiteralPath (Join-Path $source 'nested\texture.png') -Encoding UTF8
    'keep-model' | Set-Content -LiteralPath (Join-Path $source 'nested\model.obj') -Encoding UTF8
    'keep-license' | Set-Content -LiteralPath (Join-Path $source 'LICENSE') -Encoding UTF8
    foreach ($file in @('Thumbs.db', 'desktop.ini', 'debug.pdb', '.vscode\settings.json')) {
        'exclude' | Set-Content -LiteralPath (Join-Path $source $file) -Encoding UTF8
    }
    $copy = Join-Path $testRoot 'Copy'
    Copy-ItemWithExclude $source $copy
    Check ((Test-Path -LiteralPath (Join-Path $copy 'nested\main.cpp')) -and (Test-Path -LiteralPath (Join-Path $copy 'nested\texture.png'))) 'サブフォルダのソースと画像を保持'
    Check (Test-Path -LiteralPath (Join-Path $copy 'nested\model.obj')) '3Dモデル .obj を保持'
    Check (-not (Test-Path -LiteralPath (Join-Path $copy '.vscode'))) 'ドットフォルダを除外'
    Check (-not (Test-Path -LiteralPath (Join-Path $copy 'Thumbs.db'))) 'OS管理ファイルを除外'
    Check (-not (Test-Path -LiteralPath (Join-Path $copy 'debug.pdb'))) 'PDBを除外'
    Expect-Failure { Recreate-Directory $root $root } 'ワークスペース自体の削除を拒否'
    Expect-Failure { Copy-ItemWithExclude $source (Join-Path $source 'Recursive') } 'コピー先の再帰的取り込みを拒否'

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zipRoot = Join-Path $testRoot 'ZipInput'
    New-Item -ItemType Directory -Path (Join-Path $zipRoot 'Wrapper') -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $source 'LICENSE') -Destination (Join-Path $zipRoot 'Wrapper\LICENSE')
    $zip = Join-Path $testRoot 'valid.zip'
    [IO.Compression.ZipFile]::CreateFromDirectory($zipRoot, $zip)
    Expand-AndFlattenArchive $zip (Join-Path $testRoot 'Extracted') (Join-Path $testRoot 'ZipOutput') $testRoot @('.*')
    Check (Test-Path -LiteralPath (Join-Path $testRoot 'ZipOutput\LICENSE')) '単一ラッパーフォルダのZIPを展開'
    $badZip = Join-Path $testRoot 'invalid.zip'
    $zipFile = [IO.Compression.ZipFile]::Open($badZip, [IO.Compression.ZipArchiveMode]::Create)
    $zipFile.CreateEntry('../outside.txt') | Out-Null
    $zipFile.Dispose()
    Expect-Failure { Expand-AndFlattenArchive $badZip (Join-Path $testRoot 'BadExtract') (Join-Path $testRoot 'BadOutput') $testRoot @() } 'ZIPの領域外パスを拒否'

    # 実際の C# コンパイルと短時間の起動を使い、MSBuild 呼び出しを検証する。
    @'
<Project ToolsVersion="Current" DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
 <PropertyGroup><OutputType>Exe</OutputType><TargetFrameworkVersion>v4.8</TargetFrameworkVersion><AssemblyName>Smoke</AssemblyName><OutputPath>bin\Release\</OutputPath><UseSharedCompilation>false</UseSharedCompilation></PropertyGroup>
 <ItemGroup><Compile Include="Smoke.cs" /></ItemGroup>
 <Import Project="$(MSBuildToolsPath)\Microsoft.CSharp.targets" />
</Project>
'@ | Set-Content -LiteralPath (Join-Path $source 'Smoke.csproj') -Encoding UTF8
    'class Smoke { static int Main() { return 0; } }' | Set-Content -LiteralPath (Join-Path $source 'Smoke.cs') -Encoding UTF8
    $configPath = Join-Path $testRoot 'config.psd1'
    Write-TestConfig $configPath
    $runExit = Run-Pipeline @('-SkipDownload') | Select-Object -Last 1
    Check ($runExit -eq 0) 'MSBuild・配置・起動確認の正常系が終了コード0'
    $published = Join-Path $testRoot 'Generated\Submission\01_Test'
    $publishedExe = Join-Path $published '実行ファイル\Smoke.exe'
    Check (Test-Path -LiteralPath $publishedExe) '検証済みEXEを成果物へ配置'
    $runtimePath = Join-Path $published '実行ファイル\resources\runtime_options.json'
    $runtimeOptions = Get-Content -LiteralPath $runtimePath -Raw -Encoding UTF8 | ConvertFrom-Json
    Check (($runtimeOptions.allowAttractDemo -eq $false) -and ($runtimeOptions.playClearCinematicDemo -eq $false)) '提出用の実行設定でデモとクリア演出デモを無効化'
    Set-ExecutableRuntimeOptions (Join-Path $published '実行ファイル') @{ allowAttractDemo = $true }
    Set-ExecutableRuntimeOptions (Join-Path $published '実行ファイル') @{ allowAttractDemo = $false; playClearCinematicDemo = $false }
    $runtimeOptions = Get-Content -LiteralPath $runtimePath -Raw -Encoding UTF8 | ConvertFrom-Json
    Check ($runtimeOptions.allowAttractDemo -eq $false) '取得元のデモ有効設定も提出用設定で上書き'
    Check (@(Get-ChildItem -LiteralPath (Join-Path $testRoot 'Intermediate') -Directory).Count -eq 0) '正常終了時は実行ごとの中間領域を削除'
    $oldHash = (Get-FileHash -LiteralPath $publishedExe).Hash
    $runExit = Run-Pipeline @('-TargetWork', 'Unknown') | Select-Object -Last 1
    Check ($runExit -eq 1) '存在しない TargetWork で停止'
    Check ((Get-FileHash -LiteralPath $publishedExe).Hash -eq $oldHash) '対象指定の失敗でも前回成果物を保持'

    # 設定の重複と欠落を処理開始前に検出する。
    $config = Import-PowerShellDataFile -LiteralPath $configPath
    $config.works[0].git_repository_url = 'invalid'
    Expect-Failure { Assert-Config $config $root } 'Gitとローカルの二重指定を拒否'
    $config.works[0].Remove('git_repository_url')
    $config.works[0].runtime_options = 'invalid'
    Expect-Failure { Assert-Config $config $root } '不正な実行設定を処理開始前に拒否'
    $config.works = @()
    Expect-Failure { Assert-Config $config $root } '空の作品リストを拒否'

    # 正常に clone できるローカルリポジトリを作る。グローバル設定は変更しない。
    & git init $source | Out-Host
    & git -C $source add . | Out-Host
    & git -C $source -c user.name=PipelineTest -c user.email=pipeline-test@example.invalid commit -m fixture | Out-Host
    if ($LASTEXITCODE -ne 0) { throw '検証用Gitリポジトリを作成できません。' }
    $repoUri = ([Uri]$source).AbsoluteUri
    Write-TestConfig $configPath $repoUri
    $runExit = Run-Pipeline @('-SkipDownload', '-KeepIntermediate') | Select-Object -Last 1
    Check ($runExit -eq 0) 'Git取得からビルド・起動まで成功'
    Check (-not (Test-Path -LiteralPath (Join-Path $published 'ソースコード\.git'))) '提出ソースにGit管理情報が入らない'
    $manifest = Get-Content -LiteralPath (Join-Path $published '収集記録.json') -Raw | ConvertFrom-Json
    Check ($manifest.commit -match '^[a-f0-9]{40}$') '取得コミットを記録'
    Write-TestConfig $configPath ($repoUri + '-missing')
    $runExit = Run-Pipeline @('-SkipDownload') | Select-Object -Last 1
    Check ($runExit -eq 1) 'Git取得失敗を終了コード1で通知'
    Check (Test-Path -LiteralPath $publishedExe) '取得失敗時も前回成果物を保持'

    # エラーになる MSBuild ターゲットで、ログと中間ソースの保持を検証する。
    '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003"><Target Name="Build"><Error Text="intentional failure" /></Target></Project>' |
        Set-Content -LiteralPath (Join-Path $source 'Smoke.csproj') -Encoding UTF8
    Write-TestConfig $configPath
    $runExit = Run-Pipeline @('-SkipDownload') | Select-Object -Last 1
    Check ($runExit -eq 1) 'MSBuild失敗を終了コード1で通知'
    Check (@(Get-ChildItem -LiteralPath (Join-Path $testRoot 'Intermediate') -Filter 'msbuild.log' -Recurse).Count -gt 0) 'ビルド失敗のmsbuild.logを保持'
    Check (Test-Path -LiteralPath $publishedExe) 'ビルド失敗時も前回成果物を保持'

    Expect-Failure { Test-ExecutableSmoke $published 'Empty' '' 1 $true } 'EXE欠落を必須設定では失敗にする'
    Test-ExecutableSmoke $published 'Empty' '' 1 $false
    Check $true 'EXE欠落を任意設定では省略する'
    # 起動継続中のプロセスは後始末され、異常終了は検出される。
    $smokeDir = Join-Path $testRoot 'SmokeProcesses\exe'
    New-Item -ItemType Directory -Path $smokeDir -Force | Out-Null
    Add-Type -TypeDefinition 'public class WaitApp { public static void Main() { System.Threading.Thread.Sleep(30000); } }' -OutputAssembly (Join-Path $smokeDir 'WaitApp.exe') -OutputType ConsoleApplication
    Test-ExecutableSmoke (Split-Path $smokeDir -Parent) 'exe' 'WaitApp.exe' 1 $true
    Check (@(Get-Process WaitApp -ErrorAction SilentlyContinue).Count -eq 0) '起動確認後にプロセスを残さない'
    Add-Type -TypeDefinition 'public class FailApp { public static void Main() { System.Environment.Exit(7); } }' -OutputAssembly (Join-Path $smokeDir 'FailApp.exe') -OutputType ConsoleApplication
    Expect-Failure { Test-ExecutableSmoke (Split-Path $smokeDir -Parent) 'exe' 'FailApp.exe' 1 $true } '起動直後の異常終了を検出'
    Write-Host "全 $passed 件の検証に成功しました。" -ForegroundColor Green
} finally {
    if (-not $KeepTestData) { Remove-PipelineDirectory $testRoot $root }
    else { Write-Host "検証データ: $testRoot" }
}
