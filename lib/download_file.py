"""Google Drive のファイル取得。成功時のみ .part を正式名へ置き換える。"""
import argparse
import os
from pathlib import Path
import re
import sys

SCOPES = ["https://www.googleapis.com/auth/drive.readonly"]


def clean_filename(name):
    name = re.sub(r'[\x00-\x1f\\/:*?"<>|]', "_", name).rstrip(" .")
    if not name or name in {".", ".."}:
        name = "download"
    if re.match(r"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)", name, re.I):
        name = "_" + name
    return name


def get_credentials():
    from google.auth.transport.requests import Request
    from google.oauth2.credentials import Credentials
    from google_auth_oauthlib.flow import InstalledAppFlow
    from google.auth.exceptions import RefreshError

    folder = Path(__file__).resolve().parent
    token = folder / "token.json"
    credentials_file = folder / "credentials.json"
    creds = Credentials.from_authorized_user_file(str(token), SCOPES) if token.exists() else None
    if creds and creds.expired and creds.refresh_token:
        try:
            creds.refresh(Request())
        except RefreshError:
            creds = None
    if not creds or not creds.valid:
        if not credentials_file.is_file():
            raise FileNotFoundError("lib/credentials.json がありません。デスクトップアプリの OAuth 認証情報を配置してください。")
        flow = InstalledAppFlow.from_client_secrets_file(str(credentials_file), SCOPES)
        creds = flow.run_local_server(port=0)
    temporary_token = token.with_suffix(".json.part")
    temporary_token.write_text(creds.to_json(), encoding="utf-8")
    os.replace(temporary_token, token)
    return creds


class GoogleDriveClient:
    def __init__(self, service=None):
        if service is None:
            from googleapiclient.discovery import build
            service = build("drive", "v3", credentials=get_credentials(), cache_discovery=False)
        self.service = service

    def download_file_from_drive(self, file_id, output_dir):
        from googleapiclient.http import MediaIoBaseDownload
        metadata = self.service.files().get(
            fileId=file_id, fields="name,mimeType,capabilities/canDownload", supportsAllDrives=True
        ).execute()
        if not metadata.get("capabilities", {}).get("canDownload", True):
            raise PermissionError("このファイルはダウンロードできません。")
        mime_type = metadata.get("mimeType", "")
        name = clean_filename(metadata.get("name", "download"))
        if mime_type == "application/vnd.google-apps.presentation":
            if not name.lower().endswith(".pdf"):
                name += ".pdf"
            request = self.service.files().export_media(fileId=file_id, mimeType="application/pdf")
        elif mime_type.startswith("application/vnd.google-apps."):
            raise ValueError("対応する Google Workspace 形式は Google スライド（PDF出力）です。")
        else:
            request = self.service.files().get_media(fileId=file_id, supportsAllDrives=True)
        folder = Path(output_dir).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        destination = folder / name
        partial = folder / (name + ".part")
        try:
            with partial.open("wb") as stream:
                downloader = MediaIoBaseDownload(stream, request)
                done = False
                while not done:
                    status, done = downloader.next_chunk(num_retries=3)
                    if status:
                        print(f"ダウンロード: {int(status.progress() * 100)}%", flush=True)
            os.replace(partial, destination)
        finally:
            partial.unlink(missing_ok=True)
        print(f"保存しました: {destination}", flush=True)
        return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file_id", nargs="?")
    parser.add_argument("output_dir", nargs="?")
    parser.add_argument("--authenticate", action="store_true")
    args = parser.parse_args()
    if args.authenticate:
        get_credentials()
        print("認証を確認しました。")
    elif args.file_id and args.output_dir:
        GoogleDriveClient().download_file_from_drive(args.file_id, args.output_dir)
    else:
        parser.error("file_id と output_dir、または --authenticate を指定してください。")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        print(f"取得失敗: {error}", file=sys.stderr)
        sys.exit(1)
