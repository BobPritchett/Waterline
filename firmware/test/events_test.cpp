#include "../include/event_store.h"
#include <cassert>
#include <cstdio>
using namespace diagnostic;

struct Fake {
    Record data[256];
    int erases=0;
    Fake(){memset(data,255,sizeof(data));}
    bool erase(int n){++erases;memset(&data[128*n],255,4096);return true;}
    bool get(int n,Record& r){r=data[n];return true;}
    bool put(int n,Record r){assert(data[n].blank());data[n]=r;return true;}
};
int main(){
    Store<2> log;
    Fake flash;
    assert(log.recover(flash.data) && !log.count);
    Record e;
    e.kind=EventKind::Poll;e.role=1;e.a=2;e.b=9000;e.c=-65;
    for(int i=0;i<256;++i)assert(log.append(flash,e));
    assert(log.count==256 && !log.head && !flash.erases);
    assert(log.recover(flash.data) && log.count==256 && !log.head);
    assert(log.append(flash,e) && log.seq==257 && log.count==129 && flash.erases==1);
    flash.data[1]=e; // Interrupted write with missing sequence and checksum.
    assert(log.recover(flash.data) && log.head==2 && log.count==129);
    assert(log.append(flash,e) && log.seq==258);
    flash.data[2].a=7;
    assert(log.recover(flash.data) && log.head==3 && log.count==129);
    assert(log.append(flash,e));
    assert(log.recover(flash.data) && log.count==130 && log.head==4);
    flash.data[40].magic=1234;
    assert(!log.recover(flash.data));
    puts("Event journal recovery, rollover, CRC and unknown storage checks passed");
}
