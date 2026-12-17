#pragma once
#include "format.hpp"

namespace shit {
struct Stats {
    Count length = 0;
    std::array<Count, 256> freq{};
    std::vector<Byte> order;
    Digest digest{};
    void add(Bytes data);
};
Stats scan(Reader& source);

struct Node {
    int symbol = -1;
    int left = -1, right = -1;
    bool leaf() const { return symbol >= 0; }
};
struct Tree {
    std::vector<Node> nodes;
    int root = -1;
};
using Code = std::vector<Byte>; // up to 255 decisions
using Codes = std::array<Code, 256>;
Tree build(const Stats& stats);
Codes codesFor(const Tree& tree);
bool sameShape(const Tree& a, const Tree& b);

struct Bits { Bytes bytes; std::size_t valid; };
using BitSink = std::function<void(Bits)>;

// Pack short codes into a word once per model. Long paths still support
// the full 255-bit depth and never pass through a truncated integer.
class Encoding {
    struct Entry { Count word = 0; unsigned width = 0; };
    std::array<Entry,256> fast{};
    Codes longCodes;
    bool fixed8 = false;
public:
    explicit Encoding(const Codes& codes);
    explicit Encoding(const Tree& tree);
    void send(Bytes data, const BitSink& deliver, std::size_t chunk = 32768) const;
};

// Compact tree, not a prefix decoder. A lookup consumes EXACTLY one bit.
// [0,254] are internal states. [256,511] are leaves. 512 marks an invalid edge.
struct Branches {
    std::array<std::array<std::uint16_t,2>,255> edge{};
    bool fixed8 = false;
    explicit Branches(const Tree& tree);
};

class Decoder {
    const Branches& tree;
    unsigned current = 0;
    bool partial = false, done = false;
public:
    explicit Decoder(const Branches& target) : tree(target) {}
    Decoder(Branches&&) = delete;
    template<class Emit> void decodeBits(Bits block, Emit emit) {
        require(!done && !partial && block.valid > 0 &&
                (block.valid-1)/8+1 == block.bytes.size(),mismatch,"无效码流分块");
        partial = block.valid%8 != 0;
        if (partial) {
            const unsigned mask=(1u << (8-block.valid%8))-1;
            require(!(block.bytes.back() & mask), mismatch,"码流补位非零");
        }
        // Exactly 256 leaves at depth 8: interleave independent root walks
        // to avoid a single long dependency chain. Each byte still takes
        // eight actual edge traversals, and no byte-to-byte decode LUT exists.
        if (tree.fixed8 && !partial && current==0) {
            std::size_t i=0;
            for (;i+4<=block.bytes.size();i+=4) {
                unsigned a=0,b=0,c=0,d=0;
                Byte x=block.bytes[i], y=block.bytes[i+1], z=block.bytes[i+2], w=block.bytes[i+3];
                for (int k=7;k>=0;--k) {
                    a=tree.edge[a][(x>>k)&1];
                    b=tree.edge[b][(y>>k)&1];
                    c=tree.edge[c][(z>>k)&1];
                    d=tree.edge[d][(w>>k)&1];
                }
                emit(static_cast<Byte>(a-256));emit(static_cast<Byte>(b-256));
                emit(static_cast<Byte>(c-256));emit(static_cast<Byte>(d-256));
            }
            for (;i<block.bytes.size();++i) {
                unsigned state=0;
                for (int k=7;k>=0;--k) state=tree.edge[state][(block.bytes[i]>>k)&1];
                emit(static_cast<Byte>(state-256));
            }
            return;
        }
        for (std::size_t i=0; i<block.valid; ++i) {
            const unsigned bit=(block.bytes[i/8] >> (7-i%8)) & 1;
            current=tree.edge[current][bit];
            if (current >= 256) {
                require(current < 512,mismatch,"空树或单叶树收到非法位");
                emit(static_cast<Byte>(current-256));
                current=0;
            }
        }
    }
    void finish() {
        require(!done && current==0,mismatch,"码流在码字中途结束");
        done=true;
    }
};

// v1 is read-only. Decode the original global stream with its archive tree.
struct Header {
    Count length;
    unsigned leaves, treeBits;
    Tree tree;
    Digest digest;
};
Header parseLegacy(Bytes archive);
void encodeBits(Reader& source, const Codes& codes, const BitSink& send, std::size_t blockBytes=32768);
struct Reference {
    Codes codes;
    Digest firstDigest;
};
Reference prepare(Reader& source, const Header& target);
void restore(Reader& source, const Reference& ref, const Header& target,
             const Sink& write, const BitSink& observe = {}, std::size_t blockBytes = 32768);

namespace v2 {
struct Metrics {
    Count frames = 0, cacheHits = 0, predicted = 0;
    unsigned workers = 0;
};
struct Options {
    Progress progress;
    unsigned workers = 0; // 0 = bounded auto
    bool cache = true;
    bool prediction = true;
    std::size_t chunk = 32768;
    BitSink observe; // tests, ordered and restricted to one worker
};
Metrics unpack(Reader& reference, const Recipe& recipe, const Sink& sink, const Options& options = {});
Archive pack(Reader& source, Count length, const Options& options = {}, Metrics* metrics = nullptr,
             Collection collection = {});
}
} // namespace shit
