#include "core.hpp"

namespace shit {
void encodeBits(Reader& source, const Codes& table, const BitSink& send, std::size_t blockBytes) {
    require(blockBytes > 0 && blockBytes <= 65536, mismatch, "码流缓冲区大小错误");
    std::array<Byte, 65536> input;
    std::vector<Byte> block(blockBytes);
    std::size_t used = 0;
    Byte pending = 0;
    unsigned width = 0;
    while (auto n = source.read(input)) {
        for (Byte symbol : Bytes(input.data(), n)) {
            const Code& code = table[symbol];
            require(!code.empty(), mismatch, "参考文件第二遍读取时出现新符号");
            for (Byte bit : code) {
                pending = static_cast<Byte>((pending << 1) | bit);
                if (++width == 8) {
                    block[used++] = pending;
                    width = 0;
                    pending = 0;
                    if (used == block.size()) {
                        send({block, used*8});
                        used = 0;
                    }
                }
            }
        }
    }
    const std::size_t valid = used*8 + width;
    if (width) block[used++] = static_cast<Byte>(pending << (8-width));
    if (valid) send({Bytes(block.data(), used), valid});
}

namespace {
// This wrapper checks the second pass against the first, never against the target hash.
class SecondPass final : public Reader {
    Reader& source;
    Count remaining;
    Sha256 hash;
public:
    SecondPass(Reader& src, Count n) : source(src), remaining(n) {}
    std::size_t read(std::span<Byte> dst) override {
        auto n = source.read(dst);
        require(n <= remaining && (n || !remaining), mismatch, "参考文件读取期间长度变化");
        remaining -= n;
        hash.update(dst.first(n));
        return n;
    }
    void rewind() override { throw Error(io, "不能重复回绕第二遍输入"); }
    void verify(const Digest& firstDigest) {
        require(!remaining && hash.finish() == firstDigest, mismatch, "参考文件读取期间内容变化");
    }
};
} // namespace

Reference prepare(Reader& source, const Header& target) {
    const Stats s = scan(source);
    require(s.length == target.length, mismatch, "参考文件长度不匹配");
    const Tree refTree = build(s);
    require(sameShape(refTree, target.tree), mismatch, "参考文件树形不匹配");
    source.rewind();
    return {codesFor(refTree), s.digest};
}

void restore(Reader& source, const Reference& ref, const Header& target, const Sink& write,
             const BitSink& observe, std::size_t blockBytes) {
    SecondPass pass(source, target.length);
    const Branches targetEdges(target.tree);
    Decoder decoder(targetEdges);
    Sha256 outputHash;
    std::array<Byte, 65536> buffer;
    std::size_t used = 0;
    Count length = 0;
    auto flush = [&] {
        if (used == 0) return;
        const Bytes data(buffer.data(), used);
        write(data);
        outputHash.update(data);
        used = 0;
    };
    auto emit = [&](Byte c) {
        require(length < target.length, mismatch, "解码输出超过声明长度");
        ++length;
        buffer[used++] = c;
        if (used == buffer.size()) flush();
    };
    encodeBits(pass, ref.codes, [&](Bits bits) {
        if (observe) observe(bits);
        decoder.decodeBits(bits, emit);
    }, blockBytes);
    decoder.finish();
    pass.verify(ref.firstDigest);
    require(length == target.length, mismatch, "还原长度不匹配");
    flush();
    require(outputHash.finish() == target.digest, mismatch, "参考文件不匹配或压缩包已损坏");
}
} // namespace shit
