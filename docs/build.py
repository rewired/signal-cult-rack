from pathlib import Path
import argparse,base64,hashlib,json,shutil,zipfile,struct
from html import escape
from navigation import add_navigation, check_navigation
root=Path(__file__).resolve().parents[1]
docs=root/'docs'
import tempfile
parser=argparse.ArgumentParser()
parser.add_argument('captures',nargs='?',type=Path)
parser.add_argument('--site',type=Path,help='Build a web manual with separate media in a new directory')
parser.add_argument('--preview',type=Path,help='Build just the offline HTML for a local development plugin')
args=parser.parse_args()
if args.preview and args.site:parser.error('Choose either --preview or --site')
if args.site:
 (args.site/'assets').mkdir(parents=True,exist_ok=False)
if args.captures:
 d=args.captures
else:
 temp=tempfile.TemporaryDirectory()
 d=Path(temp.name)
 with zipfile.ZipFile(docs/'captures.zip') as archive:archive.extractall(d)
if not args.site:
 from compact import encode, START, LENGTH
def uri(path,typ='image/png',lossless=False):
 data=path.read_bytes()
 if args.site:
  name=hashlib.sha256(data).hexdigest()[:24]+path.suffix.lower()
  asset=args.site/'assets'/name
  if not asset.exists():asset.write_bytes(data)
  return 'assets/'+name
 data,typ=encode(path,data,typ,lossless)
 return 'data:'+typ+';base64,'+base64.b64encode(data).decode()
ex=json.loads((d/'examples.json').read_text(encoding='utf-8'))
# The captured examples predate the shared Rack cable palette.
AUDIO,PITCH,TIMING,CV,VIDEO='#f3374b','#ffb437','#3695ef','#00b56e','#8b4ade'
MASK,SDF,CHANNEL='#343438','#bf702e','#d1d1d5'
def add_key(patch):
 modules=patch['modules']
 assert not any(m['id']==8200 or m['model']=='CableColourKey' for m in modules)
 x,y=min((m['pos'] for m in modules),key=lambda p:(p[1],p[0]))
 modules.append(dict(id=8200,plugin='Inklen-CableColourKey',model='CableColourKey',version='2.0.3',
                     pos=[x-4,y],params=[],data=dict(theme=3,keyMappings=list(range(49,58))+[48],
                     cableColors=[AUDIO,PITCH,CV,TIMING,VIDEO,MASK,SDF,CHANNEL])))
def cable_color(source,port,target,inlet):
 model=source['model']
 dest=target['model']
 if source['plugin']=='SignalCultVideo':
  if model=='VectorScope' and port>=2:return CV
  if model=='Media' and port in (1,2,3):return AUDIO
  if model=='VideoToSignal':return (CV,AUDIO,TIMING)[port]
  if (dest,inlet) in (('Blend',2),('Feedback',6),('DistanceTransform',0)) or (dest=='BlendPlus' and inlet in range(1,16,2)):return MASK
  if (model in ('DistanceField','SdfBoolean') and port==3) or (model=='DistanceTransform' and port==0) or (dest=='SdfBoolean' and inlet<4):return SDF
  if model=='ChannelSplit' or (dest in ('ChannelJoin','ColorSynth') and inlet<4):return CHANNEL
  if model=='Key' or (model in ('DistanceField','SdfBoolean') and port==0) or (model in ('Fractal','DistanceField3D','DistanceTransform') and port==3):return MASK
  return VIDEO
 if model=='8vert':
  if dest=='Merge':return PITCH
  return CV if dest=='SignalToVideo' else AUDIO
 if model=='LFO':return CV
 raise ValueError(f'No cable color for {model} output {port}')
for slug,patch in ex.items():
 # Original Rack captures use the pre-migration plugin ID.
 for module in patch['modules']:
  if module['plugin']=='SignalCult': module['plugin']='SignalCultVideo'
 nodes={m['id']:m for m in patch['modules']}
 for c in patch['cables']:
  c['color']=cable_color(nodes[c['outputModuleId']],c['outputId'],nodes[c['inputModuleId']],c['inputId'])
 add_key(patch)
 add_navigation(patch,slug)
volume=docs/'volume'
for patch in volume.glob('*.vcv'):
 ex[patch.stem]=json.loads(patch.read_text(encoding='utf-8'))
meta=json.loads((root/'plugin.json').read_text(encoding='utf-8'))
assert meta['version']=='2.'+meta['internalVersion']
for patch in ex.values():
 for module in patch['modules']:
  if module['plugin']==meta['slug']: module['version']=meta['version']
