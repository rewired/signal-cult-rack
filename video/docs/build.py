import os
if os.getenv("GITHUB_ACTIONS"):
    raise SystemExit("Build manuals locally with tools/local_manuals.py")
from pathlib import Path
import argparse,subprocess,hashlib,json,shutil
root=Path(__file__).resolve().parents[1]
docs=root/'docs'
import tempfile
parser=argparse.ArgumentParser()
parser.add_argument('captures',nargs='?',type=Path,help='Import a Rack capture session into docs/captures after validation')
parser.add_argument('--site',type=Path,help='Build a web manual with separate media in a new directory')
parser.add_argument('--preview',type=Path,help='Build just the offline HTML for a local development plugin')
args=parser.parse_args()
if args.preview and args.site:parser.error('Choose either --preview or --site')
import sys
kit=root/'../shared'/'kit'
brand=kit/'assets'/'brand'
sys.path.insert(0,str(kit/'docs'))
import build_manual
from reproducible_zip import ReleaseZip

meta=json.loads((root/'plugin.json').read_text('utf-8'))
meta['version']=json.loads((root.parent/'plugin.json').read_text('utf-8'))['version']
config=json.loads((docs/'manual.json').read_text('utf-8'))
config['captureSource']=args.captures
if not args.site and not args.preview:
 examples=tempfile.TemporaryDirectory()
 config['exportExamples']=Path(examples.name)
if args.site:
 args.site.mkdir(parents=True,exist_ok=True)
 (args.site/'.nojekyll').touch()
mode='site' if args.site else 'offline'
html=build_manual.render_manual(config,docs,root,
 json.loads((kit/'docs/products.json').read_text('utf-8')),not args.site,
 args.site,mode,False,root/'build/manual-cache')
output=args.site/'index.html' if args.site else (args.preview or root/'Signal Cult - Visual Manual.html')
assert b'@@' not in html
output.write_bytes(html)
print(f"{len(meta['modules'])} modules · {output}")

def sha256(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b''):
            digest.update(chunk)
    return digest.hexdigest()

if not args.site and not args.preview:
 tape=docs/'Tape Loop.vcv'
 tidal=root/'Tidal Memory.vcv'
 molten=root/'Molten Tide.vcv'
 current=root/'Cellular Current.vcv'
 quarter=root/'Quarter Turn.vcv'
 drumFile=docs/'Drum Visuals-Audio.vcv'
 workshop=docs/'sdf'
 version=meta['version']
 release=root/'release'/f'v{version}'
 release.mkdir(parents=True,exist_ok=True)
 prefix=f'SignalCultVideo-{version}'
 with tempfile.TemporaryDirectory(dir=release) as folder:
  stage=Path(folder)
  archive=stage/f'{prefix}-Patches.zip'
  manual=stage/f'{prefix}-Manual.html'
  shutil.copyfile(output,manual)
  with ReleaseZip(archive,compresslevel=2) as z:
   z.write(output,output.name)
   z.write(docs/'START HERE.txt','START HERE.txt')
   for item in [root/'LICENSE',root/'NOTICES.md',*sorted((root/'licenses').glob('*.txt'),key=Path.as_posix)]:
    z.write(item,item.relative_to(root))
   z.write(brand/'Signal-Cult.txt','licenses/Signal-Cult.txt')
   for demo in (
    'Analog Returns - Five Signals + VCF',
    'Analog Returns - Five Signals',
    'Filter Light - RGB Ring',
    'Filter Light - RGB Tides',
    'Filter Light - RGB',
    'Five Islands - Morph All',
    'HP LP Matrix - RGB Tides',
    'Petal Voice - AS-01',
    'Petal Voice - SC-01',
    'Petal Voice - Vector Motion',
    'Three Islands - Round Trip',
    'Three Islands - Scan',
    'VEC and DIST - Analog Returns',
    'VEC and DIST - Scan',
    'VEC and DIST - Scope',
   ):
    for suffix in ('.vcv','.md'):
     item=root/(demo+suffix)
     if item.exists() or suffix=='.vcv':
      z.write(item,item.name)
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
   z.write(kit/'docs'/'classic'/'signal cult.vcvm','classic/signal cult.vcvm')
   scenes=root.parent/'docs'/'scenes'
   for path in [scenes/'TUTORIAL.md',*sorted(scenes.glob('Scenes - *.vcv'),key=Path.as_posix)]:
    z.write(path,'Scenes/'+path.name)
   z.write(docs/'labyrinth'/'The Architecture of Silence.vcv','The Architecture of Silence.vcv')
   z.write(docs/'druckkammer'/'Druckkammer.vcv','Druckkammer.vcv')
   z.write(docs/'vespers'/'Blacker Vespers.vcv','Blacker Vespers.vcv')
   for path in sorted(workshop.glob('*.vcv'),key=Path.as_posix)+[workshop/'Ghost.svg']:
    z.write(path,'SDF Workshop/'+path.name)
   for path in sorted(Path(examples.name).glob('*.vcv'),key=Path.as_posix):
    z.write(path,path.name)
   patch_count=sum(n.endswith('.vcv') for n in z.namelist())
  subprocess.run([sys.executable,str(kit/"check_licenses.py"),str(archive)],cwd=root,check=True)
  files=[archive,manual,*release.glob('*.vcvplugin')]
  sums=stage/'SHA256SUMS.txt'
  sums.write_text(''.join(f'{sha256(f)}  {f.name}\n'
                          for f in sorted(files,key=lambda p:p.name)),encoding='ascii')
  for path in (archive,manual,sums):
   path.replace(release/path.name)
  # Keep the existing local download name for the manual workflow.
  shutil.copyfile(release/archive.name,root/'Signal Cult - Example Patches.zip')
 print(f'{patch_count} example patches · {release/archive.name}')
