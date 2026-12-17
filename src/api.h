#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Callback runs on the calling thread, never on a worker. Return zero to
// request cancellation up to and including the final pre-commit callback.
typedef int (__cdecl *ShitProgress)(unsigned phase, uint64_t done, uint64_t total, void* context);
typedef struct {
    uint32_t version;
    uint32_t workers;
    uint64_t bytes;
    uint64_t frames;
    uint64_t reused;
    uint64_t predicted;
    unsigned char sha256[32];
} ShitReport;
typedef struct {
    ShitReport core;
    uint64_t files;
    uint32_t grouped;
    uint32_t reserved;
} ShitBatchReport;

__declspec(dllexport) int __cdecl ShitRunV2(unsigned action, const wchar_t* input,
    const wchar_t* reference, const wchar_t* output, ShitProgress callback, void* context,
    ShitReport* report, wchar_t* message, unsigned capacity);

// Pack (1) / measure (4) receive source paths. Extract (2) receives the
// reference paths and archive. Inspect (3) needs only the archive path.
__declspec(dllexport) int __cdecl ShitRunMany(unsigned action, const wchar_t* const* paths,
    unsigned count,const wchar_t* archive,const wchar_t* output,ShitProgress callback,void* context,
    ShitBatchReport* report,wchar_t* message,unsigned capacity);

#ifdef __cplusplus
}
#endif
