简体中文 · [English](README.en.md)

<img align="right" width="154" src="art/bundle.png" alt="赤石压缩的橙色压缩包">

# SHIT 1.0 · 赤石压缩

**不管选多少个文件，压缩包都只有 1 KB。**<br>
解压时，请提供原文件。

[下载 Windows x64 便携版](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-Windows-x64.zip) · [全部发布文件](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/tag/v1.0) · [查看验证记录](docs/PERFORMANCE.md)

SHIT 是 **Shared Huffman Information Transfer** 的缩写。它把一次任务中的所有文件合成一个逻辑字节流，用真实的 Huffman 编码器、二进制码流和解码器处理数据。最后落盘的 `.shit` 文件固定为 **1,024 字节**。

> [!IMPORTANT]
> **请保留全部原件。** 单靠 `.shit` 无法还原文件。原件加压缩包的总逻辑大小比原件多 1,024 字节。请勿把它当作唯一备份。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/dark.png">
  <img src="docs/images/light.png" alt="赤石压缩桌面版，左侧添加文件或文件夹，右侧设置输出位置" width="926">
</picture>

## 从哪里开始

在 Windows x64 上解开便携版，双击 `SHIT Studio.exe`。桌面版需要 .NET Framework 4.8 或更高版本，请将 `shitcore.dll` 留在同一目录。命令行程序 `shit.exe` 可独立运行。

1. **压缩**　拖入文件或文件夹，可以分多次添加。选择原件目录以外的保存位置，点击「开始压缩」。整批只生成一个包。
2. **解压**　打开 `.shit`，提供相同范围的原件，点击「开始解压」。也可以在压缩完成后选择「解压此包」。
3. **查收**　单文件还原为新文件，集合还原到新目录。桌面版遇到重名默认添加数字后缀。命令行会拒绝覆盖。

月亮和太阳按钮切换深浅主题。更多操作见[桌面使用说明](docs/使用说明.txt)。

## 我们把源码也压了

[**下载 1 KB 源码包**](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-source.shit)　[领取随包附赠的全部源码](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-source.zip)

把这两个文件放在解开的便携版目录内，在该目录打开 PowerShell。请使用尚不存在的 `reference` 和 `restored` 目录。

```powershell
Expand-Archive .\SHIT-1.0-source.zip .\reference
.\shit.exe inspect .\SHIT-1.0-source.shit
.\shit.exe unpack .\SHIT-1.0-source.shit --ref .\reference -o .\restored
```

公开版的 71 个文件补充了双语文档并清理了截图，字节数与影片拍摄时不同。请在构建或编辑之前，直接使用上面两个配套的发布附件。包含 .git 目录或构建产物的工作区会多出文件。

[片尾彩蛋 · 正片的 1 KB 包](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-Film.shit) 需要投稿前的原始 MP4。平台转码后字节已变，无法用作参考。

## 换一份原件，也能解压吗

可以，条件很严格。整条参考流必须能够通过**同一套一一对应的字节替换**变回目标。集合还必须保持排序后的文件长度序列。文件名、目录结构和空目录从参考中获得。

以下命令从已编译的源码根目录运行。样本没有换行。输出名称须未被占用。

```powershell
.\shit.exe pack .\examples\banana.bin -o .\a.shit
.\shit.exe pack .\examples\xyz.bin -o .\b.shit
.\shit.exe unpack .\a.shit --ref .\examples\xyz.bin -o .\a.out
.\shit.exe unpack .\b.shit --ref .\examples\banana.bin -o .\b.out
Get-Content -Raw .\a.out
Get-Content -Raw .\b.out
```

| 打包内容 | 解压参考 | 内存中的有效位 | 实测输出 |
|---|---|---|---|
| `BANANA` | `XYZYZY` | `110100100` | `BANANA` |
| `XYZYZY` | `BANANA` | `110100100` | `XYZYZY` |
| `BANANA` | `XYYZYZ` | `110010010` | 退出码 4，没有输出文件 |

前两行的位流都装入 `D2 00`，其中 9 位有效。第三行的参考与第二个样本频率相同，排列不同。错误候选在校验阶段被拒绝。[位流记录](results/unit.txt) · [命令行记录](results/integration.txt)

运行 `mingw32-make cross` 可对整套公开源码重做片中的实验。它改变每一个字节，比较两次实际编码产生的完整位流，再用正式命令行程序双向还原并逐文件比对。最后翻转一位，确认错误参考没有留下结果。

## 这 1 KB 里有什么

| 位置 | 内容 |
|---|---|
| 内存 | 每 1 MiB 一帧。统计频率，用双有序队列建树，生成码字并写出位流。解码器逐位走树，到达叶子才输出字节。 |
| 压缩包 | 长度、集合计数、文件差分、边界或前缀摘要、相邻块重复提示和完整性摘要。没有树、频率表、叶子表、码表、路径清单或编码正文。 |
| 外部参考 | 解压时重新提供字节序列和文件边界。参考经过 Huffman 编解码，再由差分还原目标字节。SHA-256 只做校验。 |

最多 12 路编解码和 16 路文件读写。相邻完整帧逐字节比较一致时，可以共用本次任务内的模型。每一帧仍然要编码和解码。程序不在任务之间保留建树缓存。

影片中的 **100 PB** 是理论推算。实际验证包含 10,000 个文件打成一个包，以及 4,294,967,419 字节的单文件往返。文件差分可能透露输入特征，压缩包不提供加密。软件版本为 **1.0**，新写入的文件格式为 **2**，旧格式 1 只读。

[格式与算法](docs/FORMAT-v2.md) · [旧格式兼容](docs/FORMAT-v1.md) · [性能与测试边界](docs/PERFORMANCE.md)

## 从源码构建

在 Windows x64 的 PowerShell 7 中运行。构建使用 MinGW-w64 GCC 16.1（C++20、POSIX 线程）、`windres`、`mingw32-make` 和 Python 3.12。桌面版还需要 .NET SDK 10 和 .NET Framework 4.8 Targeting Pack。Python 测试仅用标准库。

```powershell
mingw32-make -j8 all
pwsh -NoProfile -File desktop/Build.ps1
mingw32-make test
mingw32-make desktop
mingw32-make cross
python -X utf8 scripts/release.py
```

`all` 生成 CLI 和 DLL。`desktop` 会重新构建桌面版并运行 WPF 测试。最后一条命令在 `build/release` 生成便携版、源码 ZIP、配套的 1 KB 包和校验清单，随后用包内程序逐文件验证。已有同名文件时可用 `--out` 指定新目录。

| 想看什么 | 从这里读 |
|---|---|
| 建树、编码、解码 | [tree.cpp](src/tree.cpp) · [bits.cpp](src/bits.cpp) · [core.hpp](src/core.hpp) |
| 并行、差分、文件集合 | [pipeline.cpp](src/pipeline.cpp) · [format.cpp](src/format.cpp) · [collection.cpp](src/collection.cpp) |
| 命令行、原生接口、桌面程序 | [main.cpp](src/main.cpp) · [api.h](src/api.h) · [desktop](desktop) |
| 全源码交叉实验 | [source_cross.py](tests/source_cross.py) · [trace.cpp](tests/trace.cpp) |

退出码为 `0` 成功、`2` 参数错误、`3` 包格式无效、`4` 参考或数据不匹配、`5` 文件或系统错误、`6` 任务取消。

## 许可证

[MIT](LICENSE) · Copyright © 2026 Noctashrum
