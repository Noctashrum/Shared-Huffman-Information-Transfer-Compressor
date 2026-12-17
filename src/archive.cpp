// Read-only compatibility for v1. There is no v1 writer in the product.
#include "core.hpp"

namespace shit {
namespace {
constexpr std::array<Byte,4> magic{'S','H','I','T'};
constexpr std::size_t treeStart = 32, digestStart = 352;

Count get(Bytes a, int start, int size) {
    Count x = 0;
    for (int i = 0; i < size; ++i) x |= Count(a[start+i]) << (8*i);
    return x;
}
bool zero(Bytes s) {
    return std::all_of(s.begin(), s.end(), [](Byte c) { return c == 0; });
}

struct TreeReader {
    Bytes data;
    unsigned limit;
    unsigned pos = 0, leaves = 0;
    std::array<bool, 256> used{};
    unsigned bit() {
        require(pos < limit, malformed, "树字段截断");
        const unsigned p = pos++;
        return (data[p/8] >> (7 - p%8)) & 1;
    }
    int read(Tree& t, int depth) {
        require(depth <= 255 && t.nodes.size() < 511, malformed, "树深度或节点数超限");
        int index = static_cast<int>(t.nodes.size());
        t.nodes.emplace_back();
        if (bit()) {
            require(limit - pos >= 8, malformed, "叶子字节截断");
            int symbol = 0;
            for (int i = 0; i < 8; ++i) symbol = symbol*2 + bit();
            require(!used[symbol], malformed, "树含重复叶子");
            used[symbol] = true;
            ++leaves;
            t.nodes[index].symbol = symbol;
        } else {
            const int left = read(t, depth+1);
            const int right = read(t, depth+1);
            t.nodes[index] = {-1, left, right};
        }
        return index;
    }
};
} // namespace

Header parseLegacy(Bytes a) {
    require(a.size() == 1024, malformed, "包长度必须为 1024 字节");
    require(std::equal(magic.begin(), magic.end(), a.begin()), malformed, "魔数错误");
    require(get(a, 4, 4) == 1, malformed, "版本不支持");
    require(zero(a.subspan(20,12)) && zero(a.subspan(384)), malformed, "保留区非零");
    Header h{};
    h.length = get(a, 8, 8);
    h.leaves = static_cast<unsigned>(get(a, 16, 2));
    h.treeBits = static_cast<unsigned>(get(a, 18, 2));
    require(h.leaves <= 256 && h.leaves <= h.length && (!h.length || h.leaves),
            malformed, "叶子数与原始长度不一致");
    require(h.treeBits == (h.leaves ? 10*h.leaves-1 : 0), malformed, "树位数错误");
    const Bytes field = a.subspan(treeStart, digestStart - treeStart);
    const unsigned whole = h.treeBits / 8, tail = h.treeBits % 8;
    require(zero(field.subspan(whole + (tail != 0))) &&
            (!tail || !(field[whole] & ((1u << (8-tail)) - 1))), malformed, "树区补位非零");
    if (h.leaves) {
        TreeReader reader{field, h.treeBits};
        h.tree.nodes.reserve(2*h.leaves-1);
        h.tree.root = reader.read(h.tree, 0);
        require(reader.pos == h.treeBits && reader.leaves == h.leaves &&
                h.tree.nodes.size() == 2*h.leaves-1, malformed, "树未恰好消费有效位或节点数量错误");
    }
    std::copy_n(a.begin()+digestStart, h.digest.size(), h.digest.begin());
    return h;
}
} // namespace shit
