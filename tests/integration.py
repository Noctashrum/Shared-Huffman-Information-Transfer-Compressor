"""Black-box checks against the delivered exe. No external Python modules."""
import hashlib
import _winapi
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "shit.exe"
A, B, BAD = b"BANANA", b"XYZYZY", b"XYYZYZ"
ALL = bytes(range(256))
VECTORS = {
    b"": "73ebde37b9f9569ebebe188bb64b71126031fb3bf0ab776ae23a0f7a2232aa2e",
    b"AAA": "ac914440ca0ad6975f626f9fb3d33291006660b7271f1825b5a42356fe75db3e",
    A: "2d8923f6428e32dc4167a817e3ce8af3fba08dca9b31aefd3f97527d0686a0b4",
    B: "c3d7fceaa2c3b42464db007c73cd95f6ac29d8cbc93d87cadff4b5435c9e7a87",
    BAD: "e47f6c2ca2369f4cdc41b71c219c1e2683fd51e3783c687c83695abd3f9897c1",
    b"ABCD": "c8f3450b28253fa80ace21efcc31329f02735f97982daafba0004d31b844e603",
    ALL: "7bd510f76c922c05148b9720dee0c5223b7b7b66215829ad51f4ed646a3454ca",
}
FRAME = 1 << 20
if not __debug__:
    raise SystemExit("Run tests without -O")


def snapshot(folder):
    return {p.relative_to(folder): (os.readlink(p) if p.is_symlink() else
            None if p.is_dir() else p.read_bytes()) for p in folder.rglob("*")}


def cli(folder, *args, code=0):
    if code:
        before = snapshot(folder)
    proc = subprocess.run([EXE, *args], cwd=folder, encoding="utf8",
                          capture_output=True, timeout=30)
    assert proc.returncode == code, (args, proc.returncode, proc.stdout, proc.stderr)
    if code:
        assert not proc.stdout and proc.stderr, args
        assert before == snapshot(folder), f"failed command changed files: {args}"
        return proc.stderr
    assert not proc.stderr and proc.stdout, args
    assert not list(folder.glob(".shit-*.tmp"))
    return proc.stdout



def sha(data):
    return hashlib.sha256(data).digest()


