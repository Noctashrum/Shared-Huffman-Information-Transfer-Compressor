"""Optional Windows 4 GiB+ CLI round trip. Uses a private temporary directory."""
import ctypes as ct
from ctypes import wintypes as win
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
SIZE = (1 << 32) + 123
CHUNK = 1 << 20


class ProcessMemoryCounters(ct.Structure):
    _fields_ = [("cb", win.DWORD), ("PageFaultCount", win.DWORD)] + [
        (name, ct.c_size_t) for name in (
            "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
            "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage",
            "PagefileUsage", "PeakPagefileUsage"
        )
    ]


def measure(*args):
    start = time.perf_counter()
    with subprocess.Popen([ROOT / "shit.exe", *args], stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, encoding="utf8") as p:
        stdout, stderr = p.communicate()
        if p.returncode:
            raise RuntimeError(f"exit {p.returncode}: {stderr}")
        info = ProcessMemoryCounters()
        info.cb = ct.sizeof(info)
        query = ct.WinDLL("psapi", use_last_error=True).GetProcessMemoryInfo
        query.argtypes = (win.HANDLE, ct.POINTER(ProcessMemoryCounters), win.DWORD)
        query.restype = win.BOOL
        if not query(int(p._handle), ct.byref(info), info.cb):
            raise ct.WinError(ct.get_last_error())
        print(f"{args[0]}: {time.perf_counter()-start:.3f} s, "
              f"PeakWorkingSetSize={info.PeakWorkingSetSize} B", flush=True)
        print(stdout.strip(), flush=True)


def run(directory):
    source, archive, result = (directory / s for s in ("src.bin", "large.shit", "out.bin"))
    digest = hashlib.sha256()
    # Even the frequency of the most common symbol exceeds UINT32_MAX.
    block = b"A" * CHUNK
    tail = b"A" * 120 + b"BC\x00"
    with source.open("xb") as f:
        for _ in range(4096):
            f.write(block)
            digest.update(block)
        f.write(tail)
        digest.update(tail)
    print(f"Generated {source.stat().st_size} B, count(A)={SIZE-3}", flush=True)
    measure("pack", source, "-o", archive)
    data = archive.read_bytes()
    if (len(data) != 1024 or struct.unpack_from("<IQ", data, 4) != (2, SIZE)
            or data[32:64] != digest.digest() or data[992:] != hashlib.sha256(data[:992]).digest()):
        raise AssertionError("archive metadata or digest mismatch")
    measure("unpack", archive, "--ref", source, "-o", result)
    compared = 0
    with source.open("rb") as a, result.open("rb") as b:
        while True:
            x, y = a.read(CHUNK), b.read(CHUNK)
            if x != y:
                raise AssertionError(f"mismatch in chunk at offset {compared}")
            if not x:
                break
            compared += len(x)
    if compared != SIZE:
        raise AssertionError("wrong file length")
    print(f"PASS: compared {compared} bytes, SHA-256={digest.hexdigest()}")


if __name__ == "__main__":
    if shutil.disk_usage(ROOT).free < 2 * SIZE + (1 << 30):
        raise SystemExit("Allow at least 9.1 GiB free space for this optional test.")
    with tempfile.TemporaryDirectory(prefix="large-", dir=ROOT) as name:
        run(Path(name))