mods={m['slug']:m['name'] for m in meta['modules']}
db={}
for line in (docs/'chapters.txt').read_text(encoding='utf-8').splitlines():
 if not line:continue
 if line.startswith('#'):category=line[1:];continue
 if line.startswith('@'):
  key,lead=line[1:].split('|')
  captures=next((base for base in (docs/'media',volume) if (base/(key+'.txt')).is_file()),d)
  rows=(captures/(key+'.txt')).read_text(encoding='utf-8').splitlines()
  width,x,y,z=map(float,rows[0].split())
  panel,alternate=[docs/'live'/f'{key}-{theme}.png' for theme in ('light','dark')]
  x=y=0
  z=2
  pw,ph=int(width*z),380*z
  for image in (panel,alternate):
   assert struct.unpack('>II',image.read_bytes()[16:24])==(pw,ph),image
  c={}
  for r in rows[1:]:
   kind,n,px,py,name,*values=r.split('\t')
   c[kind+n]=[float(px),float(py),name,*values]
  result=captures/(key+'-out.png')
  m=db[key]=dict(name=mods[key],group=category,lead=lead,pins=[],ref=c,panel=uri(panel,lossless=True),alternatePanel=uri(alternate,lossless=True),variants=['Light','Dark'],size=[width,x,y,z,pw,ph],patch=ex[key],output=uri(result) if result.exists() else '')
 elif line.startswith('!'):m['lab']=line[1:].split('|')
 elif line.startswith('?'):m['help']=line[1:].split('|')
 else:
  point,title,body=line.split('|')
  a,b=map(float,point.split(',')) if ',' in point else c[point][:2]
  assert 0<a<width and 0<b<380,(key,point,a,b)
  m['pins'].append([a,b,title,body])
for n,(slug,param,count,outputs) in enumerate([('DistanceField','P21',37,4),('Noise','P21',21,2),('Blend','P1',11,1),('Warp','P12',10,1)]):
 names=db[slug]['ref'][param][7:]
 assert len(names)==count
 db[slug]['gallery']=[dict(name=name,images=[uri(d/f'gallery{n}-{i}-{o}.png') for o in range(outputs)]) for i,name in enumerate(names)]
db['DistanceTransform']['gallery']=[dict(name=name,images=[uri(d/f'gallery4-{i}-0.png')]) for i,name in enumerate(['DIST','IN','OUT','EDGE','NX','NY'])]
db['Feedback']['gallery']=[dict(name=name,images=[uri(d/(file+'.png'))]) for name,file in [
 ('Live input','fbsource'),('Mask · KEY','fbmask'),('Normal · no mask','fbdemo0'),
 ('Normal · masked','fbdemo1'),('Screen · masked','fbdemo2'),('Difference · masked','fbdemo3')]]
db['SdfBoolean']['gallery']=[dict(name=name,images=[uri(d/f'operation{i}.png')]) for i,name in enumerate(db['SdfBoolean']['ref']['P23'][7:])]
db['Blend']['second']=uri(d/'voronoi.png')
db['TransferFunction']['gallery']=[dict(name=name,images=[uri(d/f'transfer{i}.png')]) for i,name in enumerate(db['TransferFunction']['ref']['P6'][7:])]
db['Pixelate']['gallery']=[dict(name=name,images=[uri(d/(file+'.png'))]) for name,file in [('Square','fieldoff'),('Rectangle · Average 16','rect16'),('Width from FIELD','fieldon')]]
for n,(key,names) in enumerate([
 ('TimeField',['Linear','Radial','Angular','Linear · RGB offsets']),
 ('Filter',db['Filter']['ref']['P6'][7:]),
 ('Composite',['PAL','NTSC','NTSC · worn broadcast']),
 ('Coordinates',['A · Horizontal','B · Vertical','C · Radial','D · Angle'])],5):
 db[key]['gallery']=[dict(name=name,images=[uri(d/f'gallery{n}-{i}-0.png')]) for i,name in enumerate(names)]
 if n<8:db[key]['clip']=uri(d/(key+'Demo.webm'),'video/webm')
tf=db['TimeField']
tf['wiring']=uri(docs/'cables/time-field.png',lossless=True)
db['ChannelJoin']['channelPatch']=uri(docs/'cables/join.png',lossless=True)
tf['gallery']=[dict(name=label,images=[uri(d/f'tfstage{i}.png')]) for i,label in enumerate(
 ['Upper · Pattern','Upper · Time Field','Lower · Pattern','Lower · Time Field'])]+tf['gallery']
