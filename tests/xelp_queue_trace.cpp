#include "../WhateverXe/kern_xelp_queue_trace.hpp"
#include "test_check.hpp"
#include <map>
int main() {
 using namespace XELPQueueTrace;
 const uint64_t queue=0xffff900000010000ULL,ctx=queue+0x1000,owner=queue+0x2000,task=queue+0x3000;
 std::map<uint64_t,uint64_t> mem {{queue+0x578,0xAABBCCDD00001234ULL},
  {queue+0x6A8,ctx},{ctx+0x50,owner},{ctx+0x7C,0x1122334400000017ULL},
  {ctx+0x89,0x1746651019ULL},{ctx+0x58,task}};
 auto read=[&](uint64_t p,uint64_t &v){auto i=mem.find(p);if(i==mem.end())return false;v=i->second;return true;};
 Target t;
 TEST_REQUIRE(identify(queue,owner,t,read));TEST_REQUIRE(t.pid==0x1234 && t.id==0x17 && t.task==task);
 TEST_REQUIRE(matches(t,ctx,owner,read));TEST_REQUIRE(!matches(t,ctx+0x100,owner,read));
 mem[ctx+0x89]^=4;TEST_REQUIRE(matches(t,ctx,owner,read));
 mem[ctx+0x89]^=0x1000;TEST_REQUIRE(!matches(t,ctx,owner,read));mem[ctx+0x89]^=0x1004;
 mem[ctx+0x58]=task+8;TEST_REQUIRE(!matches(t,ctx,owner,read));mem[ctx+0x58]=task;
 mem[ctx+0x7C]++;TEST_REQUIRE(!matches(t,ctx,owner,read));mem[ctx+0x7C]--;
 TEST_REQUIRE(!identify(queue,owner+8,t,read));TEST_REQUIRE(!matches(t,ctx,owner+8,read));
 mem[queue+0x578]=0;TEST_REQUIRE(!identify(queue,owner,t,read));mem[queue+0x578]=0x1234;
 mem[ctx+0x89]&=~1ULL;TEST_REQUIRE(!identify(queue,owner,t,read));mem[ctx+0x89]|=1;
 mem.erase(ctx+0x58);TEST_REQUIRE(!identify(queue,owner,t,read));TEST_REQUIRE(!matches(t,ctx,owner,read));
 unsigned reads=0;
 auto counted=[&](uint64_t, uint64_t &v){++reads;v=1;return true;};
 TEST_REQUIRE(!identify(UINT64_MAX-0x577,owner,t,counted) && reads==0);
 TEST_REQUIRE(!identify(queue,0,t,counted) && reads==0);
 Target invalid=t;invalid.context=UINT64_MAX-0x4f;
 TEST_REQUIRE(!matches(invalid,invalid.context,owner,counted) && reads==0);
 TEST_REQUIRE(!matches(t,ctx,0,counted) && reads==0);
 mem[ctx+0x58]=task;
 mem[queue+0x6A8]=UINT64_MAX-0x4f;
 const auto saved=t;
 TEST_REQUIRE(!identify(queue,owner,t,read));
 TEST_REQUIRE(t.queue==saved.queue && t.context==saved.context && t.task==saved.task);
}