def expected(data, lengths=None):
    """Independent model of every v2 byte. No vocabulary from a Huffman tree."""
    raw = bytearray(1024)
    struct.pack_into("<4sIQ", raw, 0, b"SHIT", 2, len(data))
    raw[17] = 1
    raw[32:64] = sha(data)
    if lengths is not None:
        assert sum(lengths) == len(data)
        raw[16] = 1
        struct.pack_into("<Q", raw, 24, len(lengths))
        raw[320:352] = sha(b"".join(struct.pack("<Q", n) for n in [len(lengths), *lengths]))
    elif len(data) > FRAME:
        ranks = {}
        raw[320:352] = sha(bytes(ranks.setdefault(b, len(ranks)) for b in data[:65536]))
    seen = set()
    prev = 0
    for b in data:
        if b not in seen:
            raw[64+len(seen)] = (b-prev-bool(seen)) % 256
            seen.add(b)
            if len(seen) == 256:
                break
        prev = b
    pairs = max(0, len(data)//FRAME - 1)
    stride = max(1, (pairs+5119)//5120)
    for at in range(0, pairs, stride):
        if all(data[j*FRAME:(j+1)*FRAME] == data[(j+1)*FRAME:(j+2)*FRAME]
               for j in range(at, min(at+stride, pairs))):
            band = at//stride
            raw[352+band//8] |= 128 >> (band%8)
    raw[992:] = sha(raw[:992])
    return raw


def roundtrips(folder):
    extra = [
        b"\x00" * 300003, ALL * 1025, b"\x00\r\n\x1a\xff\n\r",
        "哈夫曼🍌\r\n组合 e\u0301 / é".encode(), random.Random(2026).randbytes(1048621),
        b"xyz."*(3*FRAME//4)+b"\xff\x00"
    ]
    for data in [*VECTORS, *extra]:
        source, archive, restored = (folder/s for s in ["源 文件.bin", "封包.shit", "还原 文件.bin"])
        source.write_bytes(data)
        info = cli(folder, "pack", source, "-o", archive)
        assert "请保留原文件或等价参考文件" in info and "1024 B" in info
        blob = archive.read_bytes()
        assert len(blob) == 1024 and blob == expected(data)
        if data == A:
            cli(folder, "pack", source, "-o", "repeat.shit")
            assert (folder/"repeat.shit").read_bytes() == blob
            (folder/"repeat.shit").unlink()
        assert sha(data).hex() in cli(folder, "inspect", archive)
        cli(folder, "unpack", archive, "-o", restored, "--ref", source)
        assert restored.read_bytes() == source.read_bytes() == data
        for f in (source, archive, restored):
            f.unlink()
    print(f"PASS {len(VECTORS)+len(extra)} v2 packets vs independent byte model, Unicode paths and binary files")


def cross(folder):
    for ref in (A, B, BAD):
        (folder / ref.decode()).write_bytes(ref)
    for name, data in [("banana.shit", A), ("xyz.shit", B)]:
        cli(folder, "pack", data.decode(), "-o", name)
        old = ROOT / "examples" / name
        assert sha(old.read_bytes()).hex() == VECTORS[data]
        for archive, version in ((name, 2), (old, 1)):
            inspection = cli(folder, "inspect", archive)
            assert "软件: SHIT 1.0" in inspection
            assert f"文件格式版本: {version}" in inspection
            for ref in (A, B, BAD):
                out = folder / f"{name}-{version}-{ref.decode()}.bin"
                code = 4 if ref == BAD else 0
                cli(folder, "unpack", archive, "--ref", ref.decode(), "-o", out, code=code)
                if code:
                    assert not out.exists()
                else:
                    assert out.read_bytes() == data
                print(f"PASS CLI v{version} {name} ref={ref.decode()} exit={code} "
                      f"output={out.read_text('ascii') if out.exists() else '<absent>'}")
    assert all((folder / ref.decode()).read_bytes() == ref for ref in (A,B,BAD))
    with tempfile.TemporaryDirectory() as tmp:
        clean = Path(tmp)
        (clean / "moved.shit").write_bytes((folder / "banana.shit").read_bytes())
        (clean / "alt").write_bytes(B)
        assert len(list(clean.iterdir())) == 2
        cli(clean, "unpack", "moved.shit", "--ref", "alt", "-o", "result")
        assert (clean / "result").read_bytes() == A
    print("PASS isolated directory with only relocated archive and equivalent reference")


def multi(folder):
    src, ref, out = (folder/name for name in ["原件","等价","还原"])
    src.mkdir()
    ref.mkdir()
    for i, (data, alternate) in enumerate([(A[:2],B[:2]),(b"",b""),(A[2:],B[2:])]):
        (src/f"{i}.dat").write_bytes(data)
        (ref/f"{i}.dat").write_bytes(alternate)
    cli(folder,"pack",src,"-o","archive.shit")
    packet=(folder/"archive.shit").read_bytes()
    assert packet == expected(A,[2,0,4])
    cli(folder,"pack",src/"2.dat",src/"0.dat",src/"1.dat","-o","listed.shit")
    assert (folder/"listed.shit").read_bytes()==packet
    cli(folder,"unpack","archive.shit","--ref",ref/"1.dat",ref/"0.dat","--ref",ref/"2.dat","-o",out)
    assert snapshot(out)==snapshot(src)
    print("PASS joined cross-restore [XY,empty,ZYZY] -> [BA,empty,NANA], one 1024 B packet")
    # Same logical bytes and count but different boundaries, then the same
    # boundaries but incorrect repetition pattern. Neither should publish.
    (ref/"0.dat").write_bytes(B[:3])
    (ref/"2.dat").write_bytes(B[3:])
    assert "顺序或长度" in cli(folder,"unpack","archive.shit","--ref",ref,"-o","bad",code=4)
    (ref/"0.dat").write_bytes(BAD[:2])
    (ref/"2.dat").write_bytes(BAD[2:])
    cli(folder,"unpack","archive.shit","--ref",ref,"-o","bad",code=4)
    cli(folder,"unpack","archive.shit","--ref",ref/"0.dat","-o","bad",code=4)
    cli(folder,"unpack","archive.shit","--ref",src,"-o",out,code=5)
    cli(folder,"pack",src,src/"0.dat","-o","bad",code=2)
    assert not (folder/"bad").exists()
    print("PASS wrong boundary, missing member, changed pattern, overlap, and no-clobber rollback")
    # Same basenames must remain distinct when chosen from different locations.
    cli(folder,"pack",src/"2.dat",ref/"2.dat","-o","same.shit")
    cli(folder,"unpack","same.shit","--ref",ref/"2.dat",src/"2.dat","-o","same")
    assert {p.read_bytes() for p in (folder/"same").iterdir()} == {A[2:], BAD[2:]}
    empty=folder/"空"
    (empty/"层级"/"空子目录").mkdir(parents=True)
    cli(folder,"pack",empty,"-o","empty.shit")
    assert (folder/"empty.shit").read_bytes() == expected(b"",[])
    cli(folder,"unpack","empty.shit","--ref",empty,"-o","restored-empty")
    assert snapshot(empty)==snapshot(folder/"restored-empty")
    for i in range(34):
        (empty/f"{i}.empty").touch()
    cli(folder,"pack",empty,"-o","zeros.shit")
    cli(folder,"unpack","zeros.shit","--ref",empty,"-o","zeros")
    assert snapshot(empty)==snapshot(folder/"zeros")
    print("PASS duplicate basenames, nested empty directories, 34 empty files")
    rng=random.Random(66)
    tree=folder/"跨块"
    tree.mkdir()
    files=[]
    for i in range(46):
        name=tree/("资料" if i%2 else "照片")/f"{i:02}.dat"
        name.parent.mkdir(exist_ok=True)
        name.write_bytes(rng.randbytes((FRAME+3 if i in (16,25) else i*97)))
        files.append(name)
    paths=sorted(files,key=lambda p:str(p.relative_to(tree)))
    data=[p.read_bytes() for p in paths]
    cli(folder,"pack",tree,"-o",tree/"in-place.shit")
    assert (tree/"in-place.shit").read_bytes()==expected(b"".join(data),list(map(len,data)))
    cli(folder,"unpack",tree/"in-place.shit","--ref",tree,"-o","restored-tree")
    actual=snapshot(tree)
    del actual[Path("in-place.shit")]
    assert actual==snapshot(folder/"restored-tree")
    print("PASS mixed parallel and streaming I/O, frame-spanning files and archive inside reference folder")


def bad_archives(folder):
    base = (folder / "banana.shit").read_bytes()
    def patch(offset, value):
        changed=bytearray(base)
        changed[offset:offset+len(value)]=value
        changed[992:]=sha(changed[:992])
        return changed
    failures=[
        b"",base[:-1],base+b"\0",patch(0,b"BAD!"),patch(4,b"\x03"),patch(7,b"\x01"),
        patch(8,bytes(8)),patch(16,b"\x02"),patch(16,b"\x01"),patch(17,b"\x02"),patch(18,b"\x01"),
        patch(24,b"\x01"),patch(65,b"\xff"),patch(80,b"\x01"),patch(320,b"\x01"),
        patch(352,b"\x80"),patch(991,b"\x01"),base[:-1]+bytes([base[-1]^1])
    ]
    legacy = bytearray((ROOT/"examples"/"banana.shit").read_bytes())
    legacy[32:36]=int(("0"+"101000001"+"0"+"101000001"+"101000010").ljust(32,"0"),2).to_bytes(4,"big")
    failures.append(legacy)
    broken=folder/"invalid.shit"
    for blob in failures:
        broken.write_bytes(blob)
        cli(folder,"inspect",broken,code=3)
        cli(folder,"unpack",broken,"--ref","BANANA","-o","result",code=3)
    for n in ((1<<32)+6,10**14,(1<<64)-1):
        broken.write_bytes(patch(8,struct.pack("<Q",n)))
        assert str(n) in cli(folder,"inspect",broken)
        cli(folder,"unpack",broken,"--ref","BANANA","-o","result",code=4)
    broken.write_bytes(patch(32,bytes([base[32]^1])))
    cli(folder,"unpack",broken,"--ref","BANANA","-o","result",code=4)
    broken.unlink()
    print(f"PASS {len(failures)} malformed archives, legacy duplicate leaf, uint64 lengths, corrupt digest")


def errors(folder):
    def unpack(ref, dest, code):
        return cli(folder, "unpack", "banana.shit", "--ref", ref, "-o", dest, code=code)

    for args in [(), ("pack","BANANA"), ("inspect",), ("demo","extra"),
                 ("unpack","banana.shit","-o","result"), ("unpack","banana.shit","--ref","BANANA"),
                 ("unpack","banana.shit","-o","one","-o","two")]:
        cli(folder,*args,code=2)
    for data in [b"short", b"longer!", b"AAAAAA", b"AABBCC", b"AAAABB"]:
        (folder / "wrong").write_bytes(data)
        unpack("wrong","result",4)
    unpack("missing","result",5)
    unpack("BANANA","missing/result",5)
    cli(folder,"pack","BANANA","-o","missing/new.shit",code=5)
    (folder / "keep").write_bytes(b"untouched")
    os.link(folder / "BANANA",folder / "hardlink")
    original_dir = folder / "real"
    original_dir.mkdir()
    (original_dir / "source").write_bytes(A)
    _winapi.CreateJunction(str(original_dir), str(folder / "junction"))
    cli(folder,"pack","junction","-o","result",code=5)
    outputs = ["BANANA","banana.shit","hardlink","keep","junction/source"]
    cli(folder,"pack","real/source","-o","junction/source",code=5)
    unpack("real/source","junction/source",5)
    try:
        (folder / "symlink").symlink_to(folder / "BANANA")
        outputs.append("symlink")
    except OSError as e:
        if e.winerror != 1314:
            raise
        print("SKIP symlink creation requires Windows privilege 1314")
    for dest in outputs:
        unpack("BANANA",dest,5)
        cli(folder,"pack","BANANA","-o",dest,code=5)
    assert not (folder / "result").exists()
    print("PASS usage, I/O, wrong lengths/patterns, no changes on failure, protected:", *outputs)



if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="shit-cli-") as tmp:
        assert cli(Path(tmp), "--version").strip() == "SHIT 1.0"
        assert cli(Path(tmp), "--help").startswith("SHIT 1.0 ")
        work = Path(tmp)
        roundtrips(work)
        cross(work)
        bad_archives(work)
        errors(work)
    with tempfile.TemporaryDirectory(prefix="shit-collection-") as tmp:
        multi(Path(tmp))
    print("PASS CLI suite")
