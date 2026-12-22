// Copyright 2026 Timothy Place
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
using byte=unsigned char;
extern "C" int lookup(const byte*,std::size_t) noexcept;
int main(int, char** args) {
    const int n=std::atoi(args[1]);
    byte p[16]="/c/0000\0,f\0";
    for(int i=0;i<10000;++i) {
        std::snprintf(reinterpret_cast<char*>(p),8,"/c/%04d",i);
        assert(lookup(p,16)==(i<n?i:-1));
    }
    p[3]='a';
    assert(lookup(p,16)==-1);
    std::snprintf(reinterpret_cast<char*>(p),8,"/c/%04d",n-1);
    assert(lookup(p,15)==-1);
    using clock=std::chrono::steady_clock;
    int sum=0;
    const auto start=clock::now();
    for(int i=0;i<30000;++i) sum+=lookup(p,16);
    const auto elapsed=std::chrono::duration<double,std::nano>(clock::now()-start);
    assert(sum==30000*(n-1));
    std::printf("%.2f",elapsed.count()/30000);
}
