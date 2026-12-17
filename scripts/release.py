"""Build the SHIT 1.0 portable ZIP and the paired source ZIP / 1 KiB archive."""
from pathlib import Path, PurePosixPath
import argparse
import filecmp
import hashlib
import os
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "SHIT-1.0"
PROGRAMS = ("SHIT Studio.exe", "shitcore.dll", "shit.exe")

# Intentionally explicit. A build folder, a local config, an extra screenshot or
# an untracked copy of a source file must never become a release attachment.
PUBLIC = {
    "": ".gitattributes .gitignore LICENSE Makefile README.md README.en.md",
    "src": """
        api.cpp api.h archive.cpp bits.cpp codec.cpp collection.cpp core.hpp
        files.hpp format.cpp format.hpp main.cpp pipeline.cpp service.cpp
        small_io.hpp tree.cpp version.rc windows.cpp
    """,
    "desktop": """
        app.manifest Build.ps1 Engine.cs Files.cs FolderPicker.cs Graphics.cs
        Jobs.cs Settings.cs Shell.cs Styles.xaml Views.cs
    """,
    "art": "bundle.png open.png press.cpp render.ps1",
    "docs": "FORMAT-v1.md FORMAT-v2.md FORMAT-v2.en.md PERFORMANCE.md 使用说明.txt Quickstart.en.txt",
    "docs/images": "light.png dark.png",
    "examples": "banana.bin banana.shit wrong.bin xyz.bin xyz.shit",
    "scripts": "release.py",
    "tests": """
        benchmark.py DesktopTests.cs integration.py large.py many.py micro.cpp
        profile_v1.cpp source_cross.py trace.cpp unit.cpp v2_checks.hpp
    """,
    "results": """
        desktop-tests.txt integration.txt large.txt many-final.txt
        many-serial.txt many.txt micro.txt unit.txt
    """,
}


def sources():
    names = [(PurePosixPath(folder) / name).as_posix()
             for folder, listing in PUBLIC.items() for name in listing.split()]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate path in the source manifest")
    return sorted(names)


def contents(name):
    file = ROOT / name
    if file.resolve() != file or not file.is_file() or not file.is_relative_to(ROOT):
        raise ValueError(f"Expected an ordinary file: {name}")
    return file.read_bytes()


def write_zip(dest, entries):
    # A fixed ZIP date and no per-host extra fields. Binary payloads stay intact.
    with zipfile.ZipFile(dest, "x") as bundle:
        for src, target in entries:
            info = zipfile.ZipInfo(target, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 0
            info.external_attr = 0x20
            bundle.writestr(info, contents(src), compress_type=zipfile.ZIP_DEFLATED,
                            compresslevel=9)
    with zipfile.ZipFile(dest) as bundle:
        if bundle.testzip() is not None:
            raise ValueError(f"CRC failed: {dest.name}")


def source_zip(dest):
    write_zip(dest, ((name, name) for name in sources()))


def run(exe, *args):
    result = subprocess.run([exe, *args], capture_output=True, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or f"Exit {result.returncode}")
    return result.stdout.strip()


def compare(reference, restored):
    def paths(root):
        return {p.relative_to(root) for p in root.rglob("*") if p.is_file()}
    originals = paths(reference)
    if paths(restored) != originals:
        raise ValueError("Restored file set differs")
    for rel in sorted(originals):
        if (reference / rel).read_bytes() != (restored / rel).read_bytes():
            raise ValueError(f"Restored bytes differ: {rel}")
    return len(originals)


def release(output, film=None):
    output.mkdir(exist_ok=True, parents=True)
    names = [NAME + suffix for suffix in ("-Windows-x64.zip", "-source.zip", "-source.shit")]
    if film is not None:
        if not film.is_file() or film.suffix.lower() != ".mp4":
            raise ValueError("The optional film must be an existing MP4 file")
        names.append(NAME + "-Film.shit")
    for name in [*names, "SHA256SUMS.txt"]:
        if (output / name).exists():
            raise FileExistsError(f"Refusing to overwrite {name}. Choose another --out.")
    # Extract and test the deliverable, not an executable found in PATH.
    with tempfile.TemporaryDirectory(dir=output, prefix="verify-") as temp:
        work = Path(temp)
        products = [work / name for name in names]
        windows, source, packet = products[:3]
        entries = [(name, name) for name in PROGRAMS]
        entries += [("docs/使用说明.txt", "使用说明.txt"), ("docs/Quickstart.en.txt", "Quickstart.en.txt")]
        entries.append(("LICENSE", "LICENSE"))
        write_zip(windows, entries)
        source_zip(source)
        reference = work / "reference"
        restored = work / "restored"
        with zipfile.ZipFile(windows) as z:
            z.extractall(work / "program")
        with zipfile.ZipFile(source) as z:
            z.extractall(reference)
        cli = work / "program" / "shit.exe"
        if run(cli, "--version") != "SHIT 1.0":
            raise ValueError("Build SHIT 1.0 before packaging")
        print(run(cli, "pack", reference, "-o", packet))
        if packet.stat().st_size != 1024:
            raise ValueError("Unexpected .shit length")
        print(run(cli, "inspect", packet))
        print(run(cli, "unpack", packet, "--ref", reference, "-o", restored))
        count = compare(reference, restored)
        print(f"PASS {count} source files restored byte for byte by the portable CLI")
        if film is not None:
            # Only the 1 KiB packet leaves the temporary verification area.
            film_packet = products[3]
            recovered = work / "recovered.mp4"
            print(run(cli, "pack", film, "-o", film_packet))
            print(run(cli, "unpack", film_packet, "--ref", film, "-o", recovered))
            if film_packet.stat().st_size != 1024 or not filecmp.cmp(film, recovered, shallow=False):
                raise ValueError("Film verification failed")
            print(f"PASS {film.stat().st_size} film bytes matched")
        sums = "".join(f"{hashlib.sha256(f.read_bytes()).hexdigest()}  {f.name}\n"
                       for f in products)
        (work / "SHA256SUMS.txt").write_bytes(sums.encode("ascii"))
        for name in [*names, "SHA256SUMS.txt"]:
            os.rename(work / name, output / name)
        print(sums, end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--film", type=Path, help="Optional local MP4 to pack and verify. Only its .shit is included.")
    args = parser.parse_args()
    release(args.out.resolve(), args.film.resolve() if args.film else None)
