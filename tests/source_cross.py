"""Reproduce the two-way source experiment from the SHIT 1.0 film."""
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import release  # noqa: E402

CLI = ROOT / "shit.exe"
TRACE = ROOT / "build" / "trace.exe"
SHIFT = bytes((value + 131) % 256 for value in range(256))


def ordered_files(root):
    files = [p.relative_to(root) for p in root.rglob("*") if p.is_file()]
    # Match Windows ordinal UTF-16 ordering, including directory separators.
    return sorted(files, key=lambda p: str(p).encode("utf-16-be"))


def pack(folder, archive, logical):
    release.run(CLI, "pack", folder, "-o", archive)
    raw = archive.read_bytes()
    if (len(raw) != 1024 or raw[16] != 1 or
            raw[32:64] != hashlib.sha256(logical).digest()):
        raise ValueError("Logical file order or archive size mismatch")


def main(work):
    source, other = work / "reference", work / "alternate"
    a, b = work / "source.shit", work / "alternate.shit"
    bundle = work / "source.zip"
    release.source_zip(bundle)
    with zipfile.ZipFile(bundle) as z:
        z.extractall(source)
    files = ordered_files(source)
    for name in files:
        mapped = other / name
        mapped.parent.mkdir(exist_ok=True, parents=True)
        mapped.write_bytes((source / name).read_bytes().translate(SHIFT))
    original = b"".join((source / name).read_bytes() for name in files)
    alternate = b"".join((other / name).read_bytes() for name in ordered_files(other))
    if len(original) != len(alternate) or any(x == y for x, y in zip(original, alternate)):
        raise ValueError("Expected every single byte to change")
    print(f"{len(files)} files, {len(original)} bytes, zero unchanged positions", flush=True)
    pack(source, a, original)
    pack(other, b, alternate)
    (work / "original.bin").write_bytes(original)
    (work / "mapped.bin").write_bytes(alternate)
    subprocess.run([TRACE], cwd=work, check=True)

    for packet, ref, target in [(a, other, source), (b, source, other)]:
        restored = work / (target.name + "-restored")
        release.run(CLI, "unpack", packet, "--ref", ref, "-o", restored)
        count = release.compare(target, restored)
        print(f"PASS {packet.name} + {ref.name}: {count} files match {target.name} byte for byte")

    # Break the bijection at a single position. A second occurrence must stay
    # untouched so the corruption cannot be another legal renaming.
    index = next(i for i, symbol in enumerate(alternate) if alternate.count(symbol) > 1)
    for name in files:
        path = other / name
        if index < path.stat().st_size:
            data = bytearray(path.read_bytes())
            data[index] ^= 1
            path.write_bytes(data)
            break
        index -= path.stat().st_size
    rejected = work / "bad"
    result = subprocess.run([CLI, "unpack", a, "--ref", other, "-o", rejected],
                            capture_output=True)
    if result.returncode != 4 or rejected.exists() or any(work.glob(".shit-*.tmp")):
        raise ValueError("Invalid reference did not fail cleanly")
    print("PASS broken reference: exit 4, no output")


if __name__ == "__main__":
    if not TRACE.is_file() or not CLI.is_file():
        raise SystemExit("Run mingw32-make cross from the repository root.")
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="source-cross-") as directory:
        main(Path(directory))
