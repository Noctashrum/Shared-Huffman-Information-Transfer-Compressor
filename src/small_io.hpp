#pragma once
#include "files.hpp"
#include <atomic>
#include <thread>

namespace shit {
// Gather whole files that fit in the current codec frame. Offset calculation
// is serial, so workers touch disjoint spans independent of completion order.
// Partial members continue on the normal streaming path across frame edges.
struct SmallFiles {
    static constexpr std::size_t limit=256;
    std::array<std::size_t,limit+1> offset;
    std::size_t count=0;
    SmallFiles(const Selection& set,std::size_t first,std::size_t available) {
        offset[0]=0;
        while(count<limit && first+count<set.members.size()) {
            auto size=set.members[first+count].size;
            if(size>available-offset[count]) break;
            offset[count+1]=offset[count]+static_cast<std::size_t>(size);
            ++count;
        }
    }
    std::size_t bytes() const {return offset[count];}
    template<class F> void each(F work) const {
        const unsigned lanes=std::min<unsigned>(std::clamp(std::thread::hardware_concurrency(),2u,16u),
                                                static_cast<unsigned>(count));
        std::atomic_size_t next{0};
        std::array<std::exception_ptr,16> failures{};
        auto run=[&](unsigned lane) {
            try {
                for(;;) {
                    auto i=next.fetch_add(1,std::memory_order_relaxed);
                    if(i>=count) break;
                    work(i,offset[i],offset[i+1]-offset[i]);
                }
            }catch(...){
                failures[lane]=std::current_exception();
                next.store(count,std::memory_order_relaxed);
            }
        };
        {
            // RAII also joins partially constructed groups on thread creation
            // failure. No callback runs on an I/O worker.
            std::vector<std::jthread> workers;
            workers.reserve(lanes);
            for(unsigned lane=1;lane<lanes;++lane) workers.emplace_back(run,lane);
            run(0);
        }
        for(auto& e:failures) if(e) std::rethrow_exception(e);
    }
};
} // namespace shit
