#include "files.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <queue>
#include <iomanip>

using namespace shit;
using Data = std::vector<Byte>;
namespace fs = std::filesystem;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string("line ") + std::to_string(__LINE__) + ": " #expr); } while (false)

template<class F>
void fails(Status expected, F f) {
    try {
        f();
    } catch (const Error& e) {
        CHECK(e.status == expected);
        return;
    }
    throw std::runtime_error("expected an error");
}

Data bytes(const std::string& s) { return {s.begin(), s.end()}; }
class Memory : public Reader {
    Bytes data;
    std::size_t pos = 0;
public:
    explicit Memory(Bytes b) : data(b) {}
    std::size_t read(std::span<Byte> dst) override {
        const auto n = std::min(dst.size(), data.size()-pos);
        std::copy_n(data.begin()+pos, n, dst.begin());
        pos += n;
        return n;
    }
    void rewind() override { pos = 0; }
};

Header header(Bytes data) {
    Memory file(data);
    auto s=scan(file);
    auto k=static_cast<unsigned>(s.order.size());
    return {s.length,k,k?10*k-1:0,build(s),s.digest};
}

struct Stream {
    Data data;
    std::size_t bits = 0;
    bool operator==(const Stream&) const = default;
};
Stream encode(Bytes data, std::size_t block) {
    Memory file(data);
    const Codes codes = codesFor(build(scan(file)));
    file.rewind();
    Stream s;
    encodeBits(file, codes, [&](Bits b) {
        CHECK(s.bits % 8 == 0);
        CHECK(b.bytes.size() <= block);
        s.bits += b.valid;
        s.data.insert(s.data.end(), b.bytes.begin(), b.bytes.end());
    }, block);
    return s;
}

// No reference handle, digest, encoded table or source is passed to this helper.
Data decode(const Tree& tree, const Stream& stream, std::size_t block) {
    Data out;
    const Branches paths(tree);
    Decoder decoder(paths);
    for (std::size_t p = 0; p < stream.data.size(); p += block) {
        auto n = std::min(block, stream.data.size()-p);
        decoder.decodeBits({Bytes(stream.data).subspan(p,n), std::min(n*8,stream.bits-p*8)},
                           [&](Byte c) { out.push_back(c); });
    }
    decoder.finish();
    return out;
}

void vectors() {
    struct Vector { std::string text; Data prefix; Stream stream; };
    for (const auto& v : std::vector<Vector>{
        {"", {}, {{},0}},
        {"AAA", {0xa0,0x80}, {{0},3}},
        {"BANANA", {0x50,0x54,0xea,0x10}, {{0xd2,0x00},9}},
        {"XYZYZY", {0x56,0x55,0xaa,0xc0}, {{0xd2,0x00},9}},
        {"XYYZYZ", {0x56,0x55,0xaa,0xc0}, {{0xc9,0x00},9}},
        {"ABCD", {0x28,0x74,0x45,0x06,0x84}, {{0xb1},8}}
    }) {
        auto data = bytes(v.text);
        Memory input(data);
        const auto a = header(data);
        CHECK(v.prefix.size()==(a.treeBits+7)/8);
        for (std::size_t block : {1, 32768}) {
            CHECK(encode(data, block) == v.stream);
            CHECK(decode(a.tree, v.stream, block) == data);
        }
    }
    std::cout << "PASS standalone encoder and decoder: all 6 stream vectors, 1 and 32768 B blocks\n";
}

void matrix() {
    const Data a = bytes("BANANA"), b = bytes("XYZYZY"), c = bytes("XYYZYZ");
    for (const auto& target : {a,b}) {
        auto h = header(target);
        for (const auto& ref : {a,b,c}) {
            Memory file(ref);
            auto r = prepare(file,h);
            Data candidate;
            auto run = [&] {
                restore(file,r,h,[&](Bytes out) {
                    candidate.insert(candidate.end(),out.begin(),out.end());
                }, {}, 1);
            };
            if (ref == c) {
                fails(mismatch,run);
                CHECK(candidate == (target == a ? bytes("BAANAN") : c));
            } else {
                run();
                CHECK(candidate == target);
            }
        }
    }
    std::cout << "PASS 6 cross-decode candidates including both rejected permutations\n";
}

void properties() {
    std::mt19937 rng(0x53484954);
    Data map(256);
    for (unsigned test = 0; test < 150; ++test) {
        std::iota(map.begin(),map.end(),0);
        std::shuffle(map.begin(),map.end(),rng);
        const unsigned alphabet = 1 + rng()%256;
        Data a(test == 0 ? 350003 : rng()%18000), b;
        for (auto& c : a) {
            c = static_cast<Byte>(rng()%alphabet);
            b.push_back(map[c]);
        }
        const auto stream = encode(a,32768);
        CHECK(encode(b,1+rng()%136) == stream);
        const auto h = header(a);
        CHECK(decode(h.tree,stream,1+rng()%32) == a);
        Memory file(b);
        const auto ref = prepare(file,h);
        Data output;
        restore(file,ref,h,[&](Bytes part) {
            output.insert(output.end(),part.begin(),part.end());
        },{},1+rng()%1024);
        CHECK(output == a);
    }
    std::cout << "PASS 150 seeded bijections: identical packed streams and cross restoration\n";
}

