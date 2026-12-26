#pragma once
#include "model.h"

// Numeric payloads only. Never take network names, credentials or controller IDs.
enum class EventKind : uint8_t {
    Boot=1, Link, Poll, Command, Result, Jets, Body, Memory, Clock, Refused, Dropped
};
#ifdef ARDUINO
void eventLog(EventKind kind,int role,int a=0,int b=0,int c=0);
void beginEvents(int reset);
void serviceEvents(Model& m);
void startExport(bool history);
void pumpExport(bool privateScreen);
bool exporting();
unsigned eventsDropped();
#else
inline void eventLog(EventKind,int,int=0,int=0,int=0){}
#endif
