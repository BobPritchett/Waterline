// Replay the contact and switch snapshots independent of any GPIO.
bool gestureTests() {
  ScreenGesture g;
  auto event = [&](uint32_t t, bool touching, bool pressed=false,
                   bool edge=false, bool click=false, int turn=0, bool valid=true) {
    Input e=g.update(t,turn,pressed,edge,click,valid,touching?159:-1,touching?173:-1);
    return (e.push ? 1 : 0) | (e.x==159 && e.y==173 ? 2 : 0);
  };
  // Contact first, then a click, then a lingering finger over a new screen.
  if(event(0,true) || event(45,true,true,true) || event(65,true,true,false,true)!=1 ||
     event(90,true,true,false,true) || event(155,true,false,true,true) ||
     event(250,true) || event(320,false))return false;
  // Quick tap, including a short capacitive dropout.
  if(event(400,true) || event(430,false) || event(446,true) || event(470,false) ||
     event(510,false)!=2 || event(600,false))return false;
  // The whole mechanical click can occur between consecutive display refreshes.
  if(event(800,true) || event(835,false,false,true,true)!=1 || event(931,false))return false;
  if(event(1000,true) || event(1010,true,false,false,false,1) || event(1100,false))return false;
  if(event(1200,true) || event(1260,false,false,false,false,0,false) || event(1330,false))return false;
  if(event(1400,true) || event(2200,true) || event(2300,false))return false;
  // A user may leave a finger resting on the glass between two clicks.
  if(event(2400,true,true,true,true)!=1 || event(2430,true,false,true,true) ||
     event(2500,true) || event(2600,true,true,true,true)!=1 ||
     event(2640,false,false,true,true) || event(2700,false))return false;
  if(event(UINT32_MAX-60,true) || event(5,false)!=2)return false;
  return true;
}
