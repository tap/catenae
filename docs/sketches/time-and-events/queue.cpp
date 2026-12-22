// Copyright 2026 Timothy Place
#include <catenae/queue.h>
#include "../osc/delivery.h"
#include <cassert>
#include <cstdio>
#include <thread>
using namespace sketch;
struct arrival { tick frame; };
struct committed { tick frame; };
constexpr committed apply_latency(arrival a, word latency) {
    return {a.frame + latency}; // bounded trace below, no wrap
}
struct envelope { committed at; word epoch; word sequence; change pair[2]; };
using link_type = catenae::queue<envelope,8>;
int main() {
    constexpr link_type link{};
    link_type::state state{};
    static_assert(apply_latency({1000},64).frame==1064);
    constexpr committed absolute{1047};
    static_assert(absolute.frame==1047);
    for (word i=0;i<8;++i) assert(link.push(state,{absolute,1,i,{}}));
    assert(!link.push(state,{}));
    assert(link.dropped(state)==1);
    for (word i=0;i<8;++i) {
        assert(link.front(state)->sequence==i);
        link.pop(state);
    }
    constexpr word count=100000;
    std::thread sender([&] {
        for(word i=0;i<count;++i) {
            envelope g{{1047+i},word(i>=100),i,{{0,i},{1,~i}}};
            // Test producer retries for stress only. Never spin in a real-time callback.
            while (!link.push(state,g)) std::this_thread::yield();
        }
    });
    word stale=0;
    for(word i=0;i<count;++i) {
        const envelope* g=nullptr;
        while (!(g=link.front(state))) std::this_thread::yield();
        assert(g->sequence==i && g->at.frame==1047+i);
        if (g->epoch!=1) ++stale;
        else assert(g->pair[0].value==i && g->pair[1].value==~i);
        link.pop(state);
    }
    sender.join();
    assert(stale==100 && !link.front(state));
    std::printf("groups=%u stale=%u envelope=%zu queue=%zu\n",count,stale,sizeof(envelope),sizeof(state));
}
