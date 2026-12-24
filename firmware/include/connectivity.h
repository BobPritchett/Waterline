#pragma once
#include "model.h"

void startNetwork();
void syncNetwork(Model& model);
void setSimulating(bool demo);
bool submitControl(const Model& model,Intent intent);
bool setupWifi(bool open,bool namesOnly=false);
bool renameDial(int view,const char* name);
bool confirmTrial();
bool reconnectWifi();
bool provision(const char* line);
bool networkTests();
