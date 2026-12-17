#include "core.hpp"
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace shit::v2 {
namespace {
// A periodic byte pattern may become a run of zeroes after XOR with
// a lagged rank. Test four small windows. No predictor or model is persisted.
unsigned chooseLag(Bytes data) {
    if (data.size()<16384) return 0;
    constexpr unsigned sample=256;
    unsigned best=0, score=sample*3; // need >75% exact predictions
    bool constant=true;
    for (unsigned j=0;j<4;++j) {
        auto p=data.data()+data.size()/4*j+256;
        for (unsigned i=0;i<sample;++i) if (p[i]!=data.front()) {constant=false;break;}
    }
    if (constant) return 0;
    for (unsigned lag=1;lag<=64;++lag) {
        unsigned hits=0;
        for (unsigned j=0;j<4;++j) {
            auto cur=data.data()+data.size()/4*j+256;
            auto prev=cur-lag;
            for (unsigned i=0;i<sample;++i) hits+=cur[i]==prev[i];
        }
        if (hits>score) {score=hits;best=lag;}
        if (score==sample*4) break;
    }
    return best;
}

struct Model {
    Encoding encoder;
    Branches decoder;
    explicit Model(const Tree& t) : encoder(t),decoder(t) {}
};

// Consecutive verified identical frames can share one construction even
// if a later worker starts first. Both the codes and tree die with the run.
struct SharedModel {
    std::once_flag ready;
    unsigned distance=0;
    std::optional<Model> model;
};

struct Frame {
    std::vector<Byte> raw, ranks, decoded;
    std::shared_ptr<SharedModel> cache;
    bool identical=false, hit=false;
    void predict(unsigned lag) {
        if (lag) for (std::size_t i=ranks.size();i-->lag;) ranks[i]^=ranks[i-lag];
    }

    void transcode(const Options& options) {
        // Raw bytes already have the bijection property. Only the optional
        // XOR predictor needs canonical ranks (XOR does not commute with
        // arbitrary byte substitutions). Keep that work local to a worker.
        Ranker ranker;
        auto prepareInput=[&]() -> Bytes {
            if (!cache->distance) return raw;
            ranks.resize(raw.size());
            ranker.normalize(raw,ranks);
            predict(cache->distance);
            return ranks;
        };
        bool owner=false;
        Bytes input;
        std::call_once(cache->ready,[&]{
            owner=true;
            cache->distance=options.prediction ? chooseLag(raw) : 0;
            input=prepareInput();
            Stats stats;
            stats.add(input);
            cache->model.emplace(build(stats));
        });
        if (!owner) input=prepareInput();

        // No references to 'raw', 'ranks', hashes, or file-delta data are
        // passed to Decoder. The sole channel between codecs is packed Bits.
        const Model& model=*cache->model;
        Decoder decoder(model.decoder);
        decoded.resize(input.size());
        std::size_t used=0;
        model.encoder.send(input,[&](Bits bits) {
            if (options.observe) options.observe(bits);
            decoder.decodeBits(bits,[&](Byte token) {
                require(used<decoded.size(),mismatch,"码流含额外数据");
                decoded[used++]=token;
            });
        },options.chunk);
        decoder.finish();
        require(used==decoded.size(),mismatch,"块解码长度错误");
        if (unsigned lag=cache->distance) {
            for (std::size_t i=lag;i<decoded.size();++i) decoded[i]^=decoded[i-lag];
            ranker.expand(decoded);
        }
    }
};

// One resident frame per lane. No unbounded work queue; at most 12 CPU
// workers. Joining is mandatory on exceptions, including cancellation.
class Lane {
    const Options& options;
    std::mutex lock;
    std::condition_variable signal;
    bool pending=false, stop=false;
    std::exception_ptr failure;
    std::thread worker;
    void loop() {
        std::unique_lock guard(lock);
        for (;;) {
            signal.wait(guard,[this]{return pending||stop;});
            if (stop) return;
            guard.unlock();
            try { frame.transcode(options); }
            catch (...) { failure=std::current_exception(); }
            guard.lock();
            pending=false;
            signal.notify_one();
        }
    }
public:
    Frame frame;
    explicit Lane(const Options& opts,bool threaded) : options(opts) {
        if (threaded) worker=std::thread(&Lane::loop,this);
    }
    ~Lane() {
        if (worker.joinable()) {
            { std::lock_guard guard(lock); stop=true; }
            signal.notify_one();
            worker.join();
        }
    }
    void launch() {
        if (!worker.joinable()) {frame.transcode(options);return;}
        { std::lock_guard guard(lock); pending=true; }
        signal.notify_one();
    }
    void wait() {
        if (!worker.joinable()) return;
        std::unique_lock guard(lock);
        signal.wait(guard,[this]{return !pending;});
        if (failure) std::rethrow_exception(failure);
    }
};

template<class Accept>
Metrics run(Reader& source, Count length, const Recipe* recipe,
            const Options& opts, Accept accept) {
    const bool packing=recipe==nullptr;
    const auto phase=packing?Phase::compress:Phase::decompress;
    const Count frames=length?1+(length-1)/blockSize:0;
    Metrics stats;
    const unsigned requested=opts.workers?opts.workers:std::max(1u,std::thread::hardware_concurrency()/2);
    stats.workers=static_cast<unsigned>(std::min<Count>(frames,opts.observe?1:std::min(12u,requested)));
    progress(opts.progress,phase,0,length);
    std::vector<std::unique_ptr<Lane>> lanes;
    // With one synchronous worker a second slot retains the previous raw
    // frame for equality checking only; no previous decoded output is reused.
    const unsigned width=stats.workers==1 && frames>1 ? 2 : stats.workers;
    for (unsigned i=0;i<width;++i) lanes.push_back(std::make_unique<Lane>(opts,stats.workers>1));
    Count done=0;
    auto drain=[&] {
        Lane& lane=*lanes[stats.frames%width];
        lane.wait();
        auto& frame=lane.frame;
        accept(frame);
        ++stats.frames;
        stats.cacheHits+=frame.hit;
        stats.predicted+=frame.cache->distance!=0;
        done+=frame.decoded.size();
        progress(opts.progress,phase,done,length);
    };
    Count remaining=length;
    for (Count i=0;i<frames;++i) {
        if (i>=width) drain();
        Lane& lane=*lanes[i%width];
        Frame& f=lane.frame;
        const auto n=static_cast<std::size_t>(std::min<Count>(remaining,blockSize));
        f.raw.resize(n);
        readExact(source,f.raw);
        if (!i && recipe && !recipe->collection.grouped && length>blockSize)
            require(pattern(f.raw)==recipe->prefix,
                    mismatch,"参考文件开头与压缩包不匹配，请选择原文件");
        f.identical=false;
        f.hit=false;
        if (i && n==blockSize && (packing || recipe->repeat(i))) {
            const Frame& previous=lanes[(i-1)%width]->frame;
            f.identical=std::memcmp(f.raw.data(),previous.raw.data(),n)==0;
            require(packing || f.identical,mismatch,"参考文件重复区段与压缩包不匹配");
            f.hit=opts.cache && f.identical;
            if (f.hit) f.cache=previous.cache;
        }
        if (!f.hit) f.cache=std::make_shared<SharedModel>();
        lane.launch();
        remaining-=n;
    }
    expectEof(source);
    while (stats.frames<frames) drain();
    return stats;
}
} // namespace

Archive pack(Reader& source, Count length, const Options& options, Metrics* metrics, Collection collection) {
    Writer writer(length,collection);
    Metrics actual=run(source,length,nullptr,options,[&](const Frame& frame) {
        writer.accept(frame.decoded,frame.raw,frame.identical);
    });
    if (metrics) *metrics=actual;
    return writer.finish();
}

Metrics unpack(Reader& reference, const Recipe& recipe, const Sink& sink, const Options& options) {
    Sha256 hash;
    InverseDelta delta;
    auto stats=run(reference,recipe.length,&recipe,options,[&](Frame& frame) {
        delta.apply(frame.decoded,recipe.innovations,frame.identical);
        hash.update(frame.decoded);
        sink(frame.decoded);
    });
    delta.finish(recipe.innovations);
    require(hash.finish()==recipe.digest,mismatch,"参考文件不匹配或压缩包已损坏");
    return stats;
}
} // namespace shit::v2
