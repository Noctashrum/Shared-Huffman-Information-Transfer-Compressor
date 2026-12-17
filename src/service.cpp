#include "files.hpp"
#include "small_io.hpp"

namespace shit {
namespace {
// A forward-only virtual stream. Blocks straddle any number of small files.
// Up to 16 small files can be opened together. No intermediate disk spool.
class JoinedReader final : public Reader {
    const Selection& selection;
    const Progress& cb;
    std::optional<FileReader> open;
    std::size_t index=0;
    Count left=0;
public:
    JoinedReader(const Selection& s,const Progress& progress) : selection(s),cb(progress){}
    std::size_t read(std::span<Byte> dst) override {
        const auto capacity=dst.size();
        while (!dst.empty() && (left || index<selection.members.size())) {
            if (!open) {
                if(selection.members.size()-index>=8) {
                    SmallFiles window(selection,index,dst.size());
                    if(window.count>=8) {
                        window.each([&](std::size_t i,std::size_t start,std::size_t size){
                            FileReader file(selection.members[index+i].source);
                            require(file.size()==size,mismatch,"读取期间文件大小发生变化");
                            v2::readExact(file,dst.subspan(start,size));
                        });
                        index+=window.count;
                        dst=dst.subspan(window.bytes());
                        progress(cb,Phase::readingFiles,index,selection.members.size());
                        continue;
                    }
                }
                const auto& member=selection.members[index++];
                open.emplace(member.source);
                left=open->size();
                require(left==member.size,mismatch,"读取期间文件大小发生变化");
            }
            if (left) {
                const auto n=open->read(dst.first(static_cast<std::size_t>(std::min<Count>(left,dst.size()))));
                require(n!=0,mismatch,"读取期间文件长度发生变化");
                left-=n;
                dst=dst.subspan(n);
            }
            if (!left) {
                open.reset();
                if(index%128==0) progress(cb,Phase::readingFiles,index,selection.members.size());
            }
        }
        return capacity-dst.size();
    }
    void rewind() override {throw Error(io,"组合文件流不支持回退");}
};
class LegacyReader : public Reader {
    FileReader& reader;
    const Progress& cb;
    Count total, done=0;
    Phase phase=Phase::scanLegacy;
public:
    LegacyReader(FileReader& r, const Progress& p, Count n) : reader(r), cb(p), total(n) {}
    std::size_t read(std::span<Byte> dst) override {
        auto n=reader.read(dst);
        done+=n;
        progress(cb,phase,done,total);
        return n;
    }
    void rewind() override {
        reader.rewind();
        phase=Phase::decompress;
        done=0;
    }
};
} // namespace

Result process(Action action, const Path& input, const Path& reference, const Path& output,
               const v2::Options& options) {
    if (action==Action::inspect) return processMany(action,{},input,{},options);
    const auto& path=action==Action::unpack?reference:input;
    return processMany(action,{&path,1},action==Action::unpack?input:Path{},output,options);
}

Result processMany(Action action,std::span<const Path> paths,const Path& input,const Path& output,
                   const v2::Options& options) {
    Result result;
    if (action!=Action::inspect && action!=Action::measure)
        require(!output.empty() && !paths.empty(),usage,"请指定输入、输出和所需的参考文件");
    if (action==Action::pack || action==Action::measure) {
        const auto selection=enumerate(paths,action==Action::measure?input:Path{},options.progress);
        result.bytes=selection.bytes;
        result.files=selection.members.size();
        result.grouped=selection.grouped;
        result.version=2;
        if(action==Action::measure) return result;
        JoinedReader source(selection,options.progress);
        publish(output,[&](const Sink& write) {
            auto a=v2::pack(source,result.bytes,options,&result.stats,selection.collection());
            std::copy_n(a.begin()+32,32,result.digest.begin());
            write(a);
            progress(options.progress,Phase::commit,result.bytes,result.bytes);
        });
        return result;
    }
    require(action==Action::unpack || action==Action::inspect,usage,"未知操作");
    require(!input.empty(),usage,"请指定压缩包");
    Archive archive=readPackage(input);
    if (archive[4]==1) {
        const Header h=parseLegacy(archive);
        result.version=1;
        result.bytes=h.length;
        result.digest=h.digest;
        if (action==Action::inspect) return result;
        require(paths.size()==1,mismatch,"此压缩包只需要一个原文件");
        FileReader file(paths.front());
        require(file.size()==result.bytes,mismatch,"参考文件长度不匹配");
        publish(output,[&](const Sink& write) {
            LegacyReader ref(file,options.progress,result.bytes);
            const auto table=prepare(ref,h);
            restore(ref,table,h,write);
            progress(options.progress,Phase::commit,result.bytes,result.bytes);
        });
    } else {
        const auto r=v2::parse(archive);
        result.version=2;
        result.bytes=r.length;
        result.digest=r.digest;
        result.grouped=r.collection.grouped;
        result.files=r.collection.files;
        if (action==Action::inspect) return result;
        if (result.grouped) {
            auto set=enumerate(paths,input,options.progress);
            set.grouped=true; // A collection may contain just one regular file.
            require(set.members.size()==result.files,mismatch,"原文件数量不匹配，请选择完整的原件");
            require(set.bytes==result.bytes,mismatch,"原文件总大小不匹配");
            require(set.collection().boundaries==r.collection.boundaries,mismatch,"原文件的顺序或长度不匹配");
            JoinedReader ref(set,options.progress);
            publishDirectory(output,set,[&](const Sink& write) {
                result.stats=v2::unpack(ref,r,write,options);
            },options.progress);
            return result;
        }
        require(paths.size()==1,mismatch,"此压缩包只需要一个原文件");
        FileReader ref(paths.front());
        require(ref.size()==result.bytes,mismatch,"参考文件长度不匹配，请选择原文件");
        publish(output,[&](const Sink& write) {
            result.stats=v2::unpack(ref,r,write,options);
            progress(options.progress,Phase::commit,result.bytes,result.bytes);
        });
    }
    return result;
}
} // namespace shit
