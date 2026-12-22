// Relacy model check of the deque in job_system.c (1 owner, 2 thieves, 3 items). Header-only: git clone https://github.com/dvyukov/relacy
// g++ -std=c++20 -O2 -w -I<relacy clone> deque_relacy_test.cpp -o rl && ./rl      # 2,000,000 random schedules
// ./rl 2                                                                       # all schedules with <=2 context switches
#include <relacy/relacy_std.hpp>
#ifndef SC
#define SC rl::memory_order_seq_cst
#endif
#ifndef PUB
#define PUB rl::memory_order_release
#endif
enum { CAP=4, ITEMS=3 };
struct DQ { rl::atomic<int> top, bottom; rl::atomic<int> buf[CAP];
 DQ(){ top.store(0,rl::memory_order_relaxed); bottom.store(0,rl::memory_order_relaxed); }
 bool push(int j){ int b=bottom.load(rl::memory_order_relaxed); int t=top.load(rl::memory_order_acquire); if(b-t>=CAP) return false; buf[b&(CAP-1)].store(j,rl::memory_order_relaxed); bottom.store(b+1,PUB); return true; }
 int pop(){ int b=bottom.load(rl::memory_order_relaxed)-1; bottom.store(b,SC); int t=top.load(SC);
  if(t>b){ bottom.store(b+1,rl::memory_order_release); return 0; }
  int j=buf[b&(CAP-1)].load(rl::memory_order_relaxed);
  if(t==b){ if(!top.compare_exchange_strong(t,t+1,rl::memory_order_seq_cst,rl::memory_order_relaxed)) j=0; bottom.store(b+1,rl::memory_order_release);} return j; }
 int steal(){ int t=top.load(SC); int b=bottom.load(SC); if(t>=b) return 0; int j=buf[t&(CAP-1)].load(rl::memory_order_relaxed);
  if(!top.compare_exchange_strong(t,t+1,rl::memory_order_seq_cst,rl::memory_order_relaxed)) return 0; return j; }
};
struct T : rl::test_suite<T,3> { DQ q; rl::var<int> payload[ITEMS+1]; int seen[ITEMS+1];
 void before(){ for(int i=0;i<=ITEMS;i++) seen[i]=0; }
 void got(int j){ if(j){ RL_ASSERT(j<=ITEMS); RL_ASSERT(payload[j]($)==j*7); RL_ASSERT(seen[j]==0); seen[j]=1; } }
 void thread(unsigned id){ if(id==0){ got(q.pop()); for(int i=1;i<=ITEMS;i++){ payload[i]($)=i*7; q.push(i); if(i==2) got(q.pop()); } got(q.pop()); got(q.pop()); } else { got(q.steal()); got(q.steal()); } }
 void after(){ for(int j;(j=q.pop());) got(j); for(int i=1;i<=ITEMS;i++) RL_ASSERT(seen[i]); }
};
int main(int c,char**v){ rl::test_params p; p.iteration_count=2000000; p.search_type = c>1? rl::sched_full : rl::sched_random; if(c>1){p.context_bound=atoi(v[1]); p.search_type=rl::sched_bound;} bool ok=rl::simulate<T>(p); printf("result %d iters %llu\n",ok,(unsigned long long)p.stop_iteration); return !ok; }