assert all(db['BlendPlus']['ref'][f'P{i}'][7:]==db['Blend']['ref']['P1'][7:] for i in range(9,17))
for slug,m in db.items():
 refs=m['ref']
 controls={r[2].upper():k for k,r in refs.items() if k.startswith('P')}
 cv={}
 for key,r in refs.items():
  if not key.startswith('I'):continue
  if slug=='VideoToSignal' and key=='I3':cv['P2']=key
  elif r[2].upper().endswith(' CV'):
   param='P'+str(int(key[1:])-1) if slug=='Feedback' else controls[r[2].upper()[:-3]]
   assert param not in cv
   cv[param]=key
 for suffix,field in [('-a.png','groupA'),('-b.png','groupB'),('-ref.png','demoRef'),('-blue.png','blueChannel'),('.webm','demoClip')]:
  asset=d/f'demo-{slug}{suffix}'
  if asset.is_file():m[field]=uri(asset,'video/webm' if suffix=='.webm' else 'image/png')
 m['cv']=cv
for slug,count in [('Fractal',10),('DistanceField3D',15),('FastBlur',0)]:
 item=db[slug]
 knobs,first=(48,3) if count else (5,2)
 assert item['cv']=={f'P{i}':f'I{i+first}' for i in range(knobs)},slug
 for key,ref in item['ref'].items():
  if key.startswith(('I','O')):
   assert 0<ref[0]<item['size'][0] and 0<ref[1]<380,(slug,key)
 if count:
  names=item['ref']['P51'][7:]
  assert len(names)==count
  item['studies']=[dict(name=name,poster=uri(volume/f'{slug}{i}.jpg','image/jpeg'),
    clip=uri(volume/f'{slug}{i}.webm','video/webm')) for i,name in enumerate(names)]
 if slug!='Fractal':
  item['demoClip']=uri(volume/f'{slug}{count}.webm','video/webm')
db['Fractal']['labyrinth']=dict(poster=uri(volume/'Labyrinth.jpg','image/jpeg'),clip=uri(volume/'Labyrinth.webm','video/webm'))
db['Fractal']['paths']=[dict(name=name,poster=uri(volume/f'{name}.jpg','image/jpeg'),
 clip=uri(volume/f'{name}.webm','video/webm')) for name in ('Zoom','Flight')]
db['Feedback']['clip']=db['Feedback'].pop('demoClip')
db['Media']['demoPoster']=uri(d/'demo-Pilz.png')
# Several guides share the same visible output. Embed each video only once.
for slug,sourceKey in {'Feedback':'Media','FormatMaster':'Pattern','Recorder':'Pattern','Monitor':'Pattern'}.items():
 db[slug]['demoSource']=sourceKey
for slug,m in db.items():
 assert m.get('studies') or db[m.get('demoSource',slug)].get('demoClip') or (slug=='TimeField' and m['clip']),slug
for line in (d/'factory.tsv').read_text(encoding='utf-8').splitlines():
 i,slug,title=line.split('\t')
 picture=uri(d/f'look{i}.webp','image/webp')
 if i=='0':source=picture
 else:db[slug].setdefault('looks',[]).append([title,picture])
assert sum(len(m.get('looks',[])) for m in db.values())==150
# Live endpoints use dedicated instructions. Preserve the raw Tape Loop JSON tokens.
streams={}
for key,width in [('VideoSend',180),('VideoReceive',180),('Splice',210),('Plate',120),
                  ('TileSampler',360),('VideoQuantizer',210),('ReactionDiffusion',360),('FlowField',360),('Relief',360),('Islands',360)]:
 panels=[docs/'live'/f'{key}-{theme}.png' for theme in ('light','dark')]
 for panel in panels:
  assert struct.unpack('>II',panel.read_bytes()[16:24])==(width*2,760),panel
 pins=[]
 for line in (docs/'live'/f'{key}.txt').read_text(encoding='utf-8').splitlines():
  point,title,body=line.split('|')
  x,y=map(int,point.split(','))
  assert 0<x<width and 0<y<380,(key,point)
  pins.append([x,y,title,body])
 streams[key]=dict(name=mods[key],pins=pins,size=[width,0,0,2,width*2,760],
                   panel=uri(panels[0],lossless=True),alternatePanel=uri(panels[1],lossless=True),
                   variants=['Light','Dark'])
