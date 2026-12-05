@{
    output = @{
        zip_name = 'LE3B_12_ササナミ_ソウシ_ValkyrieStrike'
        generated_dir = 'artifacts\portfolio\Generated'
        intermediate_dir = 'artifacts\portfolio\Intermediate'
        project_folder_name = 'ソースコード'
        executable_folder_name = '実行ファイル'
    }
    # 教材の除外規則に加え、この作品の既存中間ファイルを除く。
    # .obj は3Dモデルにも使うため、拡張子だけでは除外しない。
    exclude = @('.*', 'desktop.ini', 'Thumbs.db', '__MACOSX', '*.pdb', '*.log', '*.vcxproj.user', 'generated', 'tmp', 'backups')
    works = @(
        @{
            work_folder_name = '01_ValkyrieStrike'
            local_source_path = 'project'
            # Git で取得する場合は local_source_path を削除し、次を設定する。
            # git_repository_url = 'https://github.com/sasanamisoushi/CG2.git'
            # Git版のソースルートは project なので source_subdirectory = 'project' も指定する。
            google_drive_file_ids = @(
                '194vttqRAjqfevgc8lfg3_jPWMhLLUvSS' # プログラム説明資料 (VALKYRIE STRIKE)
                '1VpDLfQeTcX9egcnie7f8kizF-PwiOgfN' # ポートフォリオ
            )
            google_drive_zip_id = ''
            project_msbuild_target_path = 'CG2.sln'
            project_msbuild_configuration = 'Release'
            project_msbuild_platform = 'x64'
            project_build_copy_list = @(
                '..\generated\outputs\Release\ValkyrieStrike.exe'
                '..\generated\outputs\Release\dxcompiler.dll'
                '..\generated\outputs\Release\dxil.dll'
                '..\generated\outputs\Release\resources'
            )
            test_executable_name = 'ValkyrieStrike.exe'
            # 提出用の実行版では、タイトルからのデモ再生とクリア演出デモを無効化する。
            runtime_options = @{
                allowAttractDemo = $false
                playClearCinematicDemo = $false
            }
            smoke_test_required = $true
            smoke_wait_seconds = 3
        }
    )
}
