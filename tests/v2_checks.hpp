#pragma once

// An independent heap oracle for the v1 (weight, -serial) merge order.
static Tree heapOracle(const Stats& stats) {
    using Key=std::pair<Count,int>;
    std::priority_queue<Key,std::vector<Key>,std::greater<Key>> heap;
    Tree tree;
    auto insert=[&](Count weight,Node node) {
        heap.emplace(weight,-static_cast<int>(tree.nodes.size()));
        tree.nodes.push_back(node);
    };
    for (Byte b:stats.order) insert(stats.freq[b],Node{b});
    while (heap.size()>1) {
        auto right=heap.top(); heap.pop();
        auto left=heap.top(); heap.pop();
        insert(right.first+left.first,Node{-1,-left.second,-right.second});
    }
    if (!heap.empty()) tree.root=-heap.top().second;
    return tree;
}
static void verifyBuilder() {
    std::mt19937_64 rng(20261216);
    Data values(256);std::iota(values.begin(),values.end(),0);
    for (int i=0;i<10000;++i) {
        std::shuffle(values.begin(),values.end(),rng);
        Stats stats;
        for (int j=0;j<i%257;++j) {
            Byte c=values[j];
            stats.order.push_back(c);
            stats.freq[c]=1+(i%3==0 ? 0 : rng()%(i%3==1 ? 7 : 1ull<<48));
            stats.length+=stats.freq[c];
        }
        const auto fresh=build(stats);
        const auto oracle=heapOracle(stats);
        CHECK(fresh.root==oracle.root && fresh.nodes.size()==oracle.nodes.size());
        for (std::size_t j=0;j<fresh.nodes.size();++j) {
            auto a=fresh.nodes[j],b=oracle.nodes[j];
            CHECK(a.symbol==b.symbol && a.left==b.left && a.right==b.right);
        }
    }
    std::cout<<"PASS 10000 trees matched the v1 min-heap node by node (including tie order)\n";
}

struct OnePass : Reader {
    Bytes data;
    std::size_t offset=0;
    explicit OnePass(Bytes b) : data(b) {}
    std::size_t read(std::span<Byte> part) override {
        auto n=std::min({data.size()-offset,part.size(),std::size_t(12137)});
        std::copy_n(data.begin()+offset,n,part.begin());
        offset+=n;
        return n;
    }
    void rewind() override { throw std::runtime_error("unexpected second pass"); }
};

static Archive create(Bytes input,const v2::Options& opts={},v2::Metrics* meta=nullptr) {
    OnePass file(input);
    auto result=v2::pack(file,input.size(),opts,meta);
    CHECK(file.offset==input.size());
    return result;
}
static v2::Metrics extract(Bytes reference, const Archive& a, Data& out, const v2::Options& opts={}){
    OnePass file(reference);
    auto meta=v2::unpack(file,v2::parse(a),[&](Bytes data) {
        out.insert(out.end(),data.begin(),data.end());
    },opts);
    CHECK(file.offset==reference.size());
    return meta;
}

static BitSink capture(Stream& s) {
    return [&s](Bits b) {
        s.data.insert(s.data.end(),b.bytes.begin(),b.bytes.end());
        s.bits+=b.valid;
    };
}
static void crossV2() {
    const auto a=bytes("BANANA"), b=bytes("XYZYZY"), bad=bytes("XYYZYZ");
    Stream goodBits{{0xd2,0},9},badBits{{0xc9,0},9};
    v2::Options opts;
    opts.chunk=1;
    for(const auto& target:{a,b}){
        Stream written;
        opts.observe=capture(written);
        const auto archive=create(target,opts);
        CHECK(written==goodBits);
        for (const auto& ref:{a,b,bad}){
            Stream actual;
            opts.observe=capture(actual);
            Data restored;
            auto run=[&]{extract(ref,archive,restored,opts);};
            if (ref==bad){
                fails(mismatch,run);
                CHECK(actual==badBits);
                CHECK(restored==(target==a?bytes("BAANAN"):bad));
            }else{
                run();
                CHECK(restored==target && actual==goodBits);
            }
            std::cout<<"PASS v2 "<<std::string(target.begin(),target.end())<<" <- "
                <<std::string(ref.begin(),ref.end())<<" : "
                <<std::hex<<unsigned(actual.data.at(0))<<" 00"<<std::dec<<" / "<<actual.bits<<" bits -> "
                <<std::string(restored.begin(),restored.end())<<(ref==bad?" rejected\n":" verified\n");
        }
    }
    // Identical innovations cannot describe even the label set, let alone a tree.
    const auto x=v2::parse(create(bytes("ABAC")));
    const auto y=v2::parse(create(bytes("ABBD")));
    CHECK(x.innovations==y.innovations && x.digest!=y.digest);
    CHECK(v2::parse(create(bytes("BANANA"))).innovations==v2::parse(create(bytes("BANNNA"))).innovations);
    // One, two or four distinct input bytes, different Huffman shapes.
    // Even the number of distinct values cannot be read from this field.
    const auto one=v2::parse(create(bytes("AAAA"))).innovations;
    CHECK(one==v2::parse(create(bytes("ABAB"))).innovations);
    CHECK(one==v2::parse(create(bytes("ABCD"))).innovations);
    auto legacyPreview=create(a);
    legacyPreview[17]=0;
    legacyPreview[65]+=1;legacyPreview[66]+=1;
    auto sum=sha256(Bytes(legacyPreview).first(992));
    std::copy(sum.begin(),sum.end(),legacyPreview.begin()+992);
    Data recover;
    extract(b,legacyPreview,recover);
    CHECK(recover==a);
    std::cout<<"PASS same residual for AAAA, ABAB and ABCD; earlier v2 preview remains readable\n";
}

