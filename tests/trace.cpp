// Test-only observer for the two logical source streams. No tree or bitstream
// is serialized to a .shit file. Compare all bits before any digest checks.
#include "core.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace shit;
using Data = std::vector<Byte>;

static void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

struct MemoryReader final : Reader {
    Bytes tail;
    explicit MemoryReader(Bytes bytes) : tail(bytes) {}
    std::size_t read(std::span<Byte> dest) override {
        auto n = std::min(dest.size(), tail.size());
        std::copy_n(tail.begin(), n, dest.begin());
        tail = tail.subspan(n);
        return n;
    }
    void rewind() override { throw std::logic_error("unexpected second pass"); }
};

struct Stream {
    Data bytes;
    std::vector<std::size_t> valid;
    Count bits = 0;

    void add(Bits part) {
        check(part.valid && (part.valid + 7) / 8 == part.bytes.size(), "invalid chunk");
        valid.push_back(part.valid);
        bytes.insert(bytes.end(), part.bytes.begin(), part.bytes.end());
        bits += part.valid;
    }
    bool operator==(const Stream&) const = default;
};

static Data readData(const char* file) {
    std::ifstream input(file, std::ios::binary);
    check(input.good(), "missing fixture");
    Data bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    check(!input.bad() && !bytes.empty(), "empty or unreadable fixture");
    return bytes;
}

static Stream capture(Bytes data) {
    MemoryReader reader(data);
    v2::Options opts;
    Stream stream;
    opts.observe = [&](Bits b) { stream.add(b); };
    v2::Metrics stats;
    v2::pack(reader, data.size(), opts, &stats);
    check(stream.bits > 0 && reader.tail.empty(), "incomplete stream");
    // For the single, untransformed frame used in the film, also walk
    // the captured stream with a fresh decoder outside the pipeline.
    if (stats.frames == 1 && stats.predicted == 0) {
        Stats freq;
        freq.add(data);
        auto tree = build(freq);
        Branches edges(tree);
        Decoder decoder(edges);
        auto tail = Bytes(stream.bytes);
        std::size_t decoded = 0;
        for (auto valid : stream.valid) {
            const auto length = (valid + 7) / 8;
            decoder.decodeBits({tail.first(length), valid}, [&](Byte value) {
                check(decoded < data.size() && data[decoded] == value, "decoded byte differs");
                ++decoded;
            });
            tail = tail.subspan(length);
        }
        decoder.finish();
        check(tail.empty() && decoded == data.size(), "incomplete decode");
        std::cout << "PASS independent decode: " << tree.nodes.size() << " nodes, "
                  << decoded << " bytes\n";
    }
    return stream;
}

int main() try {
    auto source = readData("original.bin");
    auto alternate = readData("mapped.bin");
    check(source.size() == alternate.size(), "length mismatch");
    for (std::size_t i = 0; i < source.size(); ++i) {
        check(static_cast<Byte>(source[i] + 131u) == alternate[i], "wrong permutation");
    }
    auto observed = capture(source);
    check(observed == capture(alternate), "Huffman streams differ");
    std::cout << "PASS identical Huffman streams: " << observed.bits << " bits in "
              << observed.valid.size() << " chunks, including final bit counts\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
