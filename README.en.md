[简体中文](README.md) · English

<img align="right" width="154" src="art/bundle.png" alt="The orange SHIT archive">

# SHIT 1.0

**One file or ten thousand. The archive is always 1 KB.**<br>
To extract it, please provide the originals.

[Download for Windows x64](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-Windows-x64.zip) · [All release files](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/tag/v1.0) · [Measurements](docs/PERFORMANCE.md)

**Shared Huffman Information Transfer** treats a whole selection as one logical byte stream. A Huffman encoder emits packed bits, and a decoder walks a tree one bit at a time. The `.shit` file written to disk is always **1,024 bytes**.

> [!IMPORTANT]
> **Keep the originals.** The archive requires an external reference. Keeping both costs exactly 1,024 more logical bytes than keeping the originals alone. Never rely on a `.shit` file as your only backup.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/dark.png">
  <img src="docs/images/light.png" alt="The Windows app with a drop area for files and folders and a panel for output settings" width="926">
</picture>

## Get started

Extract the portable ZIP on Windows x64 and launch `SHIT Studio.exe`. Keep `shitcore.dll` beside it. The desktop app requires .NET Framework 4.8 or later. The command-line program `shit.exe` runs on its own. The interface and CLI messages are in Simplified Chinese.

1. **Pack**　Press Ctrl+1. Drop files or folders into the window. Add as many batches as you like, choose an output location outside the inputs and click **开始压缩**. The whole selection produces one archive.
2. **Unpack**　Press Ctrl+2. Open the `.shit` file, supply the same set of originals and click **开始解压**. After packing, **解压此包** reuses your selection.
3. **Check the result**　A single file restores to a new file. A collection restores to a new folder. The desktop app adds a suffix on name collisions by default. The CLI refuses to overwrite a destination.

Use the moon or sun button to switch themes. See the [English quick start](docs/Quickstart.en.txt) for shortcuts and a CLI example.

## We compressed the source code too

[**Get the 1 KB source archive**](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-source.shit) · [Get the complimentary copy of all the source code](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-source.zip)

Place both files in the extracted portable app folder. Open PowerShell there and use fresh directory names for `reference` and `restored`.

```powershell
Expand-Archive .\SHIT-1.0-source.zip .\reference
.\shit.exe inspect .\SHIT-1.0-source.shit
.\shit.exe unpack .\SHIT-1.0-source.shit --ref .\reference -o .\restored
```

The public snapshot contains 71 files, including bilingual documentation. We removed screenshots that showed local paths, so the byte count differs from the film. Use the matched release assets above before editing or building. A working checkout can contain extra files such as Git metadata and build output.

[Post-credits bonus · the 1 KB film archive](https://github.com/Noctashrum/Shared-Huffman-Information-Transfer-Compressor/releases/download/v1.0/SHIT-1.0-Film.shit) requires the exact original MP4. A transcoded streaming copy has different bytes and cannot serve as the reference.

## Can a different reference work?

Yes. One consistent, one-to-one substitution of byte values must turn the **entire** reference stream into the target. Collections must also preserve the ordered sequence of file lengths. Names, directory structure and empty folders come from the reference.

Run these commands from a built checkout. The six-byte examples have no trailing newline. Use unused output names.

```powershell
.\shit.exe pack .\examples\banana.bin -o .\a.shit
.\shit.exe pack .\examples\xyz.bin -o .\b.shit
.\shit.exe unpack .\a.shit --ref .\examples\xyz.bin -o .\a.out
.\shit.exe unpack .\b.shit --ref .\examples\banana.bin -o .\b.out
Get-Content -Raw .\a.out
Get-Content -Raw .\b.out
```

| Original | Reference | Valid bits in memory | Observed result |
|---|---|---|---|
| `BANANA` | `XYZYZY` | `110100100` | `BANANA` |
| `XYZYZY` | `BANANA` | `110100100` | `XYZYZY` |
| `BANANA` | `XYYZYZ` | `110010010` | Exit 4, no output |

In the first two rows the encoder emits `D2 00` with nine valid bits. The third reference keeps the same frequencies as `XYZYZY` but changes the order. Verification rejects the candidate. [Bitstream tests](results/unit.txt) · [CLI results](results/integration.txt)

Run `mingw32-make cross` to repeat the film experiment on the entire public source set. The test changes every byte, compares both complete Huffman streams, runs the production CLI in both directions and checks every restored file byte for byte. Finally it flips one bit and checks that the invalid reference leaves no output.

## Where does the information go?

| Location | What happens there |
|---|---|
| Memory | Each 1 MiB frame goes through frequency counting, a two-queue tree builder and an encoder. The decoder consumes the bitstream one edge at a time and emits a byte at each leaf. |
| Archive | The packet contains length and count fields, file deltas, a boundary or prefix digest, repetition hints and integrity digests. It stores no tree, frequencies, leaf list, codebook, paths or encoded payload. |
| Reference | At extraction time the reference supplies byte order and file boundaries. Its bytes pass through the Huffman codec before the inverse delta restores the target. SHA-256 only verifies data. |

The pipeline supports up to 12 codec workers and 16 file I/O workers. Consecutive full frames can share a model after a byte-for-byte comparison. Every frame still passes through the encoder and decoder. Models are discarded when the job ends.

The **100 PB** claim in the film is a calculation. Real tests covered a collection of 10,000 files and a single 4,294,967,419-byte file. Deltas can reveal properties of the input. The archive is not encrypted. Product **1.0** writes format **2** and retains read-only support for format 1.

[Format and algorithm](docs/FORMAT-v2.en.md) · [Legacy compatibility](docs/FORMAT-v1.md) · [Measurements and limits](docs/PERFORMANCE.md)

## Build from source

Use PowerShell 7 on Windows x64. The tested toolchain is MinGW-w64 GCC 16.1 with C++20 and POSIX threads, `windres`, `mingw32-make` and Python 3.12. The desktop app also needs .NET SDK 10 and the .NET Framework 4.8 Targeting Pack. The Python tests use only the standard library.

```powershell
mingw32-make -j8 all
pwsh -NoProfile -File desktop/Build.ps1
mingw32-make test
mingw32-make desktop
mingw32-make cross
python -X utf8 scripts/release.py
```

`all` builds the CLI and DLL. `desktop` rebuilds the application and runs WPF tests. The release script creates the portable ZIP, source ZIP, matching 1 KB packet and checksums under `build/release`. It extracts the packaged CLI and verifies every restored file. Supply a new directory with `--out` if the release files already exist.

| Area | Start here |
|---|---|
| Tree construction, encoding and decoding | [tree.cpp](src/tree.cpp) · [bits.cpp](src/bits.cpp) · [core.hpp](src/core.hpp) |
| Parallel work, file deltas and collections | [pipeline.cpp](src/pipeline.cpp) · [format.cpp](src/format.cpp) · [collection.cpp](src/collection.cpp) |
| CLI, native API and desktop app | [main.cpp](src/main.cpp) · [api.h](src/api.h) · [desktop](desktop) |
| Source-wide cross-restoration | [source_cross.py](tests/source_cross.py) · [trace.cpp](tests/trace.cpp) |

Exit codes are `0` success, `2` invalid arguments, `3` invalid archive, `4` reference or data mismatch, `5` I/O or system error and `6` cancellation.

## License

[MIT](LICENSE) · Copyright © 2026 Noctashrum