for slug,examples in {
 'ReactionDiffusion':['Labyrinth','Turbulent ribbons','Coral','Branches','Spots','Thick walls','Islands'],
 'FlowField':['Vortex','Contour'],
 'Islands':['ID','Random','Color','Size','Center','UV','Gradient','Edge'],
 'Relief':['Lit surface','Normal map','Diffuse','Specular','Shade']
}.items():
 streams[slug]['examples']=[[title,uri(docs/'live'/f'{slug}-{title}.png')] for title in examples]
assert set(db).isdisjoint(streams) and set(db)|set(streams)==set(mods)
# Keep the custom panel tours in the same chapter sequence as the captured examples.
chapters=list(db)
for after,group,slugs in [
 ('SdfBoolean','Masks & distance',['Islands']),
 ('Noise','Generators',['ReactionDiffusion','FlowField']),
 ('Scatter','Spatial',['TileSampler']),
 ('Pixelate','Processing',['VideoQuantizer','Relief']),
 ('GridRot','Live video',['VideoSend','VideoReceive','Splice']),
 ('Splice','Organization',['Plate'])
]:
 index=chapters.index(after)+1
 chapters[index:index]=slugs
 for slug in slugs:
  streams[slug]['group']=group
assert len(chapters)==len(mods) and set(chapters)==set(mods)
for module in meta['modules']:
 if module.get('manualUrl') != meta['manualUrl']+'#'+module['slug']:
  raise ValueError('Incorrect manual link for '+module['slug'])
if args.captures:
 with zipfile.ZipFile(docs/'captures.zip','w',zipfile.ZIP_DEFLATED) as z:
  for pattern in ('demo-*.png','demo-*.webm','fb*.png','operation*.png','tfstage*.png','tfpatch.png'):
   for p in d.glob(pattern):z.write(p,p.name)
  z.write(d/'factory.tsv','factory.tsv')
  for p in d.glob('look*.webp'):z.write(p,p.name)
  for key in ['TimeField','Filter','Composite']:z.write(d/(key+'Demo.webm'),key+'Demo.webm')
  for p in sorted(d.glob('gallery*.png')):z.write(p,p.name)
  for name in ['FormatMasterRed.png','RecorderTake.png','fieldon.png','fieldoff.png','rect16.png','voronoi.png']+[f'transfer{i}.png' for i in range(12)]+['cv.png','intro.png','examples.json']+[k+e for k in db for e in ['.png','.txt','-out.png']]:
   if (d/name).exists(): z.write(d/name,name)
workshop=docs/'sdf'
lessons={}
for key in ['Ghost','Bloom','Tiles','Orbit']:
 patch=json.loads((workshop/(key+'.vcv')).read_text(encoding='utf-8'))
 nodes={m['id']:m['model'] for m in patch['modules']}
 for c in patch['cables']:
  for end,prefix in [('input','I'),('output','O')]:
   assert prefix+str(c[end+'Id']) in db[nodes[c[end+'ModuleId']]]['ref']
 lessons[key]=dict(patch=patch,poster=uri(workshop/(key+'.png')),clip=uri(workshop/(key+'.webm'),'video/webm'))
for key in ['Mask','Dist','Cut']:lessons[key]=uri(workshop/(key+'.png'))
lessons['svg']=uri(workshop/'Ghost.svg','image/svg+xml')
# Portable Rack JSON, with no machine-specific audio device.
drumFile=docs/'Drum Visuals-Audio.vcv'
drumPatch=json.loads(drumFile.read_text(encoding="utf-8"))
def check_public_patch(patch):
 check_navigation(patch)
 for m in patch['modules']:
  if m['plugin']=='Core' and 'audio' in (m.get('data') or {}):
   raise ValueError('Remove local audio settings before packaging')
  if m['model']=='AudioInterface2':
   channels={c['inputId'] for c in patch['cables'] if c['inputModuleId']==m['id']}
   if not {0,1} <= channels:
    raise ValueError('Connect both channels of Audio 2')
if (root/'LICENSE').read_bytes() != (root/'licenses/Signal-Cult.txt').read_bytes():
 raise ValueError('Plugin and distribution license texts differ')
for k,m in db.items():
 assert len(m['pins'])>=3 and m['help'] and m['lab']
 for cable in ex[k]['cables']:
  for prefix,kind in [('input','I'),('output','O')]:
   node=next(i for i in ex[k]['modules'] if i['id']==cable[prefix+'ModuleId'])
   if node['plugin']=='Fundamental':
    assert (node['model']=='LFO' and kind=='O' and cable['outputId'] in (1,2)) or (node['model']=='8vert' and cable[prefix+'Id']==0)
   else:
    assert kind+str(cable[prefix+'Id']) in db[node['model']]['ref']
