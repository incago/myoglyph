"""Bundle all assets into one offline, file://-safe page."""
import base64
from pathlib import Path

root = Path(__file__).resolve().parent
out = root.parent / ".build"
page = (root / "page.html").read_text(encoding="utf-8")
for tag, value in {
    "CSS": (root / "style.css").read_text(),
    "HANGUL": (root / "hangul.js").read_text(),
    "SCRIPT": "\n".join((root / file).read_text() for file in ("sim.js", "emg.js", "wear.js", "correction.js", "writing.js", "ble-load.js")),
    "WASM": base64.b64encode((out / "simulator.wasm").read_bytes()).decode("ascii"),
}.items():
    page = page.replace(f"/*{tag}*/", value)
(out / "StickS3.html").write_text(page, encoding="utf-8")
print(out / "StickS3.html")
