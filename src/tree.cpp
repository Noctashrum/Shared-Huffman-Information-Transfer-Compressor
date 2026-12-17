#include "core.hpp"

namespace shit {
namespace {
Count plusChecked(Count a, Count b) {
    require(b <= std::numeric_limits<Count>::max() - a, io, "字节计数超出 uint64 范围");
    return a + b;
}

void visit(const Tree& t, int index, Code& path, Codes& table) {
    const Node& n = t.nodes[index];
    if (n.leaf()) {
        table[n.symbol] = path.empty() ? Code{0} : path;
        return;
    }
    path.push_back(0);
    visit(t, n.left, path, table);
    path.back() = 1;
    visit(t, n.right, path, table);
    path.pop_back();
}

bool compare(const Tree& a, int i, const Tree& b, int j) {
    if (i < 0 || j < 0) return i == j;
    const Node &x = a.nodes[i], &y = b.nodes[j];
    if (x.leaf() || y.leaf()) return x.leaf() == y.leaf();
    return compare(a, x.left, b, y.left) && compare(a, x.right, b, y.right);
}
} // namespace

void Stats::add(Bytes data) {
    length = plusChecked(length, data.size());
    // Each frequency is bounded by the checked running total.
    if(order.empty() && data.size()>=256) order.reserve(256);
    std::size_t i=0;
    if(order.size()<256) {
        for(;i<data.size();++i) {
            auto& n=freq[data[i]];
            if(!n++) {
                order.push_back(data[i]);
                if(order.size()==256){++i;break;}
            }
        }
    }
    // Once the order is complete no further membership test is needed.
    for(;i<data.size();++i) ++freq[data[i]];
}

Stats scan(Reader& source) {
    Stats s;
    Sha256 hash;
    std::array<Byte, 65536> buffer;
    while (auto n = source.read(buffer)) {
        Bytes data(buffer.data(), n);
        s.add(data);
        hash.update(data);
    }
    s.digest = hash.finish();
    return s;
}

Tree build(const Stats& s) {
    Tree t;
    if (s.order.empty()) return t;
    const int k=static_cast<int>(s.order.size());
    require(k<=256, mismatch, "字节种类超过上限");
    t.nodes.reserve(2*k-1);
    struct Entry { Count weight; int serial; };
    auto before=[](const Entry& a,const Entry& b) {
        return a.weight!=b.weight ? a.weight<b.weight : a.serial>b.serial;
    };
    std::array<Entry,256> leaves, parents;
    std::array<int,256> older;
    Count low=UINT64_MAX,high=0;
    for (int i=0;i<k;++i) {
        Byte c=s.order[i];
        low=std::min(low,s.freq[c]);
        high=std::max(high,s.freq[c]);
        t.nodes.push_back(Node{c});
    }
    if(high-low<static_cast<Count>(k)*3 && k>=32) {
        // Dense histograms: stable counting sort with reverse serial ties.
        // An inclusive end cursor places each newer leaf BEFORE its peers.
        std::array<unsigned,768> ends;
        auto range=static_cast<unsigned>(high-low+1);
        std::fill_n(ends.begin(),range,0u);
        for(Byte c:s.order) ++ends[s.freq[c]-low];
        for(unsigned i=1;i<range;++i) ends[i]+=ends[i-1];
        for(int i=0;i<k;++i) {
            auto w=s.freq[s.order[i]];
            leaves[--ends[w-low]]={w,i};
        }
    } else {
        for (int i=0;i<k;++i) leaves[i]={s.freq[s.order[i]],i};
        std::sort(leaves.begin(),leaves.begin()+k,before);
    }
    // The two minima never decrease, so parent weights are nondecreasing.
    // FIFO across distinct weights, LIFO inside a tie (newest serial first).
    // On a leaf/parent tie the parent always has the newer serial.
    int leaf=0, head=0, tail=0;
    auto take=[&]() -> Entry {
        if (head==tail || (leaf<k && before(leaves[leaf],parents[head])))
            return leaves[leaf++];
        const Entry e=parents[head];
        int prior=older[e.serial-k];
        if (prior<0) ++head;
        else parents[head].serial=prior;
        return e;
    };
    for (int i=0;i<k-1;++i) {
        const Entry right=take();
        const Entry left=take();
        Count weight=plusChecked(left.weight,right.weight);
        int id=k+i;
        t.nodes.push_back(Node{-1,left.serial,right.serial});
        if (tail>head && parents[tail-1].weight==weight) {
            older[i]=parents[tail-1].serial;
            parents[tail-1].serial=id;
        } else {
            older[i]=-1;
            parents[tail++]={weight,id};
        }
    }
    t.root=2*k-2;
    return t;
}

Codes codesFor(const Tree& t) {
    Codes table;
    Code path;
    if (t.root >= 0) visit(t, t.root, path, table);
    return table;
}

bool sameShape(const Tree& a, const Tree& b) {
    return compare(a, a.root, b, b.root);
}
} // namespace shit
