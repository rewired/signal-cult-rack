const mint='#20e6c1',paper='#eeeeec',dim='#a3a6a6',black='#070908';
const wrap=(v,n)=>(v%n+n)%n,clamp=(v,l,h)=>Math.max(l,Math.min(h,v)),num=i=>String(i+1).padStart(2,'0');
const clone=structuredClone;
export const tabs=['ALL','EDIT','PLAY','BANK','KEY','FORM'];
const roles=['Free','Triad','Root','Third','Fifth','Seventh','Ninth'],span=[2,4,8,16],reply=['Off','Echo','Rise','Fall','Mirror','Reverse'];
export function editors({tracks,global,engine,data,rect,text,raw,select,isRunning}){
  let page=0,step=0,oct=0,groove=false,copy=null,mask=engine.scaleMask(2),swing=0;
  let store=false,barGrid=true,queued=-1,live=-1,chain=false,loop=true,part=-1,bar=0;
  const bank=Array(8).fill(null),form=Array.from({length:8},()=>[0,1,0]);
  const actions=[];
  for(const t of tracks)Object.assign(t,{cells:{},lock:false,play:[0,0,0,0,1,80,20,0],history:[],b:null,role:[0,1,0],groove:[0,0,0,0,0]});
  const settings=t=>clone({p:t.p,depth:t.depth,range:t.range,cells:t.cells,play:t.play,b:t.b,role:t.role,groove:t.groove,mute:t.mute});
  function recall(index){
    const s=bank[index];if(!s)return;
    global.splice(0,5,...s.params);mask=s.mask;swing=s.swing;
    s.tracks.forEach((v,i)=>{if(!tracks[i].lock)Object.assign(tracks[i],clone(v))});
    live=index;queued=-1;
  }
  function change(n){page=n;step=0;groove=store=false}
  function remember(i){
    const tr=tracks[i];tr.history=[tr.p[8],...tr.history.filter(x=>x!==tr.p[8])].slice(0,8);
  }
  function reset(){part=-1;bar=0;queued=-1}
  function beat(n){
    let dirty=false;
    if(queued>=0&&(!barGrid||!(n%4))){recall(queued);dirty=true}
    if(chain&&!(n%4)){
      if(part<0||bar>=form[part][1]){
        let next=part+1;
        const enabled=a=>a[2]||bank[a[0]-1];
        while(next<8&&!enabled(form[next]))next++;
        if(next>=8&&loop)next=form.findIndex(enabled);
        if(next<0||next>=8){part=-1;chain=false}
        else {part=next;bar=0;recall(form[part][0]-1)}
      }
      bar++;dirty=true;
    }
    return dirty;
  }
  const scale=()=>global[3]===13?mask:engine.scaleMask(global[3]);
  const intervals=()=>Array.from({length:12},(_,i)=>i).filter(i=>scale()&(1<<i));
  function note(i,j){
    const tr=tracks[i],n=tr.p[9],cell=tr.cells[j],fx=tr.play;
    if(cell?.note!==undefined)return cell.note;
    if(fx[2]&&wrap((j-fx[3])*Math.min(fx[2],n),n)>=fx[2])return 999;
    const [role,length,answer]=tr.role,k=span[length];
    const echo=answer&&Math.floor(j/k)%2;
    const idx=echo?j-k+(answer===5?k-1-2*(j%k):0):j;
    let v=raw(i,idx);
    if(tr.b&&engine.spread(tr.p[8],j)+100<fx[7]*2)v=tr.b[j%tr.b.length];
    if(v===999)return v;
    if(role||part>=0){
      const notes=intervals(),degree=Math.max(0,(form[part]?.[2]||1)-1);
      const d=degree+(role===1?(idx%3)*2:Math.max(0,role-2)*2);
      v=role?global[2]+notes[d%notes.length]+12*Math.floor(d/notes.length):v+notes[degree%notes.length];
    }
    return echo?(answer===4?2*global[2]-v:v+(answer===2?5:answer===3?-5:0)):v;
  }
  function velocity(i,j){
    const tr=tracks[i],p=tr.play;
    return tr.cells[j]?.velocity||clamp(Math.round(p[5]+engine.spread(tr.p[8],j)*p[6]/100),1,100);
  }
  function draw(g,i){
    actions.length=0;
    const tr=tracks[i],n=tr.p[9],fx=tr.play;
    const txt=(x,y,s,color=paper,size=10,align='center',w=225)=>text(g,x,y,String(s),size,color,align,'monospace',w);
    const zone=(x,y,w,h,title,click,adjust)=>actions.push({x,y,w,h,title,click,adjust});
    const btn=(x,y,w,h,title,click,on=false,adjust=null)=>{
      rect(g,x,y,w,h,on?mint:'#272a2c',2.5);
      txt(x+w/2,y+h/2,title,on?black:paper,10,'center',w-5);
      if(click||adjust)zone(x,y,w,h,title,click,adjust);
    };
    const number=(lo,hi,value,set)=>delta=>set(clamp(value+delta,lo,hi));
    rect(g,0,0,237,304,black,0);
    btn(5,4,22,21,'<',()=>select(wrap(i-1,8)));txt(63,15,'TRACK '+num(i),mint,11);
    btn(100,4,22,21,'>',()=>select((i+1)%8));
    btn(129,4,73,21,tr.lock?'LOCKED':'TRACK LOCK',()=>tr.lock=!tr.lock,tr.lock);
    btn(209,4,23,21,'X',()=>change(0));
    if(page===1){
      step=Math.min(step,n-1);
      const first=step-step%16;
      btn(5,31,22,21,'<',()=>step=Math.max(0,first-16));
      txt(63,42,num(first)+'–'+num(Math.min(first+15,n-1)),mint,11);
      btn(100,31,22,21,'>',()=>{if(first+16<n)step=first+16});
      btn(126,31,50,21,'OCTAVE −',()=>oct=Math.max(-9,oct-1));
      btn(180,31,52,21,'OCTAVE +',()=>oct=Math.min(9,oct+1));
      for(let r=0;r<13;r++){
        const pitch=oct*12+6-r,y=57+r*12;
        txt(20,y+6,data.keys[wrap(pitch,12)],pitch%12?dim:mint,9,'right');
        for(let col=0;col<16&&first+col<n;col++){
          const j=first+col,x=25+13*col,v=note(i,j);
          rect(g,x,y,12,11,j===tr.head?'#13473e':j===step?'#17342e':r%2?'#161819':'#202124');
          if(v===pitch)rect(g,x+1,y+1,10,9,tr.cells[j]?.note!==undefined?paper:mint);
          if((!r&&v>pitch&&v!==999)||(r===12&&v<pitch))txt(x+6,y+6,r?'∨':'∧',mint,9);
          zone(x,y,13,12,'Step '+num(j)+' · '+data.keys[wrap(pitch,12)]+(4+Math.floor(pitch/12)),()=>{
            step=j;const c=tr.cells[j]??={};c.note=c.note===pitch?999:pitch;
          });
        }
      }
      for(let j=first;j<Math.min(n,first+16);j++){
        const x=25+(j-first)*13;
        if(j===step)rect(g,x,215,12,14,mint);
        if(j===tr.head)rect(g,x,231,12,1,mint);
        txt(x+6,222,j+1,j===step?black:paper,8);
        zone(x,214,13,18,'Step '+num(j),()=>step=j);
      }
      const cell=tr.cells[step]||{},set=(key,v)=>{(tr.cells[step]??={})[key]=v};
      rect(g,5,234,227,13,'#0e201c');
      txt(10,241,'STEP '+num(step),mint,10,'left');txt(225,241,'OCT '+(4+oct),mint,10,'right');
      btn(5,249,72,22,'PIN',()=>set('note',note(i,step)),cell.note!==undefined&&cell.note!==999);
      btn(82,249,72,22,'REST',()=>set('note',999),cell.note===999);
      btn(159,249,73,22,'CLEAR STEP',()=>delete tr.cells[step]);
      btn(5,275,108,24,'HITS '+(cell.hits?'×'+cell.hits:'AUTO'),()=>set('hits',((cell.hits||0)+1)%9),false,number(0,8,cell.hits||0,v=>set('hits',v)));
      btn(119,275,113,24,'VELOCITY '+(cell.velocity?cell.velocity+'%':'AUTO'),()=>set('velocity',cell.velocity?0:velocity(i,step)),false,number(0,100,velocity(i,step),v=>set('velocity',v)));
    }
    if(page===2){
      const slider=(x,y,w,title,v,low,high,set,display=v+'%')=>{
        rect(g,x,y,w,25,'#222426',3);txt(x+5,y+10,title,paper,9,'left',w-46);txt(x+w-5,y+10,display,mint,10,'right',40);
        rect(g,x+5,y+20,w-10,2,'#424648');
        const zero=clamp(-low/(high-low),0,1),amt=clamp((v-low)/(high-low),0,1);
        rect(g,x+5+Math.min(zero,amt)*(w-10),y+20,Math.abs(amt-zero)*(w-10),2,mint);
        zone(x,y,w,25,title,null,number(low,high,v,set));
      };
      if(groove){
        const a=tr.groove;
        txt(118,42,'GROOVE FROM TRACK',mint);
        for(let j=0;j<=8;j++)btn(5+j*25.4,56,23,23,j===i+1?'–':j||'OFF',()=>{if(j!==i+1)a[0]=j},a[0]===j);
        ['TIMING','VELOCITY','GATE LENGTH'].forEach((name,j)=>slider(5,88+j*34,227,name,a[j+1],0,100,v=>a[j+1]=v));
        txt(118,207,'FILL STYLE',mint);
        ['OFF','DOUBLE','RUSH','FLAM','BREAK'].forEach((name,j)=>btn(5+45.6*j,223,43,26,name,()=>a[4]=j,a[4]===j));
        btn(5,279,227,21,'BACK TO PLAY',()=>groove=false);return;
      }
      for(let j=0;j<n;j++){
        const h=note(i,j)===999?2:velocity(i,j)*.22;
        rect(g,5+226*j/n,54-h,226*.82/n,h,j===tr.head?paper:mint);
      }
      ['MAIN SWING','SWING','EUCLID','ROTATE','RATCHET','VELOCITY','SPREAD','MORPH'].forEach((title,j)=>{
        const v=j?fx[j]:swing;
        slider(5+j%2*116,59+Math.floor(j/2)*27,111,title,v,[0,-45,0,-63,1,1,0,0][j],[45,45,n,63,8,100,100,100][j],val=>{if(j)fx[j]=val;else swing=val},
          j===2?(v?v+'/'+n:'OFF'):j===3?String(v):j===4?'×'+v:v+'%');
      });
      btn(5,172,71,24,'COPY',()=>copy=settings(tr),!!copy);
      btn(81,172,72,24,'PASTE',()=>{if(copy&&!tr.lock)Object.assign(tr,clone(copy))});
      btn(158,172,74,24,'SET B',()=>tr.b=Array.from({length:n},(_,j)=>note(i,j)),!!tr.b);
      txt(6,210,'SEED HISTORY',paper,10,'left');txt(231,210,'TAP TO RECALL',mint,10,'right');
      for(let j=0;j<8;j++){
        const seed=tr.history[j];btn(5+j%4*57,222+Math.floor(j/4)*29,54,24,seed??'',()=>{if(seed!==undefined){remember(i);tr.p[8]=seed}});
      }
      btn(5,279,227,21,'GROOVE + FILLS >',()=>groove=true);
    }
    if(page===3){
      txt(6,42,store?'STORE SCENE':'SCENES',mint,11,'left');
      txt(231,42,store?'PICK DESTINATION':'TAP TO QUEUE',paper,10,'right');
      bank.forEach((s,j)=>{
        const x=5+(j%2)*116,y=55+Math.floor(j/2)*38;
        rect(g,x,y,111,34,live===j?'#113a30':s?'#28282a':'#17191b',3);
        rect(g,x,y,3,34,j===queued?paper:j===live?mint:'#3e4143');
        txt(x+17,y+17,num(j),paper,12);
        if(s){
          txt(x+33,y+10,queued===j?'QUEUED':live===j?'ACTIVE':s.params[1]+' BPM',mint,10,'left');
          txt(x+33,y+24,data.keys[s.params[2]]+' '+data.modes[s.params[3]],dim,9,'left',74);
        }else txt(x+67,y+17,'EMPTY',dim);
        zone(x,y,111,34,'Scene '+num(j),()=>{
          if(store){
            bank[j]={params:[...global],tracks:tracks.map(settings),mask,swing};store=false;live=j;queued=-1;
          }else if(s){if(isRunning())queued=j;else recall(j)}
        });
      });
      btn(5,210,111,25,store?'CANCEL SAVE':'STORE',()=>store=!store,store);
      btn(121,210,111,25,barGrid?'GRID  BAR':'GRID  BEAT',()=>barGrid=!barGrid);
      if(queued>=0)btn(5,241,227,26,'QUEUED '+num(queued)+' / CANCEL',()=>queued=-1);
      else txt(118,254,live>=0?'ACTIVE '+num(live):'STORE TO SAVE A SCENE',mint);
      txt(118,287,'Locked tracks keep their pattern',dim,9);
    }
    if(page===4){
      const root=global[2];
      txt(6,42,'CUSTOM SCALE',paper,11,'left');
      txt(231,42,data.keys[root]+' '+data.modes[global[3]],mint,10,'right');
      ['1','b2','2','b3','3','4','#4','5','b6','6','b7','7'].forEach((degree,j)=>{
        const x=5+j%6*38,y=73+Math.floor(j/6)*44,on=mask&(1<<j);
        rect(g,6+j*19,56,16,6,on?mint:'#343436');
        rect(g,x,y,35,40,on?mint:'#29292a',3);
        txt(x+17.5,y+13,data.keys[(root+j)%12],on?black:paper,12);
        txt(x+17.5,y+28,degree,on?black:dim,10);
        zone(x,y,35,40,'Interval '+degree,()=>{mask=(mask^(1<<j))||mask});
      });
      btn(5,170,110,29,'COPY SCALE',()=>mask=scale());
      btn(121,170,111,29,'USE CUSTOM',()=>global[3]=13,global[3]===13);
      txt(6,215,'ROOT',paper,11,'left');txt(231,215,data.keys[root],mint,11,'right');
      for(const sharp of [false,true])data.keys.forEach((name,j)=>{
        if(name.includes('#')!==sharp)return;
        const x=7+32*[0,1,1,2,2,3,4,4,5,5,6,6][j]-(sharp?10:0),w=sharp?20:30,h=sharp?36:65;
        rect(g,x,230,w,h,root===j?mint:sharp?'#242426':paper,2);
        txt(x+w/2,220+h,name,sharp&&root!==j?paper:black,10);
        zone(x,230,w,h,'Root '+name,()=>global[2]=j);
      });
    }
    if(page===5){
      btn(5,32,111,23,chain?'CHAIN ON':'CHAIN OFF',()=>{chain=!chain;part=-1;bar=0},chain);
      btn(121,32,111,23,loop?'LOOP':'ONCE',()=>loop=!loop);
      ['SCN','BARS','DEGREE'].forEach((name,r)=>txt(21,89+r*25,name,dim,9));
      let total=0;
      form.forEach((a,j)=>{
        if(bank[a[0]-1]||a[2])total+=a[1];
        txt(51+j*24,67,j+1,j===part?mint:dim);
        a.forEach((v,r)=>{
          const min=r===1?1:0,max=[8,64,7][r];
          const title=(v||'–')+(!r&&v&&!bank[v-1]?'!':'');
          btn(40+24*j,78+25*r,23,23,title,dir=>a[r]=min+wrap(v-min+dir,max-min+1),j===part,number(min,max,v,x=>a[r]=x));
        });
      });
      txt(118,164,part>=0?'PART '+(part+1)+'   BAR '+bar+'/'+form[part][1]:total?(chain?'Starts on next bar':total+' bars / Tap CHAIN to start'):'Set a scene or scale degree',mint);
      rect(g,6,177,225,1,'#363638');
      ['ROLE','STEPS','REPLY'].forEach((title,j)=>{
        const options=[roles,span,reply][j];txt(41+j*77,189,title,dim);
        btn(5+j*77,200,73,28,options[tr.role[j]],dir=>tr.role[j]=wrap(tr.role[j]+dir,options.length),!!tr.role[j]&&j!==1);
      });
      const length=span[tr.role[1]],count=Math.min(n,length*2);
      for(let j=0;j<count;j++){
        const v=note(i,j);rect(g,6+j*226/count,v===999?264:252-Math.tanh((v-global[2])/12)*14,180/count,2.5,j<length?paper:mint);
      }
      txt(118,277,tr.role[2]?'CALL   /   REPLY':'Choose a reply for this track',mint);
      txt(118,293,'Left +    Right −    ! empty scene',dim,9);
    }
  }
  function hit(x,y){
    return actions.findLast(a=>x>=a.x&&x<a.x+a.w&&y>=a.y&&y<a.y+a.h);
  }
  return {draw,hit,note,velocity,beat,remember,change,reset,
    sync:()=>engine.customScale(mask),get page(){return page},get swing(){return swing}};
}
