"""Persistence across processes, using synthetic fixtures only."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

with TemporaryDirectory(dir=".build") as tmp:
    root = Path(tmp)
    def run(*args, expected=0):
        p = subprocess.run([".build/model-bank", root, "test", *args],
                           text=True, capture_output=True)
        assert p.returncode == expected, (args, p)
        return p.stdout

    mock = ("g5m", "mock")
    cnn = Path(".build/fixture/model.g5m")
    tcn = cnn.with_name("tcn.g5m")
    assert "active=A" in run(*mock, "install", cnn)
    assert "active=B" in run(*mock, "install", tcn)
    run("g5m", "real", "install", cnn, expected=4)
    run("g5s", "mock", "install", cnn.with_suffix(".g5s"))
    run(*mock, "export", root/"latest")
    assert (root/"latest").read_bytes() == tcn.read_bytes()
    (root/"test.g5m.mock/B.bin").write_bytes(b"incomplete")
    assert "active=A" in run(*mock, "status")
    run(*mock, "export", root/"latest", expected=6)
    run(*mock, "export", root/"previous")
    assert (root/"previous").read_bytes() == cnn.read_bytes()
    assert (root/"latest").read_bytes() == tcn.read_bytes()
    (root/"test.g5m.mock/A.bin").write_bytes(b"corrupted")
    run(*mock, "status", expected=5)
    assert "active=A" in run("g5s", "mock", "status")
    print("PASS  model files across restarts, source separation and safe export")
