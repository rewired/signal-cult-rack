#pragma once
// Scene CV on WT. Returning to the active scene withdraws the queued change.
static void sceneCvTests(){
 auto play=[](int next,int last){
  auto d=std::make_unique<PlayingDrift>();
  for(int i=0;i<8;i++)d->storeScene(i);
  d->activeScene=0;d->put(MacroInput,4);
  d->inputs[0].channels=d->inputs[WeightIn].channels=1;
  int frame=0;
  auto run=[&](int scene,int beats){
   d->inputs[WeightIn].setVoltage((scene+.5f)*1.25f);
   for(int end=frame+beats*100;frame<end;frame++){
    d->inputs[0].setVoltage(frame%100<50?10.f:0.f);
    d->process({1000,.001f,frame});
   }
  };
  run(0,5);d->put(Bpm,137);
  run(next,1);run(last,8);
  return std::pair<int,int>(d->activeScene,d->val(Bpm));
 };
 // Stored scenes hold 120 BPM. 137 is an edit that has not been stored.
 assert(play(4,0)==std::make_pair(0,137));
 assert(play(4,6)==std::make_pair(6,120));
 assert(play(4,4)==std::make_pair(4,120));
 assert(play(0,0)==std::make_pair(0,137));
 // Connecting the cable still recalls the scene at its voltage.
 PlayingDrift d;d.storeScene(2);d.put(Bpm,137);
 d.put(MacroInput,4);d.inputs[WeightIn].channels=1;d.inputs[WeightIn].setVoltage(3.125f);
 d.process({1000,.001f,0});
 assert(d.activeScene==2&&d.val(Bpm)==120);
 puts("Scene CV queue, withdraw, change of mind and first connection OK");
}
