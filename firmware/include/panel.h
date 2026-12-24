#pragma once

#include <IPAddress.h>
#include "model.h"
#include "control.h"

// Call from the network worker. Only commit out on Ok. The caller supplies
// the role binding, status and sample timestamp after checking the identity.
PanelResult readPanel(IPAddress ip, Panel& out);

enum class Dispatch { Blocked, NoChange, Sent, Uncertain, Rejected };
Dispatch sendStep(IPAddress ip,const Panel& expected,Intent intent,uint32_t began,
                  bool automatic,waterline::Change& change,bool (*allowed)());

// In-memory protocol checks. Does not open a socket.
bool panelTests();
