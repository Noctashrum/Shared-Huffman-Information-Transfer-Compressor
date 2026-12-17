#include "files.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <map>
#include <set>

// A single, deterministic file sequence. This metadata belongs to the user's
// selection. Only a commitment to the ordered lengths goes into an archive.
namespace shit {
namespace {
struct Ci {
    bool operator()(const Path& a,const Path& b) const {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    }
};
bool equalPath(const Path& a,const Path& b) {
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
Path normal(const Path& p) {
    require(!p.empty() && p.relative_path().native().find(L':')==std::wstring::npos,io,"文件路径无效");
    Path full=std::filesystem::absolute(p).lexically_normal().make_preferred();
    if (!full.has_filename() && full.has_relative_path()) full=full.parent_path();
    return full;
}
void checkName(const Path& p) {
    const auto& s=p.native();
    require(!s.empty() && s!=L"." && s!=L".." && s.back()!=L'.' && s.back()!=L' ' &&
            s.find_first_of(L"/\\:")==std::wstring::npos,io,"文件名不能安全地还原到本地目录");
}
struct FindHandle {
    HANDLE h;
    ~FindHandle(){if(h!=INVALID_HANDLE_VALUE) FindClose(h);}
};
struct Dir { Path from,to; };
struct Root {
    Path path;
    WIN32_FILE_ATTRIBUTE_DATA info;
};
}

Selection enumerate(std::span<const Path> paths, const Path& exclude,const Progress& cb) {
    require(!paths.empty(),usage,"请选择文件或文件夹");
    Selection out;
    progress(cb,Phase::enumerate,0,0);
    const auto excluded=exclude.empty()?Path{}:normal(exclude);
    std::vector<Root> roots;
    std::set<Path,Ci> selected;
    roots.reserve(paths.size());
    for (const auto& input:paths) {
        const auto path=normal(input);
        if(!selected.emplace(path).second) continue;
        WIN32_FILE_ATTRIBUTE_DATA info;
        require(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info)!=0,
                io,"无法读取输入，请检查路径与权限");
        require(!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT),io,"不支持目录联接、符号链接或其他重解析点");
        require(path.has_filename(),io,"请选择文件夹，不能直接使用磁盘根目录");
        roots.push_back({path,info});
        if (!(roots.size()%128)) progress(cb,Phase::enumerate,roots.size(),0);
    }
    out.grouped=roots.size()!=1 || (roots[0].info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    std::vector<Dir> pending;
    std::set<Path,Ci> names;
    auto add=[&](const Path& from,const Path& to,DWORD attr,DWORD high,DWORD low){
        require(!(attr&FILE_ATTRIBUTE_REPARSE_POINT),io,"文件夹中含有链接或重解析点，无法安全遍历");
        if (attr&FILE_ATTRIBUTE_DIRECTORY) {
            if (!to.empty()) out.directories.push_back(to);
            pending.push_back({from,to});
        } else {
            if (!excluded.empty() && equalPath(from,excluded)) {
                require(!selected.contains(from),mismatch,"请选择原件，不能用压缩包自身代替原文件");
                return;
            }
            Count n=(Count(high)<<32)|low;
            require(n<=UINT64_MAX-out.bytes,io,"文件总大小超出 64 位范围");
            out.bytes+=n;
            out.members.push_back({from,to,n});
        }
        if ((out.members.size()+out.directories.size())%128==0)
            progress(cb,Phase::enumerate,out.members.size(),0);
    };
    // Make input order immaterial, including ties on a basename. A single
    // directory represents its contents. Several roots retain their names.
    std::sort(roots.begin(),roots.end(),[](const Root& a,const Root& b){return a.path.native()<b.path.native();});
    std::map<Path,Count,Ci> suffixes;
    for (const auto& root:roots) {
        const auto& path=root.path;
        for (Path parent=path.parent_path();parent.has_relative_path();parent=parent.parent_path())
            require(!selected.contains(parent),usage,"已选择整个文件夹，请移除其中重复选择的文件");
        const auto& info=root.info;
        Path relative=path.filename();
        checkName(relative);
        if ((info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && roots.size()==1) relative.clear();
        else if (!names.insert(relative).second) {
            bool dir=(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=0;
            auto stem=dir?relative.native():relative.stem().native();
            auto ext=dir?L"":relative.extension().native();
            auto& serial=suffixes.try_emplace(relative,2).first->second;
            do relative=stem+L" ("+std::to_wstring(serial++)+L")"+ext;
            while(!names.insert(relative).second);
        }
        add(path,relative,info.dwFileAttributes,info.nFileSizeHigh,info.nFileSizeLow);
    }
    while(!pending.empty()) {
        auto [dir,relative]=std::move(pending.back());
        pending.pop_back();
        WIN32_FIND_DATAW item{};
        FindHandle find{FindFirstFileExW((dir/L"*").c_str(),FindExInfoBasic,&item,FindExSearchNameMatch,
                                         nullptr,FIND_FIRST_EX_LARGE_FETCH)};
        if (find.h==INVALID_HANDLE_VALUE) {
            if (GetLastError()==ERROR_FILE_NOT_FOUND) continue;
            throw Error(io,"无法列出文件夹内容，请检查权限与路径长度");
        }
        do {
            Path leaf=item.cFileName;
            if (leaf==L"." || leaf==L"..") continue;
            checkName(leaf);
            add(dir/leaf,relative/leaf,item.dwFileAttributes,item.nFileSizeHigh,item.nFileSizeLow);
        } while (FindNextFileW(find.h,&item));
        require(GetLastError()==ERROR_NO_MORE_FILES,io,"读取文件夹内容失败");
    }
    std::sort(out.members.begin(),out.members.end(),[](const Member& a,const Member& b){
        return a.relative.native()<b.relative.native();
    });
    return out;
}

v2::Collection Selection::collection() const {
    if (!grouped) return {};
    Sha256 hash;
    std::array<Byte,8192> chunk;
    std::size_t used=0;
    auto append=[&](Count size){
        for(unsigned shift=0;shift<64;shift+=8) chunk[used++]=static_cast<Byte>(size>>shift);
        if(used==chunk.size()) {hash.update(chunk);used=0;}
    };
    append(members.size());
    for(const auto& file:members) append(file.size);
    hash.update(Bytes(chunk).first(used));
    return {true,members.size(),hash.finish()};
}
} // namespace shit
