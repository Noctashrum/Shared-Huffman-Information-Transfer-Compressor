/* Optional profiler for the legacy reader in this tree. See docs/PERFORMANCE.md. */
#include "core.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <string_view>

using namespace shit;
struct Memory : Reader {
    Bytes data;
    size_t pos=0;
    size_t read(std::span<Byte> dst) override {
        const auto n=std::min(dst.size(),data.size()-pos);
        std::copy_n(data.begin()+pos,n,dst.begin()); pos+=n; return n;
    }
    void rewind() override { pos=0; }
};
template<class F>
double ms(F fn) {
    auto begin=std::chrono::steady_clock::now();
    fn();
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
}
int main(){
    Memory m;
    std::vector<Byte> input(64*1024*1024);
    m.data=input;
    for(auto name:{"repeated","text","uniform"}){
        std::mt19937 rng(12345);
        std::string_view words="SHIT archive, this is a Huffman compressor.\n";
        for(size_t i=0;i<input.size();i++)
            input[i]=name[0]=='r'?'0':name[0]=='t'?words[i%words.size()]:Byte(rng());
        Stats s; m.rewind();
        double scanMs=ms([&]{s=scan(m);});
        Tree t;
        Reference ref;
        constexpr int reps=1000;
        double buildMs=ms([&]{for(int i=0;i<reps;i++){t=build(s);ref.codes=codesFor(t);}})/reps;
        ref.firstDigest=s.digest;
        Header h{s.length,unsigned(s.order.size()),0,t,s.digest};
        size_t packed=0, restored=0;m.rewind();
        double encodeMs=ms([&]{encodeBits(m,ref.codes,[&](Bits b){packed+=b.valid;});});
        m.rewind();
        double restoreMs=ms([&]{restore(m,ref,h,[&](Bytes out){restored+=out.size();});});
        std::cout<<std::fixed<<std::setprecision(5)<<name<<" bytes="<<restored<<" bits="<<packed
            <<" scan+sha_ms="<<scanMs<<" build+codes_ms="<<buildMs<<" encode_only_ms="<<encodeMs
            <<" restore_including_encode_decode_hash_ms="<<restoreMs<<std::endl;
    }
}
