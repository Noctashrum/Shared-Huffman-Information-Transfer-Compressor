#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace shit {
using Byte = std::uint8_t;
using Count = std::uint64_t;
using Bytes = std::span<const Byte>;
using Digest = std::array<Byte, 32>;
using Archive = std::array<Byte, 1024>;
using Sink = std::function<void(Bytes)>;

enum Status { ok = 0, usage = 2, malformed = 3, mismatch = 4, io = 5, cancelled = 6 };
struct Error : std::runtime_error {
    Status status;
    Error(Status code, const std::string& msg) : std::runtime_error(msg), status(code) {}
};
inline void require(bool valid, Status code, const char* message) {
    if (!valid) throw Error(code, message);
}
struct Reader {
    virtual std::size_t read(std::span<Byte> dst) = 0;
    virtual void rewind() = 0; // Only the legacy reader needs rewind.
    virtual ~Reader() = default;
};
class Sha256 {
    void *provider = nullptr, *hash = nullptr;
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    void update(Bytes data);
    Digest finish();
};
inline Digest sha256(Bytes bytes) {
    Sha256 h;
    h.update(bytes);
    return h.finish();
}

enum class Phase : unsigned {
    compress=1, scanLegacy=2, decompress=3, commit=4,
    enumerate=5, readingFiles=6, writingFiles=7, directories=8
};
using Progress = std::function<bool(Phase, Count, Count)>;
inline void progress(const Progress& cb, Phase phase, Count done, Count total) {
    if (cb && !cb(phase, done, total)) throw Error(cancelled, "操作已取消");
}

// The v2 writer intentionally knows nothing about Huffman symbols, nodes or codes.
namespace v2 {
constexpr std::size_t blockSize = 1u << 20;
constexpr std::size_t prefixSize = 1u << 16;
constexpr std::size_t hintBytes = 640;
constexpr Count hintBits = hintBytes * 8;

// The first full frame has no predecessor. Each bit covers one or more
// subsequent full frames. No size-dependent heap allocation or (n + k) overflow.
struct Layout {
    Count pairs, stride, used;
    explicit Layout(Count n) {
        pairs = n >= blockSize ? n / blockSize - 1 : 0;
        stride = pairs ? 1 + (pairs-1)/hintBits : 1;
        used = pairs ? 1 + (pairs-1)/stride : 0;
    }
    Count band(Count frame) const { return (frame-1) / stride; }
};

// One fixed commitment to all file boundaries, never a serialized file list.
struct Collection {
    bool grouped=false;
    Count files=1;
    Digest boundaries{};
};
struct Recipe {
    Count length = 0;
    Collection collection;
    Digest digest{}, prefix{};
    std::array<Byte,256> innovations{};
    std::array<Byte,hintBytes> hints{};
    bool repeat(Count frame) const {
        const Layout layout(length);
        if (!frame || frame > layout.pairs) return false;
        const Count bit = layout.band(frame);
        return (hints[bit/8] & (0x80u >> (bit%8))) != 0;
    }
};

class Ranker {
    std::array<std::uint16_t,256> rank{};
    std::array<Byte,256> value{};
    unsigned next = 0;
public:
    Ranker() { rank.fill(256); }
    // This transform is independent of the coding model. A byte bijection
    // leaves the whole sequence of first-occurrence ranks unchanged.
    void normalize(Bytes src, std::span<Byte> dst);
    void expand(std::span<Byte> bytes) const;
};

class InverseDelta {
    std::array<Byte,256> output{};
    std::array<bool,256> used{};
    std::array<bool,256> assigned{};
    unsigned next = 0;
    Byte previous = 0;
public:
    // No file handle, no model, no hash. Input is the decoder's output.
    void apply(std::span<Byte> decoded, const std::array<Byte,256>& delta, bool repeated=false);
    void finish(const std::array<Byte,256>& delta) const;
};

void readExact(Reader& source, std::span<Byte> buf);
void expectEof(Reader& source);
Digest pattern(Bytes data);
class Writer {
    Recipe recipe;
    std::array<bool,256> seen{};
    unsigned next = 0;
    Byte previous = 0;
    Count consumed = 0;
    Sha256 hash;
public:
    explicit Writer(Count length, Collection c={}) { recipe.length=length; recipe.collection=c; }
    void accept(Bytes decoded, Bytes original, bool sameAsPrevious);
    Archive finish();
};
Recipe parse(Bytes archive);
} // namespace v2
} // namespace shit
