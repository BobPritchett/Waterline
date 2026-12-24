#include "board.h"
#include <Wire.h>
#include <Adafruit_NeoPixel.h>
#include <driver/gpio.h>

namespace {
class Knob : public lgfx::LGFX_Device {
    lgfx::Panel_GC9A01 lcd;
    lgfx::Bus_SPI bus;
public:
    Knob(){
        auto b=bus.config();
        b.spi_host=SPI2_HOST;
        b.freq_write=80000000;
        b.freq_read=20000000;
        b.spi_3wire=true;
        b.dma_channel=SPI_DMA_CH_AUTO;
        b.pin_sclk=10; b.pin_mosi=11; b.pin_miso=-1; b.pin_dc=3;
        bus.config(b);
        lcd.setBus(&bus);
        auto p=lcd.config();
        p.pin_cs=9; p.pin_rst=14;
        p.memory_width=p.memory_height=p.panel_width=p.panel_height=240;
        p.invert=true;
        p.readable=false;
        p.bus_shared=false;
        lcd.config(p);
        setPanel(&lcd);
    }
} screen;
Adafruit_NeoPixel strip(5,48,NEO_GRB+NEO_KHZ800);
portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
volatile int ticks;
int previous;
int IRAM_ATTR phase(){return (gpio_get_level(GPIO_NUM_45)<<1)|gpio_get_level(GPIO_NUM_42);}
void IRAM_ATTR transition(){
    static DRAM_ATTR const int8_t advance[]={0,-1,1,0,1,0,0,-1,-1,0,0,1,0,1,-1,0};
    portENTER_CRITICAL_ISR(&guard);
    int current=phase();
    ticks=ticks+advance[(previous<<2)|current];
    previous=current;
    portEXIT_CRITICAL_ISR(&guard);
}
// Latch switch edges even when an entire click fits inside a display transfer.
volatile bool switchEdge=false, click=false;
volatile uint32_t pressStart=0;
volatile bool held=false;
void IRAM_ATTR switchChange(){
    portENTER_CRITICAL_ISR(&guard);
    switchEdge=true;
    bool low=!gpio_get_level(GPIO_NUM_41);
    uint32_t now=millis();
    if(low && !held) pressStart=now;
    if(!low && held && now-pressStart>=10) click=true;
    held=low;
    portEXIT_CRITICAL_ISR(&guard);
}
bool sample(int& x,int& y) {
    Wire1.beginTransmission(0x15);
    Wire1.write(2);
    if(Wire1.endTransmission(false)||Wire1.requestFrom(0x15,5)!=5) return false;
    int count=Wire1.read();
    int xh=Wire1.read(), xl=Wire1.read(), yh=Wire1.read(), yl=Wire1.read();
    if(count==0){x=y=-1;return true;}
    x=((xh&15)<<8)|xl;
    y=((yh&15)<<8)|yl;
    return count==1 && x<240 && y<240;
}
}

LGFX_Sprite canvas(&screen);

bool startBoard(){
    for(int pin:{1,2,40,13,5}){
        pinMode(pin,OUTPUT);
        digitalWrite(pin,pin==1||pin==2);
    }
    pinMode(45,INPUT); pinMode(42,INPUT); pinMode(41,INPUT_PULLUP);
    previous=phase();
    attachInterrupt(45,transition,CHANGE);
    attachInterrupt(42,transition,CHANGE);
    attachInterrupt(41,switchChange,CHANGE);
    strip.begin();
    strip.setBrightness(40);
    strip.show();
    screen.init();
    screen.fillScreen(0);
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    if(!canvas.createSprite(240,240)) {
        Serial.println("WL Sprite allocation failed");
        delay(5000);
        ESP.restart();
    }
    ledcAttach(46,5000,8);
    ledcWrite(46,188);
    Wire1.begin(6,7,400000);
    Wire1.setTimeOut(10);
    digitalWrite(5,HIGH); delay(1);
    digitalWrite(5,LOW); delay(1);
    digitalWrite(13,LOW); delay(10);
    digitalWrite(13,HIGH); delay(300);
    pinMode(5,INPUT_PULLUP);
    Wire1.beginTransmission(0x15);
    Wire1.write(0xfe); Wire1.write(0xff);
    return Wire1.endTransmission()==0;
}

Input readBoard(){
    static ScreenGesture gesture;
    int x=-1,y=-1;
    bool valid=sample(x,y);
    portENTER_CRITICAL(&guard);
    int turn=ticks/4;
    ticks=ticks-turn*4;
    uint32_t now=millis();
    bool pressed=!gpio_get_level(GPIO_NUM_41);
    bool edge=switchEdge, pushed=click||(held && pressed && now-pressStart>=18);
    switchEdge=false;click=false;
    portEXIT_CRITICAL(&guard);
    return gesture.update(now,turn,pressed,edge,pushed,valid,x,y);
}

void showBoard(const uint32_t* colors,int test){
    canvas.pushSprite(0,0);
    // RGB1..5 follow the rotary board layout, spaced about 72 degrees apart.
    constexpr int sampleAt[]={11,14,2,5,8};
    for(int i=0;i<5;i++)
        strip.setPixelColor(i,colors?colors[sampleAt[i]]:
            test==0?0x007cff:test==i+1?0xff4400:0);
    strip.show();
}

void label(const char* text,int y,uint32_t color,int size){
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(size);
    canvas.setTextDatum(textdatum_t::middle_center);
    canvas.setTextColor(color);
    canvas.drawString(text,120,y);
}
