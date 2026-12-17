# 性能与复现 · Measurements

[返回首页](../README.md) · [English README](../README.en.md)

以下是 Windows x64 上的实测。时间会随 CPU、磁盘、文件系统缓存和负载变化。开发阶段的数据用于解释影片中的数字，公开版列为另一次独立运行。所有实验只使用合成数据或公开源码。

Timings below are observations on Windows x64. The development runs explain the figures in the film. The public build was measured separately. Workload, cache state, CPU and storage all affect results.

## 可复现测试 / Reproduce

在已经构建的源码目录中运行。Run from the source root after building the project.

```powershell
mingw32-make micro
mingw32-make many
mingw32-make large
mingw32-make cross
```

| 命令 / Target | 检查内容 / Coverage |
|---|---|
| `micro` | 256 种字节的建树、建码和内存编解码 / tree construction, code generation and in-memory codec |
| `many` | 固定种子生成 10,000 个小文件，调用正式 DLL / deterministic 10,000-file round trip through the DLL |
| `large` | 单字节频率超过 32 位上限，预留 9.1 GiB / one frequency exceeds 32 bits, allow 9.1 GiB of free space |
| `cross` | 全部源码的双向交叉实验、码流逐位对照和错误参考 / source-wide cross-restoration, bitstream comparison and a negative control |

## 建树 / Tree construction

对同一份包含 256 种字节的输入，每轮建树 5,000 次，取 5 轮中位数。最小堆来自测试中的独立实现。另有 [10,000 组频率的逐节点对比](../results/unit.txt)，检查了同权重顺序及左右方向。

The benchmark uses 5,000 builds per round and reports the median of five rounds. A separate unit test compares every node against the heap implementation on 10,000 distributions, including tie order and left/right placement.

| 测量 / Run | 最小堆 / Heap | 双队列 / Two queues | 建树加速 / Speedup |
|---|---:|---:|---:|
| [影片 / Film](../results/micro.txt) | 5.456 µs | 1.246 µs | 4.38× |
| 公开版复测 / Public build | 5.286 µs | 1.997 µs | 2.65× |

**4.38× 只指建树。** 文件读取、位流、解码、摘要和写入有独立的开销。重复帧缓存只省下建模工作，仍要重新编码和解码每一位。部分内存测试中，预测和比对带来的开销超过了节省的时间。

**4.38× measures tree construction only.** I/O, bit packing, decoding and verification still take time. Reuse only saves model construction. Some in-memory workloads spend more time on prediction and comparison than they save.

## 10,000 个文件 / 10,000 files

[测试程序](../tests/many.py) 生成 0 至 512 字节的文件，共 2,527,110 字节，另有一个空子目录。每次打包产生三个 Huffman 帧、一个 1,024 字节包。各行分别测一次，计时范围为 DLL 调用，不包括生成输入和事后逐文件比对。

The [fixture](../tests/many.py) contains files of 0–512 bytes totaling 2,527,110 bytes and an empty subdirectory. Each pack used three Huffman frames and produced one 1,024-byte archive. Each row is a single timed DLL call per direction, excluding setup and comparison.

| 运行 / Run | 压缩 / Pack | 解压 / Unpack |
|---|---:|---:|
| [开发期串行 I/O / Serial I/O](../results/many-serial.txt) | 45.4839 s | 2.2523 s |
| [开发期并发 I/O / Concurrent I/O](../results/many.txt) | 4.3716 s | 1.3379 s |
| [影片所用版本 / Film](../results/many-final.txt) | 7.5242 s | 2.3237 s |
| 公开版复测 / Public build | 3.2754 s | 1.5003 s |

## 大文件 / Large file

`4,294,967,419` 字节的测试中，单个字节值出现 `4,294,967,416` 次。[开发期记录](../results/large.txt) 中打包和解压分别为 6.717 秒、47.320 秒。公开版复测分别为 3.031 秒、29.317 秒。两次都分块比对了每个字节。100 TB 和 100 TiB 只做 64 位布局测试。影片中的 100 PB 是理论推算。

One byte occurs 4,294,967,416 times in the 4,294,967,419-byte input. The [development run](../results/large.txt) took 6.717 s to pack and 47.320 s to unpack. The public build took 3.031 s and 29.317 s. Both runs compared every byte. Tests at 100 TB and 100 TiB cover 64-bit layout arithmetic only. The 100 PB figure in the film is theoretical.

## 历史测试 / Earlier experiments

- 64 MiB 对照数据 / 64 MiB results 来自两个研发构建，各交替执行三轮，不能当作当前版本的速度承诺。`tests/benchmark.py` accepts two user-supplied executables via `--v1` and `--v2`. The historical prototype is not bundled.
- `mingw32-make profile-legacy` 在内存中分别测量旧格式兼容代码的扫描、建树、编码和还原。This profiles the legacy read path. It does not write a format 1 archive.
- [CLI](../results/integration.txt) · [WPF](../results/desktop-tests.txt) · [Core](../results/unit.txt). The symlink creation case is conditional on Windows permissions and was skipped for these runs. 硬链接、目录联接、拒绝覆盖和取消清理测试均已通过。

<details>
<summary>64 MiB · 历史记录 / Raw historical timings</summary>

```text
64 MiB, 3 rounds per version, warm OS cache, seconds, alternating order
uniform
  v1 0.0831/2.6765 0.0837/2.6796 0.0828/2.6745
  v2 0.1449/0.7937 0.0684/0.7827 0.0695/0.7543
  pack median v1=0.0831 v2=0.0695 v1/v2=1.20x
  unpack median v1=2.6765 v2=0.7827 v1/v2=3.42x
  roundtrip median v1=2.7596 v2=0.8512 v1/v2=3.24x
periodic
  v1 0.1588/1.3543 0.0888/1.3423 0.0830/2.4058
  v2 0.0749/0.3376 0.0736/0.3410 0.0759/0.3317
  pack median v1=0.0888 v2=0.0749 v1/v2=1.19x
  unpack median v1=1.3543 v2=0.3376 v1/v2=4.01x
  roundtrip median v1=1.5131 v2=0.4125 v1/v2=3.67x
repeated
  v1 0.0826/0.4826 0.0833/0.4815 0.0837/0.5151
  v2 0.0671/0.2913 0.0710/0.3013 0.0675/0.2886
  pack median v1=0.0833 v2=0.0675 v1/v2=1.23x
  unpack median v1=0.4826 v2=0.2913 v1/v2=1.66x
  roundtrip median v1=0.5651 v2=0.3584 v1/v2=1.58x
```

</details>
