const downloads=document.querySelector('#combined');
document.querySelectorAll('a[href="#combined"]').forEach(a=>a.addEventListener('click',e=>{
  e.preventDefault();
  downloads.showModal();
}));
// Highlight only unambiguous desktop builds. Keep all four choices accessible.
const packages=[...downloads.querySelectorAll('[data-build]')];
const folder=downloads.querySelector('#plugin-folder');
function showFolder(a){folder.textContent='plugins-'+a.dataset.build}
for(const a of packages){
  a.addEventListener('focus',()=>showFolder(a));
  a.addEventListener('click',()=>showFolder(a));
}
async function matchPlatform(){
  const hints=navigator.userAgentData;
  if(hints?.mobile||/Android|iPhone|iPad|CrOS/.test(navigator.userAgent))return;
  const platform=hints?.platform||navigator.platform;
  const os=/Win/.test(platform)?'win':/mac/i.test(platform)?'mac':/Linux/.test(platform)?'lin':'';
  if(!os||os==='mac'&&navigator.maxTouchPoints>1)return;
  let arch='';
  if(hints?.getHighEntropyValues){
    const cpu=await hints.getHighEntropyValues(['architecture','bitness']);
    if(cpu.bitness==='64')arch=({arm:'arm64',x86:'x64'})[cpu.architecture];
  }else if(os!=='mac'&&/x86_64|Win64|x64/.test(navigator.userAgent))arch='x64';
  return packages.find(a=>a.dataset.build===os+'-'+arch);
}
const detectPlatform=downloads.querySelector('#detect-platform');
const platformResult=downloads.querySelector('#platform-result');
const folderPlaceholder=folder.textContent;
let detectionId=0;
function resetPlatform(){
  detectionId++;
  detectPlatform.disabled=false;
  platformResult.textContent='';
  folder.textContent=folderPlaceholder;
  for(const a of packages)a.classList.remove('suggested');
}
downloads.addEventListener('close',resetPlatform);
detectPlatform.addEventListener('click',async()=>{
  resetPlatform();
  const id=detectionId;
  detectPlatform.disabled=true;
  platformResult.textContent='Checking your platform…';
  const match=await matchPlatform().catch(()=>null);
  if(id!==detectionId||!downloads.open)return;
  detectPlatform.disabled=false;
  if(!match){
    platformResult.textContent='No reliable match. Choose the build for your copy of Rack below.';
    return;
  }
  match.classList.add('suggested');
  platformResult.textContent='Suggested build: '+match.textContent.replace(' ↓','')+'.';
  if(!packages.includes(document.activeElement))showFolder(match);
});
function openDownload(){
  if(location.hash==='#combined'&&!downloads.open)downloads.showModal();
}
openDownload();
addEventListener('hashchange',openDownload);

downloads.addEventListener('click',event=>{
  if(event.target!==downloads)return;
  const r=downloads.getBoundingClientRect();
  if(event.clientX<r.left||event.clientX>r.right||event.clientY<r.top||event.clientY>r.bottom)downloads.close();
});
