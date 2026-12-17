#include "core.hpp"

namespace shit {
// Create short codes in place. A path is kept on the stack for the rare
// >56-bit case, without allocating a vector for each ordinary leaf.
Encoding::Encoding(const Tree& tree) {
    if(tree.root<0)return;
    std::array<Byte,255> path;
    fixed8=true;
    auto visit=[&](auto&& self,int index,unsigned depth,Count word)->void {
        const Node& node=tree.nodes[index];
        if(node.leaf()){
            if(depth!=8) fixed8=false;
            fast[node.symbol]={word,depth?depth:1};
            if(depth>56) longCodes[node.symbol].assign(path.begin(),path.begin()+depth);
            return;
        }
        require(depth<path.size(),mismatch,"码字过长");
        path[depth]=0;
        self(self,node.left,depth+1,word<<1);
        path[depth]=1;
        self(self,node.right,depth+1,(word<<1)|1);
    };
    visit(visit,tree.root,0,0);
}

Encoding::Encoding(const Codes& codes) {
    fixed8=true;
    for (std::size_t i=0; i<codes.size(); ++i) {
        const Code& c=codes[i];
        require(c.size()<=255,mismatch,"码字过长");
        auto& entry=fast[i];
        entry.width=static_cast<unsigned>(c.size());
        if (c.size()!=8) fixed8=false;
        if (c.size()<=56) {
            for (Byte bit:c) entry.word=(entry.word<<1)|bit;
        } else longCodes[i]=c;
    }
}

void Encoding::send(Bytes data, const BitSink& deliver, std::size_t chunk) const {
    require(chunk && chunk<=65536,mismatch,"无效的缓冲区长度");
    std::array<Byte,65536> buffer;
    if (fixed8) {
        while (!data.empty()) {
            auto n=std::min(data.size(),chunk);
            for (std::size_t i=0;i<n;++i) buffer[i]=static_cast<Byte>(fast[data[i]].word);
            deliver({Bytes(buffer.data(),n),n*8});
            data=data.subspan(n);
        }
        return;
    }
    std::size_t used=0;
    Count pending=0;
    unsigned width=0;
    auto byte=[&](Byte b) {
        buffer[used++]=b;
        if (used==chunk) {
            deliver({Bytes(buffer.data(),used),used*8});
            used=0;
        }
    };
    for (Byte symbol:data) {
        const auto code=fast[symbol];
        require(code.width!=0,mismatch,"编码时发现未知符号");
        if (code.width<=56) {
            // At most seven residual bits plus 56 fresh bits. High consumed
            // bits fall off naturally on unsigned left shifts.
            pending=(pending<<code.width)|code.word;
            width+=code.width;
            while (width>=8) {
                width-=8;
                byte(static_cast<Byte>(pending>>width));
            }
        } else {
            for (Byte bit:longCodes[symbol]) {
                pending=(pending<<1)|bit;
                if (++width==8) {
                    byte(static_cast<Byte>(pending));
                    width=0;
                }
            }
        }
    }
    const auto valid=used*8+width;
    if (width) buffer[used++]=static_cast<Byte>(pending<<(8-width));
    if (valid) deliver({Bytes(buffer.data(),used),valid});
}

Branches::Branches(const Tree& t) {
    edge[0]={512,512};
    if (t.root<0) return;
    const Node& root=t.nodes[t.root];
    if (root.leaf()) {
        edge[0][0]=static_cast<std::uint16_t>(256+root.symbol);
        return;
    }
    unsigned used=0;
    fixed8=true;
    auto visit=[&](auto&& self, int index, unsigned depth) -> std::uint16_t {
        const auto& n=t.nodes[index];
        if (n.leaf()) {
            if (depth!=8) fixed8=false;
            return static_cast<std::uint16_t>(256+n.symbol);
        }
        require(used<edge.size(),mismatch,"树太大");
        const auto id=static_cast<std::uint16_t>(used++);
        edge[id][0]=self(self,n.left,depth+1);
        edge[id][1]=self(self,n.right,depth+1);
        return id;
    };
    visit(visit,t.root,0);
}
} // namespace shit
