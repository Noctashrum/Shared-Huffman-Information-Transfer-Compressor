// In-memory timings, no file creation, no comparison of large outputs.
// Report middle of five trials. Compare tree construction to the v1 heap.
#include "core.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <queue>
#include <random>

using namespace shit;
using Clock=std::chrono::steady_clock;
using Data=std::vector<Byte>;
struct Buffer final:Reader {
    Bytes data;
    size_t offset=0;
    explicit Buffer(Bytes b):data(b){}
    size_t read(std::span<Byte> out) override {
        size_t n=std::min(out.size(),data.size()-offset);
        std::copy_n(data.begin()+offset,n,out.begin());
        offset+=n;
        return n;
    }
    void rewind() override {offset=0;}
};
namespace {
using Key=std::pair<Count,int>;
Tree heap(const Stats& s) {
    Tree tree;
    tree.nodes.reserve(s.order.size()*2-1);
    std::priority_queue<Key,std::vector<Key>,std::greater<Key>> q;
    auto put=[&](Count w,Node n) {
        q.emplace(w,-static_cast<int>(tree.nodes.size()));tree.nodes.push_back(n);
    };
    for(auto x:s.order)put(s.freq[x],Node{x});
    while(q.size()>1){
        auto right=q.top(); q.pop();
        auto left=q.top(); q.pop();
        put(right.first+left.first,Node{-1,-left.second,-right.second});
    }
    tree.root=-q.top().second;return tree;
}
template<class F> double measure(F f,unsigned rounds=5){
    std::vector<double> times;
    for(unsigned r=0;r<rounds;++r){
        const auto t=Clock::now();
        f();
        times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());
    }
    std::sort(times.begin(),times.end());
    return times[rounds/2];
}
}
int main(){
    std::mt19937 rng(42);
    std::cout<<std::fixed<<std::setprecision(3);
    Stats s;
    Data pool(1024*1024);
    for(auto& b:pool)b=Byte(rng());
    s.add(pool);
    Count observed=0;
    auto timeBuild=[&](auto fn){
        constexpr unsigned rounds=5000;
        return measure([&]{for(unsigned i=0;i<rounds;++i)observed+=fn(s).nodes.size();})*1000/rounds;
    };
    double oldTime=timeBuild(heap),newTime=timeBuild(build);
    std::cout<<"256-symbol construction, us/tree: heap="<<oldTime
             <<" queue="<<newTime<<" speedup="<<oldTime/newTime<<"x\n";
    auto t=build(s);
    auto binding=[&](auto make){
        constexpr unsigned rounds=2500;
        return measure([&]{
            for(unsigned i=0;i<rounds;++i) {
                auto code=make();
                code.send(Bytes(pool).first(4),[&](Bits b){observed+=b.bytes[0];});
            }
        })*1000/rounds;
    };
    auto vectors=binding([&]{return Encoding(codesFor(t));});
    auto direct=binding([&]{return Encoding(t);});
    std::cout<<"256-symbol code generation + encode 4 B, us/model: vectors="<<vectors
             <<" direct_tree="<<direct<<" speedup="<<vectors/direct<<"x\n";
    constexpr std::size_t scale=24;
    Data file(v2::blockSize*scale);
    for(std::string type:{"random","periodic","constant","reused-random"}){
        if(type=="random") for(auto& b:file)b=Byte(rng());
        if(type=="periodic"){
            const std::string row="SHIT archive, this is a Huffman compressor.\n";
            for(size_t i=0;i<file.size();++i)file[i]=Byte(row[(i%v2::blockSize)%row.size()]);
        }
        if(type=="constant")std::fill(file.begin(),file.end(),Byte('a'));
        if(type=="reused-random")for(size_t i=0;i<file.size();++i)file[i]=pool[i%pool.size()];
        auto sample=Bytes(file).first(v2::blockSize);
        Stats tmp;tmp.add(sample);
        auto tree=build(tmp);
        Encoding enc(tree);Branches branches(tree);
        Data bits;size_t valid=0;
        enc.send(sample,[&](Bits b){bits.insert(bits.end(),b.bytes.begin(),b.bytes.end());valid+=b.valid;});
        double encode=measure([&]{enc.send(sample,[&](Bits b){observed+=b.bytes[0]+b.valid;});});
        double decode=measure([&]{
            Decoder d(branches);d.decodeBits({bits,valid},[&](Byte b){observed+=b;});d.finish();
        });
        std::cout<<type<<" raw 1MiB ms: encode="<<encode<<" decode="<<decode<<"\n";
        for(int mode=0;mode<2;++mode){
            v2::Options o;o.cache=mode;o.prediction=mode;
            v2::Metrics m;
            auto t=measure([&]{Buffer raw(file);auto header=v2::pack(raw,file.size(),o,&m);observed+=header[33];});
            std::cout<<"  "<<(mode?"optimized":"plain")<<" "<<scale<<"MiB pack="<<t<<" ms; "
                     <<scale*1000/t<<" MiB/s; frames="<<m.frames<<" reuse="<<m.cacheHits<<" predicted="<<m.predicted<<std::endl;
            if (type=="random")break;
        }
    }
    std::cout<<"sink="<<observed<<"\n";
}
