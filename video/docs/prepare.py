"""Build Video page data from Rack metadata, tutorials, example patches and recordings."""
from pathlib import Path
import base64, hashlib, json, shutil, sys
from xml.etree import ElementTree


def panel_size(path):
 panel = ElementTree.parse(path).getroot()
 return int(panel.attrib['width']), int(panel.attrib['height'])


def prepare(config, *, site, project_root):
 root = project_root
 docs = root / 'docs'
 if str(docs) not in sys.path:
  sys.path.insert(0,str(docs))
 from navigation import add_navigation, check_navigation
 from composition_patch import load_composition
 captures = config.get('captureSource')
 if site:
  (site/'assets').mkdir(parents=True,exist_ok=True)
 d = Path(captures) if captures else docs/'captures'
 if not d.is_dir():
  raise FileNotFoundError(f'Missing Video captures directory: {d}')
 for path in [*d.iterdir(), *docs.glob('*/score.webm')]:
  if path.suffix.lower() in {'.png', '.webp', '.webm'}:
   with path.open('rb') as stream:
    if stream.read(80).startswith(b'version https://git-lfs.github.com/spec/'):
     raise ValueError(f'Unresolved Git LFS pointer: {path}. Run git lfs pull before building.')
 if not site:
  from video_compact import encode, START, LENGTH
 def uri(path,typ='image/png',lossless=False):
  data=path.read_bytes()
  if site:
   name=hashlib.sha256(data).hexdigest()[:24]+path.suffix.lower()
   asset=site/'assets'/name
   if not asset.exists():asset.write_bytes(data)
   return 'assets/'+name
  data,typ=encode(path,data,typ,lossless)
  return 'data:'+typ+';base64,'+base64.b64encode(data).decode()
 ex=json.loads((d/'examples.json').read_text(encoding='utf-8'))
 # The captured examples predate the shared Rack cable palette.
 palette=json.loads((root.parent/'shared/kit/docs/signal cult.vcvm').read_text(encoding='utf-8'))['data']
 AUDIO,PITCH,CV,TIMING,VIDEO,MASK,SDF,CHANNEL,VECTOR=palette['cableColors']
 def add_key(patch):
  modules=patch['modules']
  assert not any(m['id']==8200 or m['model']=='CableColourKey' for m in modules)
  x,y=min((m['pos'] for m in modules),key=lambda p:(p[1],p[0]))
  modules.append(dict(id=8200,plugin='Inklen-CableColourKey',model='CableColourKey',version='2.0.3',
                      pos=[x-4,y],params=[],data=dict(theme=palette['theme'],keyMappings=palette['keyMappings'],
                      cableColors=palette['cableColors'])))
 def cable_color(source,port,target,inlet):
  model=source['model']
  dest=target['model']
  if source['plugin']=='SignalCult':
   if model in ('VectorShape','VectorText','VectorSvg','VectorArray','VectorMerge','VectorSelect','VectorTransform','VectorStyle'):return VECTOR
   if model=='Ascend':return [VIDEO,MASK,CHANNEL,VECTOR][port]
   if model=='VectorScope' and port>=2:return CV
   if model=='Media' and port in (1,2,3):return AUDIO
   if model=='LumaProbe':return (CV,AUDIO,TIMING)[port]
   if (dest,inlet) in (('Blend',2),('Feedback',6),('DistanceTransform',0)) or (dest=='BlendPlus' and inlet in range(1,16,2)):return MASK
   if (model in ('DistanceField','SdfBoolean','VectorRender') and port==3) or (model=='DistanceTransform' and port==0) or (dest=='SdfBoolean' and inlet<4):return SDF
   if model=='ChannelSplit' or (dest in ('ChannelJoin','ColorSynth') and inlet<4):return CHANNEL
   if model=='Key' or (model in ('DistanceField','SdfBoolean') and port==0) or (model in ('Fractal','DistanceField3D','DistanceTransform') and port==3) or (model=='VectorRender' and port==1):return MASK
   return VIDEO
  if model=='8vert':
   if dest=='Merge':return PITCH
   return CV if dest=='LumaDrive' else AUDIO
  if model=='LFO':return CV
  raise ValueError(f'No cable color for {model} output {port}')
 for slug,patch in ex.items():
  nodes={m['id']:m for m in patch['modules']}
  for c in patch['cables']:
   c['color']=cable_color(nodes[c['outputModuleId']],c['outputId'],nodes[c['inputModuleId']],c['inputId'])
  add_key(patch)
  add_navigation(patch,slug)
 volume=docs/'volume'
 for patch in volume.glob('*.vcv'):
  ex[patch.stem]=json.loads(patch.read_text(encoding='utf-8'))
 meta=json.loads((root/'plugin.json').read_text(encoding='utf-8'))
 meta['version']=json.loads((root.parent/'plugin.json').read_text('utf-8'))['version']
 for patch in ex.values():
  for module in patch['modules']:
   if module['plugin']=='SignalCult': module['version']=meta['version']
 mods={m['slug']:m['name'] for m in meta['modules']}
 db={}
 for line in (docs/'chapters.txt').read_text(encoding='utf-8').splitlines():
  if not line:continue
  if line.startswith('#'):category=line[1:];continue
  if line.startswith('@'):
   key,lead=line[1:].split('|')
   chapter_dir=next((base for base in (docs/'media',volume) if (base/(key+'.txt')).is_file()),d)
   rows=(chapter_dir/(key+'.txt')).read_text(encoding='utf-8').splitlines()
   width,x,y,z=map(float,rows[0].split())
   panel,alternate=[docs/'panels'/f'{key}-{theme}.svg' for theme in ('light','dark')]
   x=y=0
   z=2
   pw,ph=int(width*z),380*z
   for image in (panel,alternate):
    assert panel_size(image)==(pw,ph),image
   c={}
   for r in rows[1:]:
    kind,n,px,py,name,*values=r.split('\t')
    c[kind+n]=[float(px),float(py),name,*values]
   result=chapter_dir/(key+'-out.png')
   m=db[key]=dict(name=mods[key],group=category,lead=lead,pins=[],ref=c,size=[width,x,y,z,pw,ph],patch=ex[key],output=uri(result) if result.exists() else '')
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
   if slug=='LumaProbe' and key=='I3':cv['P2']=key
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
 visual=docs/'visual'
 def preview(name):
  return uri(visual/(name+'.webp'),'image/webp')
 def choices(slug,param,count):
  names=db[slug]['ref'][param][7:]
  assert len(names)==count,(slug,param,names)
  return names
 db['Pattern']['gallery']=[dict(name=name,images=[preview(f'pattern{i}')])
                            for i,name in enumerate(choices('Pattern','P0',3))]
 assert choices('DistanceField','P23',8)==choices('SdfBoolean','P23',8)
 solid=db['DistanceField3D']
 solid['operations']=[dict(name=name,src=preview(f'op{i}'))
                      for i,name in enumerate(choices('DistanceField3D','P56',7))]
 solid['box']=preview('box')
 for slug in ('Fractal','DistanceField3D'):
  db[slug]['palettes']=[dict(name=name,src=preview(f'{slug}-palette{i}'))
                        for i,name in enumerate(choices(slug,'P54',5))]
  paths=choices(slug,'P53',5 if slug=='Fractal' else 4)
  db[slug]['paths']=[dict(name=name,poster=preview(f'{slug}-path{i}'),
                           src=uri(visual/f'{slug}-path{i}.webm','video/webm'))
                      for i,name in enumerate(paths[:4])]
 assert choices('Fractal','P54',5)==choices('DistanceField3D','P54',5)
 assert choices('Fractal','P53',5)[:4]==choices('DistanceField3D','P53',4)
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
 # Keep the lock example tied to the same factory settings as the previews.
 presets=json.loads((root/'res/crt-sim/presets.json').read_text(encoding='utf-8'))
 crt=db['CrtSim']
 crt['lockExamples']=[]
 for title in ('Studio / PVM','PC VGA / 1998'):
  look=next(p for p in presets if p['name']==title)
  assert any(name==title for name,_ in crt['looks'])
  assert look['params']['tubeEnabled'] and look['maskType'] in (0,6)
  crt['lockExamples'].append(dict(name=title,mask=look['maskType'],pitch=look['params']['pitch'],lines=look['params']['lines']))
 assert crt['lockExamples'][0]['mask']!=crt['lockExamples'][1]['mask']
 # Live endpoints use dedicated instructions. Preserve the raw Tape Loop JSON tokens.
 streams={}
 for key,width in [('VideoSend',180),('VideoReceive',180),('Splice',210),('Plate',120),('Mesh',540),('MeshCV',180),
                   ('ShaderRite',360),('ShaderRiteCV',240),('ShaderRiteAudio',180),
                   ('Scenes',300),('ScenesPlus',180),('ScenesPlus16',360),
                   ('Ascend',405),('VectorText',360),('TextCue',180),('VectorShape',180),('VectorSvg',240),('VectorArray',180),('VectorMerge',180),
                   ('VectorSelect',180),('VectorTransform',180),('VectorStyle',180),('VectorRender',240),('Scan',360),('AS-01',360),('VectorMotion',180),('SdfToVec',180),
                   ('TileSampler',360),('VideoQuantizer',210),('ReactionDiffusion',360),('FlowField',360),('Relief',360),('Islands',360)]:
  panels=[docs/'panels'/f'{key}-{theme}.svg' for theme in ('light','dark')]
  for panel in panels:
   assert panel_size(panel)==(width*2,760),panel
  pins=[]
  for line in (docs/'live'/f'{key}.txt').read_text(encoding='utf-8').splitlines():
   point,title,body=line.split('|')
   x,y=map(int,point.split(','))
   assert 0<x<width and 0<y<380,(key,point)
   pins.append([x,y,title,body])
  streams[key]=dict(name=mods[key],pins=pins,size=[width,0,0,2,width*2,760],
                    )
 for slug,examples in {
  'Ascend':['Classic','Neon','Ribbon','Comet','Embers','Crystal','Rain','Radial'],
  'ReactionDiffusion':['Labyrinth','Turbulent ribbons','Coral','Branches','Spots','Thick walls','Islands'],
  'FlowField':['Vortex','Contour'],
  'Islands':['ID','Random','Color','Size','Center','UV','Gradient','Edge'],
  'Relief':['Lit surface','Normal map','Diffuse','Specular','Shade']
 }.items():
  streams[slug]['examples']=[[title,uri(docs/'live'/f'{slug}-{title}.png')] for title in examples]
 streams['Scenes']['preview']=uri(docs/'live'/'Scenes-Preview.png')
 streams['Scenes']['mixPreview']=uri(docs/'live'/'Scenes-Blend.png',lossless=True)
 assert set(db).isdisjoint(streams) and set(db)|set(streams)==set(mods)
 # Keep the custom panel tours in the same chapter sequence as the captured examples.
 chapters=list(db)
 for after,group,slugs in [
  ('FormatMaster','Project & playback',['Scenes','ScenesPlus','ScenesPlus16']),
  ('SdfBoolean','Masks & distance',['Islands']),
  ('Noise','Generators',['ReactionDiffusion','FlowField']),
  ('Scatter','Spatial',['TileSampler']),
  ('Pixelate','Processing',['VideoQuantizer','Relief']),
  ('GridRot','Live video',['VideoSend','VideoReceive','Splice']),
  ('Splice','Organization',['Plate']),
  ('Plate','Vector',['VectorText','TextCue','VectorShape','VectorSvg','VectorArray','VectorMerge','VectorSelect','VectorTransform','VectorStyle','VectorMotion','SdfToVec','VectorRender','Scan','AS-01','Ascend']),
  ('Ascend','3D',['Mesh','MeshCV']),
  ('MeshCV','Shaders',['ShaderRite','ShaderRiteCV','ShaderRiteAudio'])
 ]:
  index=chapters.index(after)+1
  chapters[index:index]=slugs
  for slug in slugs:
   streams[slug]['group']=group
 assert len(chapters)==len(mods) and set(chapters)==set(mods)
 for module in meta['modules']:
  if module.get('manualUrl') != meta['manualUrl']+'#'+module['slug']:
   raise ValueError('Incorrect manual link for '+module['slug'])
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
 if 'GNU GENERAL PUBLIC LICENSE' not in (root/'LICENSE').read_text('utf8'):
  raise ValueError('Missing GPL text')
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
 for slug,file in [('LumaProbe','ScanRow'),('LumaDrive','RasterOut')]:
  db[slug]['demoPoster']=uri(docs/'scope'/(file+'.png'))
 def musicVideo(folder,title,youtube):
  directory=docs/folder
  return dict(patch=load_composition(directory/(title+'.vcv')),
              youtube=youtube,start=0 if site else START[folder],trailer=0 if site else LENGTH,
              clip=uri(directory/'score.webm','video/webm'),
              parts=[uri(directory/f'part{i}.jpg','image/jpeg') for i in range(1,9)])
 score=musicVideo('vespers','Blacker Vespers','p4tpD6cu3o8')
 pressure=musicVideo('druckkammer','Druckkammer','Yor1v_KSNAs')
 lab=musicVideo('labyrinth','The Architecture of Silence','JnArLdIyt3c')
 for patch in [*ex.values(),drumPatch,score['patch'],pressure['patch'],lab['patch']]+[lessons[k]['patch'] for k in ('Bloom','Orbit','Ghost','Tiles')]:
  check_public_patch(patch)
 lab['trace']=json.loads((docs/'labyrinth'/'trace.json').read_text(encoding='utf-8'))
 assert len(lab['trace'])==3638 and all(len(row)==9 for row in lab['trace'])
 kit=root/'../shared'/'kit'

 config['assets']={f'{key}-{theme}':f'panels/{key}-{theme}.svg'
                   for key in chapters for theme in ('light','dark')}
 # The standard Plate panel is 16:9. The playback area is 104 Rack units wide.
 states = []
 for mode, label, width, height in [
     ('wide','16:9',1280,720), ('classic','4:3',960,720), ('square','1:1',720,720),
     ('tall','3:4',720,960), ('portrait','9:16',720,1280), ('label','No input',0,0)]:
  states.append(dict(id=mode,label=label,width=width,height=height))
  # Use the same vector face in the index, tour and zoom dialog.
  panel='Plate' if mode=='wide' else f'Plate-{mode}'
  for theme in ('light','dark'):
   key=f'{panel}-{theme}'
   config['assets'][key]='panels/'+key+'.svg'
  if width:
   # Only the Pattern display is needed from the Rack still, identical in both themes.
   config['assets']['Plate-still-'+mode]=f'live/{panel}-dark.png'
   config['assets']['Plate-clip-'+mode]='live/Plate-'+mode+'.webm'
 streams['Plate']['states']=states
 scan=json.loads((root/'VEC and DIST - Scan.vcv').read_bytes())
 check_public_patch(scan)
 streams['Scan']['patch']=scan
 for slug,file in [('AS-01', 'Petal Voice - AS-01.vcv'), ('VectorMotion', 'Petal Voice - Vector Motion.vcv'), ('SdfToVec', 'Five Islands - Morph All.vcv')]:
  demo=json.loads((root/file).read_bytes())
  check_public_patch(demo)
  streams[slug]['patch']=demo
 def js(value):
  return json.dumps(value,ensure_ascii=False).replace('</','<\\/')
 data={
  'PRESSURE':js(pressure), 'SCORE':js(score), 'SCOPE':js(scope),
  'TUTORIALS':js(tutorials), 'TUTORIALIMAGES':js(tutorialImages),
  'WORKSHOP':js(lessons), 'SOURCE':source, 'DATA':js(db),
  'INTRO':uri(docs/'cables/intro.png',lossless=True),
  'ANALOG_SCOPE':uri(docs/'cables/analog-scope.png',lossless=True),
  'ANALOG_COMPARISON':uri(docs/'cables/analog-comparison.png',lossless=True),
  'CABLE_MARKERS_DARK':uri(docs/'cables/markers-comparison-dark.png',lossless=True),
  'CABLE_MARKERS_LIGHT':uri(docs/'cables/markers-comparison-light.png',lossless=True),
  'DIGITAL_CABLES_DARK':uri(docs/'cables/digital-comparison-dark.png',lossless=True),
  'DIGITAL_CABLES_LIGHT':uri(docs/'cables/digital-comparison-light.png',lossless=True),
  'INTERNAL':meta['version'], 'CV':uri(d/'cv.png',lossless=True),
  'CHAPTERS':js(chapters), 'STREAMS':js(streams),
  'PALETTE':'data:application/json;base64,'+base64.b64encode((kit/'docs'/'signal cult.vcvm').read_bytes()).decode(),
  'LABSCRIPT':(docs/'labyrinth'/'tutorial.js').read_text(encoding='utf-8'),
  'LABDATA':js(lab), 'PREVIEW_FPS':'24' if site else '15',
 }
 lesson_controls={}
 for key,title in [('TRACKPICTURE','Track to Picture'),('PICTURETRACK','Picture to Track'),('SCENEMIX','Blend Plus')]:
  raw=(root.parent/'docs'/'scenes'/f'Scenes - {title}.vcv').read_bytes()
  check_public_patch(json.loads(raw))
  data[key]=base64.b64encode(raw).decode('ascii')
 for key,path in [('TAPE',docs/'Tape Loop.vcv'),('TIDAL',root/'Tidal Memory.vcv'),
                  ('MOLTEN',root/'Molten Tide.vcv'),('CELLULAR',root/'Cellular Current.vcv'),
                  ('QUARTER',root/'Quarter Turn.vcv')]:
  raw=path.read_bytes()
  patch=json.loads(raw)
  check_public_patch(patch)
  data[key]=base64.b64encode(raw).decode('ascii')
  if key=='TAPE':
   continue
  controls=lesson_controls[key.lower()]={}
  for module in patch['modules']:
   model=module['model']
   if model=='ColorRamp':
    controls['palette']=module['data']['stops']
   elif model in ('ReactionDiffusion','VideoQuantizer','TileSampler','TimeField','Relief','FlowField'):
    params={str(p['id']):p['value'] for p in module['params']}
    if model=='FlowField':
     model={0:'Vortex',6:'Contour'}[params['0']]
    controls[model]=params
 data['LESSONCONTROLS']=js(lesson_controls)
 if 'exportExamples' in config:
  for key,m in db.items():
   (config['exportExamples']/(m['name']+'.vcv')).write_bytes(json.dumps(ex[key],indent=2).encode('utf8'))
 # The optional positional input imports a Rack capture session after validation.
 # Normal manual builds only read the tracked sources.
 if captures and d.resolve() != (docs/'captures').resolve():
  target = docs/'captures'
  target.mkdir(exist_ok=True)
  names = {'factory.tsv', 'examples.json', 'tfpatch.png', 'cv.png', 'intro.png',
           'FormatMasterRed.png', 'RecorderTake.png', 'fieldon.png', 'fieldoff.png',
           'rect16.png', 'voronoi.png', 'TimeFieldDemo.webm', 'FilterDemo.webm', 'CompositeDemo.webm'}
  names.update(f'transfer{i}.png' for i in range(12))
  names.update(k+e for k in db for e in ('.png', '.txt', '-out.png'))
  for pattern in ('demo-*.png', 'demo-*.webm', 'fb*.png', 'operation*.png', 'tfstage*.png',
                  'look*.webp', 'gallery*.png'):
   names.update(p.name for p in d.glob(pattern))
  for name in sorted(names):
   src, dest = d/name, target/name
   if src.is_file() and (not dest.exists() or src.read_bytes() != dest.read_bytes()):
    shutil.copyfile(src, dest)
 return data
