# SHIT 格式 1 · Legacy format 1

[当前格式 / Current format](FORMAT-v2.en.md) · [中文格式说明](FORMAT-v2.md)

SHIT 1.0 只读这种早期单文件格式。`examples/banana.shit` 和 `examples/xyz.shit` 是兼容性测试样本。所有新的 `pack` 操作都写格式 2。

SHIT 1.0 reads this early single-file format for compatibility. The two `.shit` fixtures in `examples` use format 1. New archives always use format 2.

## 布局 / Layout

总长 1,024 字节，整数小端，树区按高位先读。偏移包含首尾。
The archive occupies 1,024 bytes. Integers are little-endian. Bit order is MSB first and ranges are inclusive.

| 偏移 / Offset | 字节 / Bytes | 字段 / Field |
|---|---:|---|
| 0–3 | 4 | `SHIT` |
| 4–7 | 4 | 版本 / Version `1` |
| 8–15 | 8 | 原始长度 / Original byte length |
| 16–17 | 2 | 叶子数 / Number of leaves `k` |
| 18–19 | 2 | 树的有效位数 / Valid tree bits |
| 20–31 | 12 | 全零 / Zero |
| 32–351 | 320 | 前序树 / Preorder tree |
| 352–383 | 32 | 目标内容摘要 / SHA-256 of target data |
| 384–1023 | 640 | 全零 / Zero |

树按根、左、右的次序序列化。内部节点记为 `0`，叶子记为 `1` 后跟 8 位字节值。有 `k` 个叶子的非空树需要 `10k − 1` 位，所有剩余位为零。空输入没有树。单叶树每个字节编码为一位 `0`。

The tree uses `0` for an internal node and `1` followed by eight bits for a leaf. Visit the root, left subtree and right subtree in order. Nonempty trees use `10k − 1` bits, padded with zeros. Empty input has no tree. A single-symbol input uses one zero bit per occurrence.

## 交叉解压 / Cross-restoration

第一次遍历参考文件，按频率和首次出现次序建树并验证树形。第二次遍历时，参考树编码器将位流送到包内目标树的解码器。两次读取必须一致，输出长度和 SHA-256 须与目标匹配。

The first reference pass builds a tree and checks its shape. On the second pass, the encoder follows the reference tree. Its bits drive the decoder for the stored target tree. The two passes must agree. A new output is committed only after the length and digest match.

| 参考 / Reference | 有效码流 / Valid bits | 打包字节 / Packed bytes | `banana.shit` | `xyz.shit` |
|---|---|---|---|---|
| `BANANA` | `110100100` | `D2 00` | `BANANA` | `XYZYZY` |
| `XYZYZY` | `110100100` | `D2 00` | `BANANA` | `XYZYZY` |
| `XYYZYZ` | `110010010` | `C9 00` | 退出 / exit 4 | 退出 / exit 4 |

The last row preserves frequencies but changes symbol order. Verification rejects both results. 格式 2 用文件差分恢复目标字节，包内没有以上树区。

[读取 / Parser](../src/archive.cpp) · [解压 / Decoder](../src/codec.cpp) · [测试 / Tests](../tests/integration.py)
