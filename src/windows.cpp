#include "files.hpp"
#include "small_io.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

namespace shit {
namespace {
[[noreturn]] void winError(const char* message, DWORD code = GetLastError()) {
    throw Error(io, std::string(message) + " (Win32 " + std::to_string(code) + ")");
}

void crypto(NTSTATUS s) {
    require(s >= 0, io, "Windows 加密服务失败");
}

void checkPath(const Path& path) {
    auto name = path.relative_path().native();
    require(!name.empty() && name.find(L':') == std::wstring::npos, io, "仅支持普通文件路径");
}

Path tempName(const Path& target) {
    Count nonce=0;
    crypto(BCryptGenRandom(nullptr,reinterpret_cast<Byte*>(&nonce),sizeof nonce,
                           BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    return target.parent_path()/(L".shit-"+std::to_wstring(nonce)+L".tmp");
}
void writeAll(HANDLE h,Bytes data) {
    while (!data.empty()) {
        DWORD n = 0;
        if (!WriteFile(h,data.data(),static_cast<DWORD>(std::min<std::size_t>(MAXDWORD,data.size())),&n,nullptr))
            winError("写入失败");
        require(n != 0, io, "写入未取得进展");
        data = data.subspan(n);
    }
}
Path newTarget(const Path& output) {
    checkPath(output);
    const auto target=std::filesystem::absolute(output).lexically_normal();
    require(target.has_filename(),io,"需要新的输出名称");
    require(GetFileAttributesW(target.c_str())==INVALID_FILE_ATTRIBUTES,io,"输出已存在，拒绝覆盖");
    return target;
}
} // namespace

Sha256::Sha256() {
    crypto(BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0));
    auto status = BCryptCreateHash(provider, &hash, nullptr, 0, nullptr, 0, 0);
    if (status < 0) {
        BCryptCloseAlgorithmProvider(provider, 0);
        crypto(status);
    }
}
Sha256::~Sha256() {
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(provider, 0);
}
void Sha256::update(Bytes data) {
    if (data.empty()) return;
    require(data.size() <= MAXDWORD, io, "摘要分块过大");
    crypto(BCryptHashData(hash, const_cast<Byte*>(data.data()), static_cast<ULONG>(data.size()), 0));
}
Digest Sha256::finish() {
    Digest digest{};
    crypto(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0));
    return digest;
}

FileReader::FileReader(const Path& path) {
    checkPath(path);
    handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) winError("无法打开输入文件");
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle, &info)
        || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        CloseHandle(handle);
        throw Error(io, "输入必须是可重复读取的普通文件");
    }
    length=(Count(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
}
FileReader::~FileReader() { CloseHandle(handle); }
std::size_t FileReader::read(std::span<Byte> dst) {
    DWORD n = 0;
    if (!ReadFile(handle, dst.data(), static_cast<DWORD>(dst.size()), &n, nullptr))
        winError("读取文件失败");
    return n;
}
void FileReader::rewind() {
    if (!SetFilePointerEx(handle, {}, nullptr, FILE_BEGIN)) winError("无法回到参考文件开头");
}

Archive readPackage(const Path& path) {
    FileReader input(path);
    Archive a;
    require(input.size()==a.size(),malformed,"压缩包应为 1,024 字节");
    v2::readExact(input,a);
    v2::expectEof(input);
    return a;
}

void publish(const Path& output, const std::function<void(const Sink&)>& produce) {
    const Path target=newTarget(output);
    Path temp;
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 16; ++attempt) {
        temp=tempName(target);
        h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) break;
        DWORD err = GetLastError();
        if (err != ERROR_FILE_EXISTS) winError("无法创建同目录临时文件", err);
    }
    require(h != INVALID_HANDLE_VALUE, io, "无法独占创建临时文件");
    try {
        produce([&](Bytes data) {writeAll(h,data);});
        if (!FlushFileBuffers(h)) winError("刷新临时文件失败");
        const BOOL closed = CloseHandle(h);
        h = INVALID_HANDLE_VALUE;
        if (!closed) winError("关闭临时文件失败");
        // No MOVEFILE_REPLACE_EXISTING: also protects against a late-arriving target.
        if (!MoveFileExW(temp.c_str(), target.c_str(), 0))
            winError("无法发布输出，目标可能已存在");
    } catch (...) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (!DeleteFileW(temp.c_str())) winError("清理临时文件失败");
        throw;
    }
}

