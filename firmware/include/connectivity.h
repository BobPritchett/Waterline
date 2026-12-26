#pragma once
#include "model.h"

void startNetwork();
void syncNetwork(Model& model);
void setSimulating(bool demo);
bool submitControl(const Model& model,Intent intent);
// Withdraw only this knob's pending automation. Never sends a command.
void cancelAutoJets();
bool setupWifi(bool open,bool namesOnly=false);
bool renameDial(int view,const char* name);
bool confirmTrial();
bool reconnectWifi();
bool provision(const char* line);
bool networkTests();
