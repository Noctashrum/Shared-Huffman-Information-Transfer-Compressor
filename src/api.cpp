#include "api.h"
#include "files.hpp"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static_assert(sizeof(ShitReport)==72);
static_assert(sizeof(ShitBatchReport)==88);

extern "C" int __cdecl ShitRunV2(unsigned action, const wchar_t* input,
        const wchar_t* reference, const wchar_t* output, ShitProgress callback, void* context,
        ShitReport* report, wchar_t* message, unsigned capacity) {
    if(!report) return shit::usage;
    ShitBatchReport batch{};
    auto path=action==2?reference:input;
    int result=ShitRunMany(action,&path,action==3?0:1,(action==2||action==3)?input:nullptr,
                           output,callback,context,&batch,message,capacity);
    *report=batch.core;
    return result;
}
extern "C" int __cdecl ShitRunMany(unsigned action,const wchar_t* const* paths,unsigned count,
        const wchar_t* archive, const wchar_t* output, ShitProgress callback, void* context,
        ShitBatchReport* batch, wchar_t* message, unsigned capacity) {
    using namespace shit;
    auto error=[&](int status,const char* utf8) {
        if (message && capacity && !MultiByteToWideChar(CP_UTF8,0,utf8,-1,message,static_cast<int>(capacity)))
            message[0]=0;
        return status;
    };
    if (message && capacity) message[0]=0;
    if (!batch || (count && !paths)) return error(usage,"缺少文件参数");
    *batch={};
    auto report=&batch->core;
    try {
        v2::Options options;
        if (callback) options.progress=[&](Phase p,Count done,Count total) {
            return callback(static_cast<unsigned>(p),done,total,context)!=0;
        };
        std::vector<Path> files;
        files.reserve(count);
        for(unsigned i=0;i<count;++i){
            if(!paths[i] || !*paths[i]) return error(usage,"缺少输入路径");
            files.emplace_back(paths[i]);
        }
        Result r=processMany(static_cast<Action>(action),files,archive?archive:L"",output?output:L"",options);
        batch->files=r.files;
        batch->grouped=r.grouped?1:0;
        report->version=r.version;
        report->workers=r.stats.workers;
        report->bytes=r.bytes;
        report->frames=r.stats.frames;
        report->reused=r.stats.cacheHits;
        report->predicted=r.stats.predicted;
        std::copy(r.digest.begin(),r.digest.end(),report->sha256);
        return ok;
    } catch (const Error& e) {
        return error(e.status,e.what());
    } catch (...) {
        return error(io,"无法完成操作，请检查路径、权限与剩余空间");
    }
}