tutorialDir=docs/'tutorials'
tutorials={}
for slug,title,key,lead,stages,steps,tip in json.loads((tutorialDir/'guides.json').read_text(encoding='utf-8')):
 assert slug not in tutorials and slug not in db and slug not in ('start','sdf')
 assert db[db[key].get('demoSource',key)].get('demoClip') or db[key].get('clip')
 for image,_ in stages:
  assert image in db[key] or image in ('upper','lower') or (tutorialDir/(image+'.png')).exists()
 tutorials[slug]=dict(title=title,key=key,lead=lead,stages=stages,steps=steps,tip=tip)
tutorialImages={f.stem:uri(f) for f in tutorialDir.glob('*.png')}
scope={p.name:uri(p,'video/webm' if p.suffix=='.webm' else 'image/png') for p in (docs/'scope').iterdir() if p.suffix in ('.png','.webm') and p.stem not in ('RasterOut','ScanRow')}
scope['patch']=drumPatch
scope['archive']=base64.b64encode(drumFile.read_bytes()).decode('ascii')
for slug,file in [('VideoToSignal','ScanRow'),('SignalToVideo','RasterOut')]:
 db[slug]['demoPoster']=uri(docs/'scope'/(file+'.png'))
def musicVideo(folder,title,youtube):
 directory=docs/folder
 return dict(patch=json.loads((directory/(title+'.vcv')).read_text(encoding='utf-8')),
             youtube=youtube,start=0 if args.site else START[folder],trailer=0 if args.site else LENGTH,
             clip=uri(directory/'score.webm','video/webm'),
             parts=[uri(directory/f'part{i}.jpg','image/jpeg') for i in range(1,9)])
score=musicVideo('vespers','Blacker Vespers','p4tpD6cu3o8')
pressure=musicVideo('druckkammer','Druckkammer','Yor1v_KSNAs')
lab=musicVideo('labyrinth','The Architecture of Silence','JnArLdIyt3c')
for patch in [*ex.values(),drumPatch,score['patch'],pressure['patch'],lab['patch']]+[lessons[k]['patch'] for k in ('Bloom','Orbit','Ghost','Tiles')]:
 check_public_patch(patch)
lab['trace']=json.loads((docs/'labyrinth'/'trace.json').read_text(encoding='utf-8'))
assert len(lab['trace'])==3638 and all(len(row)==9 for row in lab['trace'])
kit=root/'shared'/'kit'
brand=kit/'assets'/'brand'
html=(docs/'guide.in.html').read_text(encoding='utf-8').replace('@@TOKENS_CSS@@',(kit/'docs'/'tokens.css').read_text(encoding='utf-8')).replace('@@FAVICON@@',uri(brand/'signal-cult-favicon-dark.svg','image/svg+xml')).replace('@@PRESSURE@@',json.dumps(pressure)).replace('@@SCORE@@',json.dumps(score)).replace('@@SCOPE@@',json.dumps(scope)).replace('@@TUTORIALS@@',json.dumps(tutorials,ensure_ascii=False)).replace('@@TUTORIALIMAGES@@',json.dumps(tutorialImages)).replace('@@WORKSHOP@@',json.dumps(lessons)).replace('@@SOURCE@@',source).replace('@@DATA@@',json.dumps(db,ensure_ascii=False).replace('</','<\\/')).replace('@@FONT@@',uri(brand/'Oxanium-SemiBold.ttf','font/ttf')).replace('@@INTRO@@',uri(docs/'cables/intro.png',lossless=True)).replace('@@LOGO@@',uri(brand/'signal-cult-dark.svg','image/svg+xml')).replace('@@VERSION@@',meta['version']).replace('@@INTERNAL@@',meta['internalVersion']).replace('@@CV@@',uri(d/'cv.png',lossless=True)).replace('@@OFL@@',escape((brand/'Oxanium-OFL.txt').read_text(encoding='utf-8'))).replace('@@LICENSE@@',escape((root/'LICENSE').read_text(encoding='utf-8')))
tape=docs/'Tape Loop.vcv'
tidal=root/'Tidal Memory.vcv'
check_public_patch(json.loads(tidal.read_bytes()))
html=html.replace('@@TIDAL@@',base64.b64encode(tidal.read_bytes()).decode('ascii'))
molten=root/'Molten Tide.vcv'
check_public_patch(json.loads(molten.read_bytes()))
html=html.replace('@@MOLTEN@@',base64.b64encode(molten.read_bytes()).decode('ascii'))
current=root/'Cellular Current.vcv'
check_public_patch(json.loads(current.read_bytes()))
html=html.replace('@@CELLULAR@@',base64.b64encode(current.read_bytes()).decode('ascii'))
quarter=root/'Quarter Turn.vcv'
check_public_patch(json.loads(quarter.read_bytes()))
html=html.replace('@@QUARTER@@',base64.b64encode(quarter.read_bytes()).decode('ascii'))
check_public_patch(json.loads(tape.read_text(encoding='utf-8')))
html=html.replace('@@CHAPTERS@@',json.dumps(chapters))
html=html.replace('@@STREAMS@@',json.dumps(streams)).replace('@@TAPE@@',base64.b64encode(tape.read_bytes()).decode())
html=html.replace('@@PALETTE@@','data:application/json;base64,'+base64.b64encode((kit/'docs'/'signal cult.vcvm').read_bytes()).decode())
html=html.replace('@@NANOSVG@@',escape((root/'licenses/NanoSVG.txt').read_text(encoding='utf-8')))
html=html.replace('@@LABSCRIPT@@',(docs/'labyrinth'/'tutorial.js').read_text(encoding='utf-8')).replace('@@LABDATA@@',json.dumps(lab).replace('</','<\\/'))
html=html.replace('@@PREVIEW_FPS@@','24' if args.site else '15')
output=args.site/'index.html' if args.site else (args.preview or root/'Signal Cult - Visual Manual.html')
output.write_text(html,encoding='utf-8')


