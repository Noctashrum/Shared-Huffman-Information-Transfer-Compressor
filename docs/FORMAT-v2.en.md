# SHIT 1.0 archive format 2

[简体中文](FORMAT-v2.md) · [English README](../README.en.md) · [Legacy format 1](FORMAT-v1.md)

SHIT 1.0 writes format 2. The decoder also reads two older layouts. Product and file format numbers are independent.

## Reference contract

A job presents one logical byte stream `X`. A single input file contributes its bytes directly. A directory or multi-item selection is a collection. Its files contribute their contents consecutively, without delimiters. The implementation streams them through memory and never creates a giant concatenated file.

1. Normalize the top-level Windows paths, remove case-insensitive duplicates and reject overlapping selections. Exclude the active archive when restoring. Reject reparse points in the input tree, including symlinks and junctions.
2. A sole directory contributes its contents. Multiple top-level items keep their names. Full path order determines which duplicate names receive suffixes such as ` (2)`.
3. Sort ordinary files by their final relative paths in UTF-16 code-unit order with Windows separators. For lengths `L1 … Lm`, the boundary digest is `SHA256(LE64(m) || LE64(L1) || … || LE64(Lm))`. Empty files contribute zero lengths. Empty directories come from the reference and never count as files.
4. Up to 16 I/O workers read or write batches of up to 256 whole small files in non-overlapping frame slices. A file that straddles frames continues in order. File boundaries do not reset the codec or file delta.
5. Restore checks the total length, file count and boundary digest. It writes a new file or stages a collection in an exclusive sibling directory. A final no-replace rename publishes the result after verification. Cancellation or failure triggers cleanup of the staged output.

File names and empty directories are **not authenticated**. A renamed reference may change the sort order. The input tree is not snapshotted, so keep it stable until the job ends. The application restores regular file bytes and the supplied directory structure. It does not preserve timestamps, permissions, hard links or alternate data streams.

## Fixed layout

Exactly 1,024 bytes. Integer fields are little-endian. Byte ranges include both endpoints. The serializer in [format.cpp](../src/format.cpp) has no input for a Huffman tree, frequency table, leaf order, codebook or encoded payload.

| Offset | Bytes | Contents |
|---|---:|---|
| 0–3 | 4 | ASCII `SHIT` |
| 4–7 | 4 | Version `2` |
| 8–15 | 8 | Logical length `N` |
| 16 | 1 | `0` single file, `1` collection |
| 17 | 1 | File delta predictor. The writer sets `1`. The reader also accepts the earlier `0`. |
| 18–23 | 6 | Reserved, zero |
| 24–31 | 8 | Collection file count or zero for a single file |
| 32–63 | 32 | SHA-256 of the original logical bytes |
| 64–319 | 256 | File delta events with zero padding |
| 320–351 | 32 | Collection boundary digest, or a single-file prefix digest when `N > 1 MiB`. Otherwise zero. |
| 352–991 | 640 | Adjacent full-frame repetition hints, MSB first |
| 992–1023 | 32 | SHA-256 of bytes 0–991 |

The packet digest detects damage. It provides no encryption, signature or proof of origin. `inspect` validates the packet structure without reading a reference. A valid packet alone cannot establish that a particular reference will work.

## File delta

For byte `x[i]`, predict `p(0) = 0` and `p(i) = (x[i−1] + 1) mod 256` for `i > 0`. On the first occurrence of each distinct byte value in the **whole stream**, emit `(x[i] − p(i)) mod 256`. There are at most 256 events. Zero is a valid event. The field does not encode an event count or a terminator. Predictor 0 used the previous byte without the increment and is read-only.

Only after the reference has passed through the Huffman decoder and any inverse frame transform does the inverse delta see its bytes. Each new decoded reference value consumes one event and establishes a mapping to a target value. On subsequent occurrences the mapping is reused. A collision between two distinct reference values is an error. Any unused nonzero event, length mismatch or incorrect target digest also fails the job.

The cross-reference rule follows by induction. Under a consistent byte bijection, first occurrences happen at identical positions. After the first `i` bytes have been restored correctly, the next prediction agrees with the packer. The next target value either follows from a new event or is already mapped. The same bijection must hold across files and frames. A matching histogram alone does not suffice.

The delta depends on the original byte sequence independently of Huffman. `AAAA`, `ABAB` and `ABCD` have identical delta fields and trees with one, two and four leaves respectively. The delta can reveal information about simple inputs. Do not rely on it for confidentiality.

## In-memory codec

- [pipeline.cpp](../src/pipeline.cpp) schedules 1 MiB frames through a bounded ring of up to 12 codec workers. Results drain in input order. For strongly periodic input the encoder can replace byte values with first-occurrence ranks within the frame and apply a lagged XOR. Four 256-byte samples choose a distance from 1 to 64 only above 75% exact matches. The inverse runs after decoding. The archive stores neither the rank table nor the distance.
- [tree.cpp](../src/tree.cpp) assigns serial numbers by first appearance. A narrow weight range uses counting sort, otherwise a comparison sort orders the leaves. Two ordered queues supply leaves and merged nodes. Ties favor newer serial numbers. The first of each pair goes to the right. Parent weights never decrease, allowing a linear merge after sorting.
- [bits.cpp](../src/bits.cpp) emits actual MSB-first packed bits in 32 KiB chunks by default. Short codes use a machine word. Paths over 56 bits retain their full decisions up to depth 255. Only the last chunk of a frame may end in low zero padding. [Decoder](../src/core.hpp) advances one edge per bit and resets at a leaf. Four independent walks can be interleaved for a complete depth-eight tree. Empty input has no tree. A single leaf accepts one zero bit per occurrence.
- Large single-file references are checked early using the SHA-256 of the first 65,536 bytes after first-occurrence rank normalization. Collection mode uses the same space for the boundary digest.
- For `P = max(floor(N / 1048576) − 1, 0)` adjacent full-frame pairs, use `S = max(1, ceil(P / 5120))`. Pair `i`, numbered from one, maps to bit `floor((i−1) / S)`. A bit is set only when every covered pair matches. The reader still compares the actual adjacent bytes before sharing a model. Shared models live for the job. Each frame is still encoded and decoded.

Content processing is linear in byte count. Collection enumeration and sorting additionally depend on the number and lengths of paths. Frame buffers are bounded, while the list of paths grows with the input set.

## Interfaces and tests

[ShitRunMany](../src/api.h) accepts actions 1–4 for pack, unpack, inspect and measure. Its callback runs on the calling thread. Returning zero requests cancellation through the final pre-commit callback. Phases 1–8 represent packing, legacy scan, unpacking, commit, enumeration, file reads, file writes and directory creation.

[The independent packet model](../tests/integration.py) checks all 1,024 bytes. [The unit tests](../tests/v2_checks.hpp) inspect the actual bits and observe rejected candidates before verification. [The source experiment](../tests/source_cross.py) exercises both directions on the entire public source set with a permutation that changes every byte.