// The whole directory has ONE commit point. Output names come exclusively
// from enumerated local files, never from potentially hostile archive bytes.
void publishDirectory(const Path& output,const Selection& set,
                      const std::function<void(const Sink&)>& produce,const Progress& cb) {
    const auto target=newTarget(output);
    const auto temp=tempName(target);
    if (!CreateDirectoryW(temp.c_str(),nullptr)) winError("无法创建同目录临时文件夹");
    HANDLE h=INVALID_HANDLE_VALUE;
    std::size_t dirs=0,started=0;
    Count remaining=0;
    try {
        for(const Path& child:set.directories) {
            if(!CreateDirectoryW((temp/child).c_str(),nullptr)) winError("无法创建子目录");
            if(++dirs%128==0) progress(cb,Phase::directories,dirs,set.directories.size());
        }
        auto write=[&](Bytes bytes) {
            while (!bytes.empty() || (!remaining && started<set.members.size() && !set.members[started].size)) {
                if(h==INVALID_HANDLE_VALUE) {
                    require(started<set.members.size(),mismatch,"还原结果超出文件总长度");
                    if(set.members.size()-started>=8) {
                        SmallFiles window(set,started,bytes.size());
                        if(window.count>=8) {
                            std::array<bool,SmallFiles::limit> created{};
                            try {
                                window.each([&](std::size_t i,std::size_t start,std::size_t size){
                                    auto path=temp/set.members[started+i].relative;
                                    HANDLE part=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                                            FILE_ATTRIBUTE_NORMAL,nullptr);
                                    if(part==INVALID_HANDLE_VALUE) winError("无法创建还原文件");
                                    created[i]=true;
                                    try {writeAll(part,bytes.subspan(start,size));}
                                    catch(...) {CloseHandle(part);throw;}
                                    if(!CloseHandle(part)) winError("关闭还原文件失败");
                                });
                            }catch(...) {
                                for(std::size_t i=0;i<window.count;++i)
                                    if(created[i]) DeleteFileW((temp/set.members[started+i].relative).c_str());
                                throw;
                            }
                            started+=window.count;
                            bytes=bytes.subspan(window.bytes());
                            progress(cb,Phase::writingFiles,started,set.members.size());
                            continue;
                        }
                    }
                    const auto& file=set.members[started];
                    h=CreateFileW((temp/file.relative).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL,nullptr);
                    if(h==INVALID_HANDLE_VALUE) winError("无法创建还原文件");
                    ++started;
                    remaining=file.size;
                }
                auto n=static_cast<std::size_t>(std::min<Count>(remaining,bytes.size()));
                writeAll(h,bytes.first(n));
                remaining-=n;
                bytes=bytes.subspan(n);
                if(!remaining) {
                    const BOOL closed=CloseHandle(h);
                    h=INVALID_HANDLE_VALUE;
                    if(!closed) winError("关闭还原文件失败");
                    if(started%128==0) progress(cb,Phase::writingFiles,started,set.members.size());
                }
            }
        };
        produce(write);
        write({}); // Also materializes all-empty inputs and trailing empty files.
        require(started==set.members.size() && !remaining,mismatch,"还原结果与文件边界不匹配");
        progress(cb,Phase::commit,set.bytes,set.bytes);
        if(!MoveFileExW(temp.c_str(),target.c_str(),0)) winError("无法发布文件夹，目标可能已存在");
    } catch(...) {
        if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);
        // Remove only files/directories successfully created by this operation.
        while(started) DeleteFileW((temp/set.members[--started].relative).c_str());
        while(dirs) RemoveDirectoryW((temp/set.directories[--dirs]).c_str());
        if(!RemoveDirectoryW(temp.c_str())) winError("未能完全清理临时文件夹");
        throw;
    }
}
} // namespace shit
