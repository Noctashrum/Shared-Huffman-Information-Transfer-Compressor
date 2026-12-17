#include "files.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <iostream>
#include <sstream>
#include <string_view>

namespace {
using namespace shit;
constexpr auto help=R"(SHIT 1.0   赤石科技
  shit pack <file-or-folder> [...] -o <archive.shit>
  shit unpack <archive.shit> --ref <file-or-folder> [...] -o <output>
  shit inspect <archive.shit>
一次压缩只生成一个 1 KB 的包。请保留所有原文件或等价参考。
多文件或文件夹解压到新文件夹，单文件解压到新文件，均不会覆盖已有内容。
)";
void print(const std::string& text, bool error=false) {
    HANDLE handle=GetStdHandle(error?STD_ERROR_HANDLE:STD_OUTPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(handle,&mode)) {
        int n=MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,nullptr,0);
        std::wstring wide(n,L'\0');
        if (n && MultiByteToWideChar(CP_UTF8,0,text.c_str(),-1,wide.data(),n)) {
            DWORD written;
            if (WriteConsoleW(handle,wide.data(),n-1,&written,nullptr)) return;
        }
    }
    (error?std::cerr:std::cout)<<text;
}
std::string hex(Bytes bytes) {
    std::string out;
    constexpr char digits[]="0123456789abcdef";
    for (Byte c:bytes) {
        out+=digits[c>>4];
        out+=digits[c&15];
    }
    return out;
}
int run(int argc,wchar_t** argv) {
    require(argc>=2,usage,help);
    std::wstring_view cmd=argv[1];
    if (argc==2 && cmd==L"--help") {print(help);return ok;}
    if (argc==2 && cmd==L"--version") {print("SHIT 1.0\n");return ok;}
    if (cmd==L"inspect") {
        require(argc==3 && *argv[2],usage,help);
        auto r=process(Action::inspect,argv[2]);
        print("软件: SHIT 1.0\n文件格式版本: "+std::to_string(r.version)+"\n类型: "+(r.grouped?"文件集合":"单文件")+
              "\n文件数量: "+std::to_string(r.files)+"\n原始长度: "+std::to_string(r.bytes)+
              " B\n目标 SHA-256: "+hex(r.digest)+"\n压缩包格式有效，原始内容将在解压时校验。\n");
        return ok;
    }
    bool pack=cmd==L"pack";
    require((pack || cmd==L"unpack") && argc>=(pack?5:7) && *argv[2],usage,help);
    Path output;
    std::vector<Path> paths;
    bool accepting=pack;
    for (int i=pack?2:3;i<argc;++i) {
        std::wstring_view flag=argv[i];
        if (flag==L"-o") {
            require(output.empty() && ++i<argc && *argv[i],usage,help);
            output=argv[i];
        } else if (flag==L"--ref" && !pack) {
            require(i+1<argc && std::wstring_view(argv[i+1])!=L"-o" &&
                    std::wstring_view(argv[i+1])!=L"--ref",usage,help);
            accepting=true;
        } else {
            require(accepting && !flag.empty() && flag.front()!=L'-',usage,help);
            paths.emplace_back(argv[i]);
        }
    }
    require(!output.empty() && !paths.empty(),usage,help);
    auto r=processMany(pack?Action::pack:Action::unpack,paths,pack?Path{}:Path(argv[2]),output);
    const auto count=std::to_string(r.files)+" 个文件，";
    if (pack) print("压缩完成，"+count+"共 "+std::to_string(r.bytes)+" B，生成 1 个压缩包 (1024 B)。请保留原文件或等价参考文件。\n");
    else print("解压完成，"+count+"共 "+std::to_string(r.bytes)+" B，长度及 SHA-256 校验通过。\n");
    return ok;
}
} // namespace
int wmain(int argc,wchar_t** argv) {
    try {return run(argc,argv);}
    catch (const shit::Error& e) {print(std::string(e.what())+"\n",true);return e.status;}
    catch (const std::exception& e) {print(std::string("系统错误: ")+e.what()+"\n",true);return shit::io;}
}
