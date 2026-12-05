"""Drive 通信を模擬し、保存完了・失敗時の処理を検証する。"""
import importlib.util
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

MODULE_PATH = Path(__file__).resolve().parents[1] / "lib" / "download_file.py"
spec = importlib.util.spec_from_file_location("portfolio_download", MODULE_PATH)
download = importlib.util.module_from_spec(spec)
spec.loader.exec_module(download)


class FakeRequest:
    def __init__(self, metadata=None):
        self.metadata = metadata

    def execute(self):
        return self.metadata


class FakeFiles:
    def __init__(self, name="test.zip", mime="application/zip", allowed=True):
        self.metadata = {"name": name, "mimeType": mime, "capabilities": {"canDownload": allowed}}
        self.exported = False

    def get(self, **kwargs):
        return FakeRequest(self.metadata)

    def get_media(self, **kwargs):
        return FakeRequest()

    def export_media(self, **kwargs):
        self.exported = True
        return FakeRequest()


class FakeDownloader:
    fail = False

    def __init__(self, stream, request):
        self.stream = stream

    def next_chunk(self, **kwargs):
        self.stream.write(b"new-content")
        if self.fail:
            raise OSError("intentional network failure")
        return None, True


class DownloadTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.folder = Path(self.temp.name)
        fake_http = types.ModuleType("googleapiclient.http")
        fake_http.MediaIoBaseDownload = FakeDownloader
        self.modules = patch.dict(sys.modules, {"googleapiclient": types.ModuleType("googleapiclient"), "googleapiclient.http": fake_http})
        self.modules.start()
        FakeDownloader.fail = False

    def tearDown(self):
        self.modules.stop()
        self.temp.cleanup()

    def client(self, files):
        return download.GoogleDriveClient(types.SimpleNamespace(files=lambda: files))

    def test_download_is_published_only_when_complete(self):
        result = self.client(FakeFiles()).download_file_from_drive("id", self.folder)
        self.assertEqual(result.read_bytes(), b"new-content")
        self.assertFalse(list(self.folder.glob("*.part")))

    def test_failed_download_preserves_existing_and_removes_partial(self):
        target = self.folder / "test.zip"
        target.write_bytes(b"previous-content")
        FakeDownloader.fail = True
        with self.assertRaises(OSError):
            self.client(FakeFiles()).download_file_from_drive("id", self.folder)
        self.assertEqual(target.read_bytes(), b"previous-content")
        self.assertFalse(list(self.folder.glob("*.part")))

    def test_slides_export_as_pdf(self):
        files = FakeFiles("slides", "application/vnd.google-apps.presentation")
        result = self.client(files).download_file_from_drive("id", self.folder)
        self.assertTrue(files.exported)
        self.assertEqual(result.name, "slides.pdf")

    def test_permission_failure_does_not_create_output(self):
        with self.assertRaises(PermissionError):
            self.client(FakeFiles(allowed=False)).download_file_from_drive("id", self.folder)
        self.assertEqual(list(self.folder.iterdir()), [])

    def test_unsupported_workspace_format_is_explicit_error(self):
        with self.assertRaises(ValueError):
            self.client(FakeFiles(mime="application/vnd.google-apps.folder")).download_file_from_drive("id", self.folder)

    def test_windows_filename_sanitization(self):
        for name in ["../bad.zip", "a/b.zip", "CON", "nul.txt", "..", "x:y?.zip"]:
            result = download.clean_filename(name)
            self.assertNotIn("/", result)
            self.assertNotIn("\\", result)
            self.assertNotIn(result.upper(), ["CON", "NUL.TXT", ".."])


if __name__ == "__main__":
    unittest.main()
