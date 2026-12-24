#pragma once
#include <mutex>
#include <condition_variable>
#include <deque>
#include <thread>
#define pdMS_TO_TICKS(x) (x)
#define configMAX_PRIORITIES 25
struct SB { std::mutex m; std::condition_variable cv; std::deque<uint8_t> q; size_t cap; };
typedef SB* StreamBufferHandle_t; typedef void* TaskHandle_t;
inline SB* xStreamBufferCreate(size_t c,size_t){ auto s=new SB; s->cap=c; return s; }
inline void xStreamBufferReset(SB*s){ std::lock_guard<std::mutex> l(s->m); s->q.clear(); }
inline size_t xStreamBufferSend(SB*s,const void*d,size_t n,int to){ std::unique_lock<std::mutex> l(s->m); s->cv.wait_for(l,std::chrono::milliseconds(to),[&]{return s->q.size()<s->cap;}); size_t k=std::min(n,s->cap-s->q.size()); auto p=(const uint8_t*)d; s->q.insert(s->q.end(),p,p+k); s->cv.notify_all(); return k; }
inline size_t xStreamBufferReceive(SB*s,void*d,size_t n,int to){ std::unique_lock<std::mutex> l(s->m); s->cv.wait_for(l,std::chrono::milliseconds(to),[&]{return !s->q.empty();}); size_t k=std::min(n,s->q.size()); auto p=(uint8_t*)d; for(size_t i=0;i<k;i++){p[i]=s->q.front();s->q.pop_front();} s->cv.notify_all(); return k; }
inline int xTaskCreate(void(*f)(void*),const char*,int,void*a,int,TaskHandle_t*h){ std::thread(f,a).detach(); *h=(void*)1; return 1; }