static void randomV2() {
    std::mt19937 rng(0x51A7u);
    Data permutation(256);
    std::iota(permutation.begin(),permutation.end(),0);
    for(unsigned trial=0; trial<200; ++trial) {
        std::shuffle(permutation.begin(),permutation.end(),rng);
        Data a(trial==0 ? 0 : (trial==1 ? 2*v2::blockSize+4539 : rng()%30450)), b;
        unsigned alphabet=trial%3?1+rng()%256:1;
        for(Byte& c:a) {c=Byte(rng()%alphabet);b.push_back(permutation[c]);}
        Stream source,ref;
        v2::Options opts;
        opts.observe=capture(source);
        opts.chunk=1+rng()%53;
        const auto archive=create(a,opts);
        CHECK(v2::parse(archive).digest==sha256(a));
        opts.observe=capture(ref);
        Data output;
        extract(b,archive,output,opts);
        CHECK(output==a && source==ref);
        CHECK(a.empty() || source.bits>=a.size());
    }
    std::cout<<"PASS 200 v2 bijections, actual pack/unpack streams identical, no rewind\n";
}
static void checkCache() {
    constexpr auto n=v2::blockSize;
    Data data(6*n+9);
    for (std::size_t i=0;i<3*n;++i) data[i]=Byte(i%8);
    // A previously unseen byte first appears exactly on a frame boundary.
    std::fill(data.begin()+3*n,data.begin()+6*n,255);
    std::copy_n("xyzABC123",9,data.begin()+6*n);
    Data alt=data;
    for (auto& c:alt)c^=0xf7;
    v2::Options opts;
    opts.workers=4;
    v2::Metrics m;
    auto archive=create(data,opts,&m);
    CHECK(m.frames==7 && m.cacheHits==4 && m.predicted==3);
    Data out;
    auto report=extract(alt,archive,out,opts);
    CHECK(out==data && report.frames==7 && report.cacheHits==4 && report.predicted==3);
    CHECK(archive[352]==0xd8);
    opts.cache=false;
    opts.prediction=false;
    opts.workers=1;
    CHECK(create(data,opts,&m)==archive && m.cacheHits==0 && m.predicted==0);
    out.clear();extract(alt,archive,out,opts);CHECK(data==out);
    opts.cache=true;opts.prediction=true;
    Count blocks=0, bits=0;
    opts.observe=[&](Bits block){++blocks;bits+=block.valid;};
    opts.chunk=32768;
    out.clear();extract(alt,archive,out,opts);
    CHECK(out==data && bits>=data.size() && blocks>=25);
    std::cout<<"PASS repeat plan reused 4/7 models; all frames encoded: "<<bits<<" bits in "<<blocks<<" chunks\n";
    opts.observe={};
    opts.workers=4;
    alt[n]^=1;out.clear();
    fails(mismatch,[&]{extract(alt,archive,out,opts);});
    alt[n]^=1;
    opts.progress=[](Phase,Count done,Count){return done<2*v2::blockSize;};
    fails(cancelled,[&]{create(data,opts);});
    out.clear();
    fails(cancelled,[&]{extract(alt,archive,out,opts);});
    CHECK(out.size()==2*n);
    opts.progress={};
    opts.chunk=0;
    fails(mismatch,[&]{create(data,opts);});
    std::cout<<"PASS bad repeat hint, pack/unpack cancellation and worker exception propagation\n";
}

static void bigLengths() {
    constexpr Count sizes[]={0,1,1ull<<32,(1ull<<32)+123,100000000000000ull,
        100ull<<40,std::numeric_limits<Count>::max()};
    for (Count n:sizes) {
        v2::Layout l(n);
        CHECK(l.used<=v2::hintBits);
        CHECK(!l.pairs||l.band(l.pairs)==l.used-1);
        for (Count k=0;k<l.used;++k) {
            auto first=k*l.stride+1;
            auto last=std::min(l.pairs,(k+1)*l.stride);
            CHECK(l.band(first)==k && l.band(last)==k);
        }
        auto a=create({});
        for(int i=0;i<8;++i)a[8+i]=Byte(n>>(8*i));
        auto sum=sha256(Bytes(a).first(992));
        std::copy(sum.begin(),sum.end(),a.begin()+992);
        CHECK(v2::parse(a).length==n);
    }
    std::cout<<"PASS logical length and complete band coverage up to uint64 max, including 100 TB and 100 TiB (no payload I/O)\n";
}
static void verifyV2() {
    verifyBuilder(); crossV2(); randomV2(); checkCache(); bigLengths();
}
