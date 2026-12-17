"""End-to-end comparison. Run on Windows with the unmodified v1 executable."""
from pathlib import Path
import argparse
import hashlib
import statistics
import subprocess
import tempfile
import random
import time

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument("--v1", type=Path, default=root/"build/v1baseline/shit.exe")
parser.add_argument("--v2", type=Path, default=root/"shit.exe")
parser.add_argument("--mib", type=int, default=64)
parser.add_argument("--rounds", type=int, default=3)
args=parser.parse_args()
assert args.rounds>0 and args.mib>0
v1=args.v1.resolve()
v2=args.v2.resolve()
def sha(p):
    with p.open("rb") as data:
        return hashlib.file_digest(data,"sha256").hexdigest()
def measure(exe,*argv):
    t=time.perf_counter()
    subprocess.run([exe,*argv],stdout=subprocess.DEVNULL,check=True)
    return time.perf_counter()-t
def run(folder):
    rng=random.Random(20261216)
    src=folder/"source"; arc=folder/"archive.shit"; dst=folder/"restored"
    print("v1",sha(v1),"\nv2",sha(v2))
    print(f"{args.mib} MiB, {args.rounds} rounds per version, warm OS cache, seconds, alternating order")
    for pattern in ["uniform","periodic","repeated"]:
        token=b"SHIT archive, this is a Huffman compressor.\n"
        text=(token*((1<<20)//len(token)+1))[:1<<20]
        data=b"A"*(1<<20)
        with src.open('wb') as out:
            for _ in range(args.mib):
                if pattern=="uniform": data=rng.randbytes(1<<20)
                if pattern=="periodic": data=text
                out.write(data)
        expected=sha(src)
        samples={v1:[],v2:[]}
        for i in range(args.rounds):
            for exe in ([v1,v2] if i%2==0 else [v2,v1]):
                pack=measure(exe,"pack",src,"-o",arc)
                unpack=measure(exe,"unpack",arc,"--ref",src,"-o",dst)
                assert arc.stat().st_size==1024 and sha(dst)==expected
                samples[exe].append((pack,unpack))
                arc.unlink()
                dst.unlink()
        print(pattern)
        for label,exe in [("v1",v1),("v2",v2)]:
            print(" ",label," ".join(f"{p:.4f}/{u:.4f}" for p,u in samples[exe]),flush=True)
        for mode,key in [("pack",lambda x:x[0]),("unpack",lambda x:x[1]),("roundtrip",sum)]:
            a,b=[statistics.median(map(key,samples[exe])) for exe in [v1,v2]]
            print(" ",mode,f"median v1={a:.4f} v2={b:.4f} v1/v2={a/b:.2f}x",flush=True)
with tempfile.TemporaryDirectory(prefix="bench-",dir=root/"build") as folder:
    run(Path(folder))
