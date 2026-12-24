#include "../include/gesture.h"
#include "gesture.inc"
#include <cstdio>

int main() {
    if(!gestureTests()) return 1;
    puts("Screen tap and push tests passed");
}
