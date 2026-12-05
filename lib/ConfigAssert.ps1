function Assert-FolderName {
    param([string]$Name, [string]$Field)
    if ([string]::IsNullOrWhiteSpace($Name) -or $Name -in @('.', '..') -or
        $Name.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or $Name -match '[. ]$' -or
        $Name -match '^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)') {
        throw "$Field は有効な単一のフォルダ名にしてください: $Name"
    }
}

function Assert-Config {
    param([hashtable]$Config, [string]$RootPath)
    if ($null -eq $Config.output) { throw 'config.psd1 に output がありません。' }
    foreach ($field in @('zip_name', 'generated_dir', 'intermediate_dir')) {
        if ([string]::IsNullOrWhiteSpace($Config.output[$field])) { throw "output.$field が不足しています。" }
    }
    Assert-FolderName $Config.output.zip_name 'output.zip_name'
    foreach ($field in @('project_folder_name', 'executable_folder_name')) {
        if ($Config.output[$field]) { Assert-FolderName $Config.output[$field] "output.$field" }
    }
    $generated = Resolve-PipelinePath $RootPath $Config.output.generated_dir
    $intermediate = Resolve-PipelinePath $RootPath $Config.output.intermediate_dir
    Assert-ChildPath $generated $RootPath
    Assert-ChildPath $intermediate $RootPath
    if ($generated -eq $intermediate -or $generated.StartsWith($intermediate + '\', [StringComparison]::OrdinalIgnoreCase) -or
        $intermediate.StartsWith($generated + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Generated と Intermediate は独立したフォルダにしてください。' }
    if (@($Config.works).Count -eq 0) { throw 'works に1作品以上を設定してください。' }
    $names = @{}
    foreach ($work in $Config.works) {
        Assert-FolderName $work.work_folder_name 'works.work_folder_name'
        if ($names.ContainsKey($work.work_folder_name)) { throw "作品名が重複しています: $($work.work_folder_name)" }
        $names[$work.work_folder_name] = $true
        $hasGit = -not [string]::IsNullOrWhiteSpace($work.git_repository_url)
        $hasLocal = -not [string]::IsNullOrWhiteSpace($work.local_source_path)
        if ([int]$hasGit + [int]$hasLocal -ne 1) { throw "$($work.work_folder_name): Git URL と local_source_path はどちらか一方だけ指定してください。" }
        if ($hasGit -and $work.git_repository_url.StartsWith('-')) { throw 'Git URL が不正です。' }
        if ($hasLocal) {
            $local = Resolve-PipelinePath $RootPath $work.local_source_path
            if (-not (Test-Path -LiteralPath $local -PathType Container)) { throw "local_source_path が存在しません: $local" }
            # 自分の出力や中間領域を再帰的に取り込まない。
            foreach ($path in @($generated, $intermediate)) {
                if ($local -eq $path -or $path.StartsWith($local + '\', [StringComparison]::OrdinalIgnoreCase) -or
                    $local.StartsWith($path + '\', [StringComparison]::OrdinalIgnoreCase)) { throw '収集元とパイプライン出力を重ねることはできません。' }
            }
        }
        if ($work.local_executable_path -and $work.google_drive_zip_id) { throw '実行版の取得元が重複しています。' }
        if ($work.local_executable_path -and -not (Test-Path -LiteralPath (Resolve-PipelinePath $RootPath $work.local_executable_path))) {
            throw "local_executable_path が存在しません: $($work.local_executable_path)"
        }
        if ($work.project_msbuild_target_path -and -not $work.project_build_output_relative_path -and -not $work.project_build_copy_list) {
            throw 'ビルド成果物の出力フォルダまたはコピー一覧を指定してください。'
        }
        if ($work.ContainsKey('runtime_options') -and $work.runtime_options -isnot [hashtable]) {
            throw 'runtime_options はハッシュテーブルで指定してください。'
        }
    }
}
