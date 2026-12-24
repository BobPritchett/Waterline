#ifdef WATERLINE_DIAGNOSTIC
#include "board.h"
bool touch;
void setup(){
    Serial.begin(115200);
    touch=startBoard();
}
void loop(){
    static int steps=0, presses=0, tx=-1, ty=-1;
    static uint32_t next=0;
    auto in=readBoard();
    steps+=in.turn;
    presses+=in.push;
    if(in.x>=0){tx=in.x; ty=in.y;}
    auto t=millis();
    int led=t/1100%6;
    if(t>=next||in.turn||in.push||in.x>=0){
        Serial.printf("WL CHECK flash=%u ram=%u touch=%d turn=%d push=%d tap=%d,%d led=%d\n",ESP.getFlashChipSize(),ESP.getPsramSize(),touch,steps,presses,tx,ty,led);
        next=t+1000;
    }
    canvas.fillScreen(0x08192bu);
    canvas.drawArc(120,120,117,111,0,360,0x42c6fbu);
    canvas.fillCircle(120,12,5,0xffffffu);
    label("WATERLINE",41,0x62dfff);
    char text[42];
    snprintf(text,sizeof(text),"Turn %+d",steps);
    label(text,78,0xffffff,2);
    snprintf(text,sizeof(text),"Push %d",presses);
    label(text,115,0xffffff,2);
    snprintf(text,sizeof(text),"Touch %d,%d",tx,ty);
    label(text,153,touch?0x68ffc9:0xff8855);
    snprintf(text,sizeof(text),led?"LED %d / 5":"All LEDs",led);
    label(text,185,0xffbe63);
    if(tx>=0) canvas.drawCircle(tx,ty,9,0xffc659u);
    showBoard(nullptr,led);
    delay(15);
}
#endif