void boundaries() {
    const Tree t = header(bytes("BANANA")).tree;
    const Tree one = header(bytes("A")).tree;
    const Branches branches(t);
    fails(mismatch,[&] { decode(one,{{0x80},1},1); });
    fails(mismatch,[&] { decode(t,{{0x80},1},1); }); // incomplete path
    fails(mismatch,[&] { decode(t,{{1},1},1); }); // nonzero padding
    fails(mismatch,[&] { Decoder(branches).decodeBits({Data{0},9},[](Byte){}); });
    fails(mismatch,[&] { decode(Tree{},{{0},1},1); });
    fails(mismatch,[&] {
        Decoder d(branches);
        Data zero(1);
        d.decodeBits({zero,1},[](Byte){});
        d.decodeBits({zero,8},[](Byte){});
    });
    // The first B straddles the 32 KiB boundary: 262143 zero bits, then 11.
    Data split(32768*8-1,'A');
    split.push_back('B');
    split.push_back('N');
    split.push_back('N');
    auto stream = encode(split,32768);
    CHECK(stream.bits == 32768*8+5);
    CHECK(decode(header(split).tree,stream,32768) == split);

    // Longest representable full tree: 255 internal nodes on its left spine.
    Data all(256);
    std::iota(all.begin(),all.end(),0);
    Memory m(all);
    Archive a{'S','H','I','T',1};
    a[9]=1;a[17]=1;a[18]=255;a[19]=9;
    std::fill(a.begin()+32,a.begin()+352,0);
    unsigned p = 255;
    for (unsigned i = 0; i < 256; ++i) {
        for (int k = 8; k >= 0; --k, ++p)
            if (((256+i) >> k) & 1) a[32+p/8] |= Byte(0x80 >> (p%8));
    }
    const auto deep = parseLegacy(a);
    CHECK(deep.treeBits == 2559);
    const auto codes = codesFor(deep.tree);
    CHECK(codes[0].size() == 255);
    Data input{0,1,255,0}, output;
    Memory reader(input);
    const Branches longTree(deep.tree);
    Decoder d(longTree);
    Encoding(deep.tree).send(input,[&](Bits b) {
        d.decodeBits(b,[&](Byte c){output.push_back(c);});
    },1);
    d.finish();
    CHECK(input == output);
    std::cout << "PASS invalid bits, split code at 32 KiB, 255-bit codes across 1-byte blocks\n";
}

void counts() {
    Stats s;
    s.length = s.freq[0] = (Count(1)<<32)-1;
    s.order.push_back(0);
    s.add(Data{0,0,1,2});
    CHECK(s.freq[0] == (Count(1)<<32)+1 && s.length == (Count(1)<<32)+3);
    CHECK(codesFor(build(s))[0] == Code{0});
    Stats full;
    full.length = full.freq[0] = UINT64_MAX;
    full.order.push_back(0);
    fails(io,[&] { full.add(Data{0}); });
    full.order.push_back(1);
    full.freq[1] = 1;
    fails(io,[&] { build(full); });
    std::cout << "PASS counts beyond 32 bits and uint64 overflow checks\n";
}

void changed() {
    auto original = bytes("BANANA");
    auto h = header(original);
    Memory first(original);
    const auto ref = prepare(first,h);
    for (auto s : {"BANAN","BANANAA","BANANX","BAANAN"}) {
        auto next = bytes(s);
        Memory second(next);
        fails(mismatch,[&]{restore(second,ref,h,[](Bytes){});});
    }
    struct Broken : Reader {
        std::size_t read(std::span<Byte>) override { throw Error(io,"injected read failure"); }
        void rewind() override {}
    } bad;
    fails(io,[&]{restore(bad,ref,h,[](Bytes){});});
    auto wrong = ref;
    wrong.codes['A'] = Code{0,0};
    Memory second(original);
    fails(mismatch,[&]{restore(second,wrong,h,[](Bytes){});});
    std::cout << "PASS second-pass growth, shrinkage, new symbol, reorder, read failure and excess output\n";
}

void publication() {
    auto dir = fs::temp_directory_path() /
        ("shit-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    auto dest = dir / "out";
    Data data(200000,'a');
    auto h = header(data);
    Memory file(data);
    const auto ref = prepare(file,h);
    int writes = 0;
    fails(io,[&] {
        publish(dest,[&](const Sink& sink) {
            restore(file,ref,h,[&](Bytes part) {
                if (++writes == 2) throw Error(io,"injected write failure");
                sink(part);
            });
        });
    });
    CHECK(writes == 2 && fs::is_empty(dir));
    // Simulate another process winning the race between preflight and publication.
    fails(io,[&] {
        publish(dest,[&](const Sink& sink) {
            sink(bytes("new"));
            std::ofstream(dest,std::ios::binary) << "existing";
        });
    });
    std::string content;
    std::ifstream(dest,std::ios::binary) >> content;
    CHECK(content == "existing");
    CHECK(fs::remove(dest) && fs::is_empty(dir) && fs::remove(dir));
    std::cout << "PASS mid-write error cleanup and no-clobber publication race\n";
}

#include "v2_checks.hpp"

int main() {
    try {
        vectors();
        matrix();
        properties();
        boundaries();
        counts();
        changed();
        publication();
        verifyV2();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
