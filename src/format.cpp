#include "format.hpp"
#include <cstring>

namespace shit::v2 {
namespace {
constexpr std::array<Byte, 8> signature{'S','H','I','T', 2,0,0,0};
constexpr std::size_t checkOffset = 992;
} // namespace

// SHA-256 of the *file pattern* over the first 64 KiB, only for multi-frame
// inputs. It can reject a bad reference early; it cannot produce output.
Digest pattern(Bytes data) {
    require(data.size()>=prefixSize,mismatch,"前缀长度不足");
    std::vector<Byte> buf(data.begin(), data.begin()+prefixSize);
    Ranker r;
    r.normalize(buf,buf);
    return sha256(buf);
}

namespace {
Archive serialize(const Recipe& r) {
    Archive a{};
    std::copy(signature.begin(), signature.end(), a.begin());
    for (int i = 0; i < 8; ++i) a[8+i] = static_cast<Byte>(r.length >> (8*i));
    if (r.collection.grouped) {
        a[16]=1;
        for (int i=0;i<8;++i) a[24+i]=static_cast<Byte>(r.collection.files >> (8*i));
    }
    // File predictor 1. Zero is a valid prediction error, so the field
    // has no terminator disclosing a distinct-byte count.
    a[17]=1;
    std::copy(r.digest.begin(), r.digest.end(), a.begin()+32);
    std::copy(r.innovations.begin(), r.innovations.end(), a.begin()+64);
    const auto& check=r.collection.grouped?r.collection.boundaries:r.prefix;
    std::copy(check.begin(), check.end(), a.begin()+320);
    std::copy(r.hints.begin(), r.hints.end(), a.begin()+352);
    const Digest integrity = sha256(Bytes(a).first(checkOffset));
    std::copy(integrity.begin(), integrity.end(), a.begin()+checkOffset);
    return a;
}
} // namespace

void Ranker::normalize(Bytes src, std::span<Byte> dst) {
    require(src.size()==dst.size(),mismatch,"输入缓冲区长度错误");
    std::size_t i=0;
    for (; i<src.size() && next<256; ++i) {
        Byte x=src[i];
        auto& id=rank[x];
        if (id==256) {
            value[next]=x;
            id=static_cast<std::uint16_t>(next++);
        }
        dst[i]=static_cast<Byte>(id);
    }
    for (; i<src.size(); ++i) dst[i]=static_cast<Byte>(rank[src[i]]);
}

void Ranker::expand(std::span<Byte> bytes) const {
    for (Byte& b:bytes) {
        require(b<next,mismatch,"解码结果含未定义的字节");
        b=value[b];
    }
}
void InverseDelta::apply(std::span<Byte> bytes, const std::array<Byte,256>& delta, bool repeated) {
    std::size_t i = 0;
    // A verified duplicate block ends on the previous byte and all its
    // decoded values have already been assigned, even for small alphabets.
    if (!repeated) for (; i < bytes.size() && next != 256; ++i) {
        Byte id = bytes[i];
        if (!assigned[id]) {
            Byte value = static_cast<Byte>(previous + (next!=0) + delta[next]);
            require(!used[value], mismatch, "参考文件不匹配或压缩包已损坏");
            used[value] = true;
            assigned[id] = true;
            output[id] = value;
            ++next;
        }
        previous = output[id];
        bytes[i] = previous;
    }
    for (; i < bytes.size(); ++i) bytes[i] = output[bytes[i]];
}
void InverseDelta::finish(const std::array<Byte,256>& delta) const {
    require(std::all_of(delta.begin()+next, delta.end(), [](Byte b){ return b == 0; }),
            mismatch, "参考文件不匹配或压缩包已损坏");
}

void readExact(Reader& source, std::span<Byte> buf) {
    while (!buf.empty()) {
        auto n = source.read(buf);
        require(n && n <= buf.size(), mismatch, "读取期间文件长度发生变化");
        buf = buf.subspan(n);
    }
}
void expectEof(Reader& source) {
    Byte b;
    require(!source.read(std::span<Byte>(&b,1)), mismatch, "读取期间文件长度发生变化");
}

void Writer::accept(Bytes decoded, Bytes original, bool sameAsPrevious) {
    require(decoded.size()==std::min<Count>(blockSize,recipe.length-consumed),mismatch,"压缩校验长度错误");
    if (!consumed && !recipe.collection.grouped && recipe.length>blockSize) recipe.prefix=pattern(decoded);
    hash.update(original);
    // An identical frame cannot introduce a new byte, and ends on the
    // same previous byte. No reason to walk it a second time for events.
    if (!sameAsPrevious && next<256) {
        for (Byte b:decoded) {
            if (!seen[b]) {
                seen[b]=true;
                recipe.innovations[next]=static_cast<Byte>(b-previous-(next!=0));
                ++next;
                if (next==256) break;
            }
            previous=b;
        }
    }
    const Layout layout(recipe.length);
    const Count frame=consumed/blockSize;
    if (frame && frame<=layout.pairs) {
        const Count bit=layout.band(frame);
        Byte& word=recipe.hints[bit/8];
        Byte mask=static_cast<Byte>(0x80u >> (bit%8));
        if ((frame-1)%layout.stride==0) word|=mask;
        if (!sameAsPrevious) word&=static_cast<Byte>(~mask);
    }
    consumed+=decoded.size();
}

Archive Writer::finish() {
    require(consumed==recipe.length,mismatch,"压缩校验长度错误");
    recipe.digest=hash.finish();
    return serialize(recipe);
}
Recipe parse(Bytes a) {
    require(a.size() == sizeof(Archive), malformed, "压缩包应为 1,024 字节");
    require(std::equal(signature.begin(), signature.end(), a.begin()), malformed, "SHIT 压缩包的文件标识无效");
    const Digest integrity = sha256(a.first(checkOffset));
    require(std::equal(integrity.begin(), integrity.end(), a.begin()+checkOffset),
            malformed, "压缩包校验失败，文件可能已损坏");
    const auto zero = [](Byte b){return b == 0;};
    Recipe r;
    for (int i = 0; i < 8; ++i) r.length |= Count(a[8+i]) << (8*i);
    require(a[16]<=1 && a[17]<=1 && std::all_of(a.begin()+18,a.begin()+24,zero),
            malformed,"压缩包类型、差分方式或保留区无效");
    if (a[16]) {
        r.collection.grouped=true;
        r.collection.files=0;
        for(int i=0;i<8;++i) r.collection.files|=Count(a[24+i])<<(8*i);
        require(r.collection.files || !r.length,malformed,"空文件夹的长度无效");
        std::copy_n(a.begin()+320,32,r.collection.boundaries.begin());
    } else {
        require(std::all_of(a.begin()+24,a.begin()+32,zero),malformed,"保留区非零");
        std::copy_n(a.begin()+320,32,r.prefix.begin());
    }
    std::copy_n(a.begin()+32,32,r.digest.begin());
    std::copy_n(a.begin()+64,256,r.innovations.begin());
    std::copy_n(a.begin()+352,hintBytes,r.hints.begin());
    const auto maxEvents = std::min<Count>(256,r.length);
    require(std::all_of(r.innovations.begin()+maxEvents,r.innovations.end(),zero),
            malformed,"文件差分区补位非零");
    if (a[17]==0) {
        // Read the earlier v2 preview's previous-byte residuals. A first
        // occurrence after offset zero could never equal the previous byte.
        bool padding=false;
        for(std::size_t i=1;i<256;++i) {
            if(!r.innovations[i]) padding=true;
            else {
                require(!padding,malformed,"文件差分区有间断");
                --r.innovations[i];
            }
        }
    } else {
        for(std::size_t i=1;i<256;++i)
            require(r.innovations[i]!=255,malformed,"文件差分值无效");
    }
    if (r.length <= blockSize)
        require(std::all_of(r.prefix.begin(),r.prefix.end(),zero),malformed,"多余的前缀校验");
    const auto used = Layout(r.length).used;
    for (Count i=used; i<hintBits; ++i)
        require((r.hints[i/8] & (0x80u >> (i%8))) == 0,malformed,"缓存区补位非零");
    return r;
}
} // namespace shit::v2
