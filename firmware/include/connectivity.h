#pragma once
#include "model.h"

void startNetwork();
void syncNetwork(Model& model);
void setSimulating(bool demo);
void submitControl(const Model& model,Intent intent);
void setupWifi(bool open,bool namesOnly=false);
void renameDial(int view,const char* name);
void confirmTrial();
void reconnectWifi();
bool provision(const char* line);
bool networkTests();
