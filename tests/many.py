"""Many small files, one real packet. Exercises the production DLL in one call."""
from pathlib import Path
import argparse
import ctypes as ct
import time
import tempfile
import random
import struct

ROOT=Path(__file__).resolve().parents[1]
class Report(ct.Structure):
    _fields_=[("version",ct.c_uint32),("workers",ct.c_uint32),
              ("bytes",ct.c_uint64),("frames",ct.c_uint64),("hits",ct.c_uint64),
              ("predicted",ct.c_uint64),("digest",ct.c_ubyte*32),("files",ct.c_uint64),
              ("grouped",ct.c_uint32),("reserved",ct.c_uint32)]
run=ct.CDLL(str(ROOT/"shitcore.dll")).ShitRunMany
run.argtypes=(ct.c_uint,ct.POINTER(ct.c_wchar_p),ct.c_uint,ct.c_wchar_p,ct.c_wchar_p,
              ct.c_void_p,ct.c_void_p,ct.POINTER(Report),ct.c_wchar_p,ct.c_uint)
run.restype=ct.c_int

def invoke(action,source,output,archive=None):
    report=Report()
    err=ct.create_unicode_buffer(1024)
    paths=(ct.c_wchar_p*1)(str(source))
    begin=time.perf_counter()
    status=run(action,paths,1,str(archive) if archive else None,str(output),
               None,None,ct.byref(report),err,len(err))
    elapsed=time.perf_counter()-begin
    assert not status,(status,err.value)
    print(f'{"pack" if action==1 else "unpack"} {elapsed:.4f}s, {report.files} files, '
          f'{report.bytes} B, {report.frames} Huffman frames, {report.hits} reused models',flush=True)
    return report

def measure(work,count):
    src,arc,out=work/"原件",work/"合集.shit",work/"还原"
    rng=random.Random(615)
    src.mkdir()
    (src/"空目录").mkdir()
    length=0
    for i in range(count):
        if i%500==0:
            group=src/f"第{i//500:05d}组"
            group.mkdir()
        data=rng.randbytes(i%513)
        (group/f"{i}.bin").write_bytes(data)
        length+=len(data)
    report=invoke(1,src,arc)
    raw=arc.read_bytes()
    assert report.grouped==1 and report.files==count and report.bytes==length
    assert report.frames==(length+1048575)//1048576 and len(raw)==1024
    assert struct.unpack_from("<QBB6xQ",raw,8)==(length,1,1,count)
    assert set(work.iterdir())=={src,arc}
    print(f'archive = {len(raw)} B, one file, no sidecar',flush=True)
    restored=invoke(2,src,out,arc)
    assert restored.files==count and (out/"空目录").is_dir()
    assert sum(1 for name in out.rglob("*.bin"))==count
    for i in range(count):
        name=Path(f"第{i//500:05d}组")/f"{i}.bin"
        assert (src/name).read_bytes()==(out/name).read_bytes(),name
    print(f"PASS {count} files byte-for-byte, including empty files and a nested empty directory",flush=True)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--count",type=int,default=10000)
    options=parser.parse_args()
    assert options.count>=0
    with tempfile.TemporaryDirectory(dir=ROOT/"build",prefix="many-") as work:
        measure(Path(work),options.count)
