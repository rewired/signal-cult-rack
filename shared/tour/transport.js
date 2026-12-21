// The tour's common timebase is independent of scroll distance and render rate.
export const BPM=120;

export function createTransport(){
  let last=null,elapsed=0;
  return (now,running)=>{
    if(running&&last!==null)elapsed+=now-last;
    last=running?now:null;
    return elapsed*BPM/60000;
  };
}

// A short rise into each beat and a longer release. Peak exactly on the beat.
export function monitorPulse(beat){
  const phase=beat-Math.floor(beat);
  const x=Math.min(1,phase/.68,(1-phase)/.08);
  return 1-x*x*(3-2*x);
}

// A swing pair always lasts two steps. Derive phase from the shared beat,
// including the first step at beat zero and all steps crossed on a slow frame.
export function stepPosition(beat,rate,swing){
  const pos=beat*rate;
  if(!swing)return pos;
  const offset=Math.min(.45,Math.max(-.45,swing/100));
  const pair=2*Math.floor(pos/2),within=pos-pair;
  return pair+(within<1-offset ? within/(1-offset) : 1+(within-1+offset)/(1+offset));
}
