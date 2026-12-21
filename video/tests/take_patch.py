"""Generate the ten-second Take Lab fixture from the existing transport palette."""
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
demo = json.loads((root / 'docs/vespers/Blacker Vespers.vcv').read_text(encoding="utf8"))
base = {m['model']:m for m in demo['modules']}
version = json.loads((root.parent/'plugin.json').read_text())['version']
patch = dict(version=demo['version'], zoom=-.4, gridOffset=[-5,-.2], modules=[], cables=[])
def module(i, name, x, *values):
    m = base.get(name,{}).copy() if name in ('AudioInterface2','CableColourKey','Goto','Glue') else dict(
        plugin='SignalCult',model=name,version=version,params=[dict(id=j,value=v) for j,v in enumerate(values)])
    m.update(id=i,pos=[x,0])
    patch['modules'].append(m)
    return m
key = module(8200,'CableColourKey',-4)
module(1,'Pattern',0,0,8,.18,.12,15,320,180)
module(2,'Feedback',10,.87,2,1.025,0)
module(3,'TakeLab',22,0,0,1)
module(4,'Monitor',42)
module(5,'AudioInterface2',66).get('data',{}).pop('audio',None)
goto = module(6,'Goto',74)
goto['data']['jumpPoints']=[dict(moduleId=i,zoom=float(z)) for i,z in [(3,-.25)]+[(-1,0)]*3+[(2,0)]+[(-1,0)]*5]
glue=module(7,'Glue',78)
glue['data']['labels']=[dict(moduleId=i,x=({1:150,2:180,3:300,4:360,5:75}[i]-w)/2,y=1.,width=float(w),size=12.,text=t,
    color=c,fontColor='#121216',angle=0.,skew=0.,opacity=1.,font=0)
    for i,w,t,c in [(1,82,'Rings','#80e6ef'),(2,90,'Echo','#80e6ef'),
        (3,108,'Transport','#ffdb70'),(4,112,'Take preview','#80e6ef'),(5,68,'Stereo','#ffae88')]]
def wire(a,b,c,d,k):
    patch['cables'].append(dict(id=len(patch['cables'])+1,outputModuleId=a,outputId=b,
        inputModuleId=c,inputId=d,color=key['data']['cableColors'][k-1]))
wire(1,0,2,0,5)
wire(2,0,3,0,5)
wire(3,0,4,0,5)
wire(3,1,5,0,1)
wire(3,2,5,1,1)
wire(3,3,1,1,3)
wire(3,3,2,2,3)
wire(3,4,2,4,4)
(root/'tests/Take Lab.vcv').write_bytes((json.dumps(patch,indent=2)+'\n').encode('utf8'))