print(f'{len(mods)} modules · {output}')
def sha256(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b''):
            digest.update(chunk)
    return digest.hexdigest()

if not args.site and not args.preview:
 version=meta['internalVersion']
 release=root/'release'/f'v{version}'
 release.mkdir(parents=True,exist_ok=True)
 prefix=f'SignalCultVideo-{version}'
 with tempfile.TemporaryDirectory(dir=release) as folder:
  stage=Path(folder)
  archive=stage/f'{prefix}-Patches.zip'
  manual=stage/f'{prefix}-Manual.html'
  shutil.copyfile(output,manual)
  with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED,compresslevel=2) as z:
   z.write(output,output.name)
   z.write(docs/'START HERE.txt','START HERE.txt')
   for item in ['LICENSE','NOTICES.md','licenses/NanoSVG.txt','licenses/Spout.txt','licenses/SpoutGL.txt']:
    z.write(root/item,item)
   z.write(brand/'Oxanium-OFL.txt','licenses/Oxanium-OFL.txt')
   z.write(kit/'docs'/'migration.html','Signal Cult Migration.html')
   z.write(tape,tape.name)
   z.write(tidal,tidal.name)
   z.write(docs/'Tidal Memory.md','Tidal Memory.md')
   z.write(molten,molten.name)
   z.write(docs/'Molten Tide.md','Molten Tide.md')
   z.write(current,current.name)
   z.write(docs/'Cellular Current.md','Cellular Current.md')
   z.write(quarter,quarter.name)
   z.write(docs/'Quarter Turn.md','Quarter Turn.md')
   z.write(drumFile,drumFile.name)
   z.write(kit/'docs'/'signal cult.vcvm','signal cult.vcvm')
   z.write(docs/'labyrinth'/'The Architecture of Silence.vcv','The Architecture of Silence.vcv')
   z.write(docs/'druckkammer'/'Druckkammer.vcv','Druckkammer.vcv')
   z.write(docs/'vespers'/'Blacker Vespers.vcv','Blacker Vespers.vcv')
   for path in sorted(workshop.glob('*.vcv'))+[workshop/'Ghost.svg']:
    z.write(path,'SDF Workshop/'+path.name)
   for k,m in db.items():
    z.writestr(m['name']+'.vcv',json.dumps(ex[k],indent=2))
   patch_count=sum(n.endswith('.vcv') for n in z.namelist())
  files=[archive,manual,*release.glob('*.vcvplugin')]
  sums=stage/'SHA256SUMS.txt'
  sums.write_text(''.join(f'{sha256(f)}  {f.name}\n'
                          for f in sorted(files,key=lambda p:p.name)),encoding='ascii')
  for path in (archive,manual,sums):
   path.replace(release/path.name)
  # Keep the existing local download name for the manual workflow.
  shutil.copyfile(release/archive.name,root/'Signal Cult - Example Patches.zip')
 print(f'{patch_count} example patches · {release/archive.name}')
