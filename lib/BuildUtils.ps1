function Find-MSBuildPath {
    $command = Get-Command MSBuild.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $found = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe')
        if ($LASTEXITCODE -eq 0 -and $found.Count -gt 0 -and (Test-Path -LiteralPath $found[0])) { return $found[0] }
    }
    foreach ($version in @('18', '2022', '2019')) {
        foreach ($edition in @('Community', 'Professional', 'Enterprise', 'BuildTools')) {
            foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
                $candidate = Join-Path $base "Microsoft Visual Studio\$version\$edition\MSBuild\Current\Bin\MSBuild.exe"
                if (Test-Path -LiteralPath $candidate) { return $candidate }
            }
        }
    }
    throw 'MSBuild.exe が見つかりません。Visual Studio の C++ 開発環境を確認してください。'
}

function Invoke-MSBuildAndDeploy {
    param([hashtable]$Work, [string]$SourcePath, [string]$BuildRoot, [string]$ExecutablePath, [string[]]$Exclude)
    New-Item -ItemType Directory -Path $BuildRoot -Force | Out-Null
    $buildSource = Join-Path $BuildRoot 'Source'
    Copy-ItemWithExclude $SourcePath $buildSource $Exclude
    $target = Resolve-PipelinePath $buildSource $Work.project_msbuild_target_path
    Assert-ChildPath $target $BuildRoot
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "ビルド対象が見つかりません: $target" }
    $configuration = if ($Work.project_msbuild_configuration) { $Work.project_msbuild_configuration } else { 'Release' }
    $platform = if ($Work.project_msbuild_platform) { $Work.project_msbuild_platform } else { 'x64' }
    $log = Join-Path $BuildRoot 'msbuild.log'
    $msbuild = Find-MSBuildPath
    $buildArgs = @($target, '/t:Build', "/p:Configuration=$configuration", "/p:Platform=$platform", '/nr:false', '/m', '/fl', "/flp:logfile=$log;verbosity=normal;encoding=UTF-8")
    & $msbuild @buildArgs
    if ($LASTEXITCODE -ne 0) { throw "MSBuild が終了コード $LASTEXITCODE で失敗しました。ログ: $log" }
    if ($Work.project_build_copy_list) {
        foreach ($relative in $Work.project_build_copy_list) {
            $source = Resolve-PipelinePath $buildSource $relative
            Assert-ChildPath $source $BuildRoot
            if (-not (Test-Path -LiteralPath $source)) { throw "ビルド成果物がありません: $source" }
            Copy-ItemWithExclude $source (Join-Path $ExecutablePath (Split-Path $source -Leaf)) $Exclude
        }
    } else {
        $source = Resolve-PipelinePath $buildSource $Work.project_build_output_relative_path
        Assert-ChildPath $source $BuildRoot
        Copy-ItemWithExclude $source $ExecutablePath $Exclude
    }
}
