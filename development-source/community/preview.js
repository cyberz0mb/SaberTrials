(() => {
  const q = s => document.querySelector(s), base = 'community-assets/';
  const page = 'https://cyberz0mb.github.io/SaberTrials/';
  for (const a of document.querySelectorAll('a[href^="https://github.com/cyberz0mb/SaberTrials"]')) {
    a.href = page; a.textContent = 'Saber Trials player website ↗';
  }
  const play = q('#play');
  const groups = [['Match', 'Find a server', 'Host a match', 'Solo match'], ['Competition', 'Ranked Play', 'Tournament'], ['Match library', 'Recordings', 'Game rules']];
  play.innerHTML = '<p class="eyebrow">Multiplayer</p><h1 tabindex="-1">Play</h1><div class="play-groups"></div><p class="note">These destinations open in the installed game.</p>';
  for (const [title,...items] of groups) {
    const section=document.createElement('div'), heading=document.createElement('h2'); heading.textContent=title;section.append(heading);
    for (const item of items) {const text=document.createElement('span');text.className='native-chip';text.textContent=item;section.append(text);}
    play.querySelector('.play-groups').append(section);
  }
  q('#profile').innerHTML = '<p class="eyebrow">Player profile</p><h1 tabindex="-1">Profile</h1><nav class="identity-tabs" aria-label="Profile sections"><button data-tab="id">Identity</button><button data-tab="card">Player card</button><button data-tab="appearance">Appearance</button></nav><div id="id" class="card identity-content"><div class="portrait-column"><img id="portrait" alt="Profile avatar"><label class="native-chip choose-image" for="portraitFile">Choose image</label><input class="sr" type="file" accept="image/png,image/jpeg,image/bmp" id="portraitFile"></div><div><label for="player">Display name</label><input id="player" maxlength="31" autocomplete="off"><label>Name emblem</label><div id="marks" class="mark-row"></div><label>Nameplate preview</label><div class="live-name"><img id="markPreview" alt=""><strong id="namePreview"></strong></div></div></div><div id="card" class="card identity-fields" hidden><label>Clan<input id="clan" maxlength="24"></label><label>Team name<input id="team" maxlength="24"></label><label>Country / region<select id="region"><option value="">No flag</option></select></label><label>Saber hand<select id="hand"><option>Right-handed</option><option>Left-handed</option></select></label><fieldset><legend>Preferred styles</legend><div id="styles" class="style-row"></div></fieldset></div><div id="appearance" class="card" hidden><h2>Appearance</h2><p class="note">The game opens your installed models, outfits, cosmetics and saber workbench here.</p><img class="native-screen" src="community-assets/appearance.png" alt="The in-game model browser with All, Base, and DLC filters"></div><div class="row profile-save"><button id="saveLocal" class="action">Save preview profile</button><span role="status" id="savedHere"></span></div><dialog id="cropDialog"><h2>Frame your avatar</h2><canvas id="cropView" width="320" height="320" tabindex="0" aria-label="Crop preview. Drag or use the arrow keys to reposition."></canvas><label>Zoom<input type="range" id="cropZoom" min="1" max="6" step=".05" value="1"></label><div class="row"><button id="cropCancel">Cancel</button><button id="cropUse" class="action">Use crop</button></div></dialog>';
  const marks=['','jedi','sith','droid','holocron','visor','starfighter'];
  const defaults={name:'Jedi',clan:'',team:'',region:'',hand:'Right-handed',badge:'',styles:[],avatar:''};
  let state={...defaults};try{Object.assign(state,JSON.parse(localStorage.getItem('st-profile-preview-v1')||'{}'));}catch{}
  const button=(host,label,action)=>{const b=document.createElement('button');b.type='button';b.setAttribute('aria-label',label);b.title=label;b.onclick=action;host.append(b);return b;};
  function refresh(){q('#portrait').src=state.avatar||base+'emblem.png';q('#namePreview').textContent=state.name||'Jedi';q('#markPreview').hidden=!state.badge;if(state.badge)q('#markPreview').src=base+state.badge+'.png';
    document.querySelectorAll('#marks button').forEach((b,i)=>b.setAttribute('aria-pressed',String(marks[i]===state.badge)));
    document.querySelectorAll('#styles button').forEach(b=>b.setAttribute('aria-pressed',String(state.styles.includes(b.title))));}
  for(const m of marks){const b=button(q('#marks'),m||'No emblem',()=>{state.badge=m;refresh();});
    if(m){const im=new Image();im.src=base+m+'.png';im.alt='';b.append(im);}else b.textContent='Off';}
  for(const s of ['Single','Dual','Staff']){const b=button(q('#styles'),s,()=>{state.styles=state.styles.includes(s)?state.styles.filter(x=>x!==s):[...state.styles,s];refresh();});
    const im=new Image();im.src=base+s.toLowerCase()+'.png';im.alt='';b.append(im,document.createTextNode(s));}
  for(const [id,prop] of [['player','name'],['clan','clan'],['team','team'],['hand','hand']]){q('#'+id).value=state[prop];q('#'+id).oninput=e=>{state[prop]=e.target.value;refresh();};}
  fetch(base+'regions.json').then(r=>r.json()).then(list=>{for(const [code,label] of list)q('#region').add(new Option(label,code));q('#region').value=state.region;});
  q('#region').onchange=e=>state.region=e.target.value;
  const tab=id=>{for(const key of ['id','card','appearance'])q('#'+key).hidden=key!==id;document.querySelectorAll('[data-tab]').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.tab===id)));q('.profile-save').hidden=id==='appearance';};
  document.querySelectorAll('[data-tab]').forEach(b=>b.onclick=()=>tab(b.dataset.tab));tab('id');refresh();
  q('#saveLocal').onclick=()=>{try{localStorage.setItem('st-profile-preview-v1',JSON.stringify(state));q('#savedHere').textContent='Saved on this device.';}catch{q('#savedHere').textContent='This browser could not save your profile.';}};
  let source=null,cx=.5,cy=.5,zoom=1,drag=null;const canvas=q('#cropView'),dialog=q('#cropDialog');
  function crop(){if(!source)return;const w=source.naturalWidth,h=source.naturalHeight,side=Math.min(w,h)/zoom;
    cx=Math.max(side/(2*w),Math.min(1-side/(2*w),cx));cy=Math.max(side/(2*h),Math.min(1-side/(2*h),cy));
    const ctx=canvas.getContext('2d');ctx.fillStyle='#06131a';ctx.fillRect(0,0,320,320);ctx.drawImage(source,cx*w-side/2,cy*h-side/2,side,side,0,0,320,320);}
  q('#portraitFile').onchange=async e=>{const file=e.target.files[0];if(!file)return;
    if(file.size>8*1024*1024){q('#savedHere').textContent='Choose an image smaller than 8 MB.';return;}
    const url=URL.createObjectURL(file);try{const im=new Image();im.src=url;await im.decode();source=im;cx=cy=.5;zoom=1;q('#cropZoom').value='1';dialog.showModal();crop();}catch{q('#savedHere').textContent='This image could not be opened.';}finally{URL.revokeObjectURL(url);e.target.value='';}};
  q('#cropZoom').oninput=e=>{zoom=Number(e.target.value);crop();};
  canvas.onpointerdown=e=>{drag=[e.clientX,e.clientY];canvas.setPointerCapture(e.pointerId);};
  canvas.onpointermove=e=>{if(!drag||!source)return;const r=canvas.getBoundingClientRect(),side=Math.min(source.naturalWidth,source.naturalHeight)/zoom;
    cx-=(e.clientX-drag[0])*side/(r.width*source.naturalWidth);cy-=(e.clientY-drag[1])*side/(r.height*source.naturalHeight);drag=[e.clientX,e.clientY];crop();};
  canvas.onpointerup=canvas.onpointercancel=()=>drag=null;
  canvas.onkeydown=e=>{if(!e.key.startsWith('Arrow'))return;e.preventDefault();cx+=(e.key==='ArrowRight'?.025:e.key==='ArrowLeft'?-.025:0)/zoom;cy+=(e.key==='ArrowDown'?.025:e.key==='ArrowUp'?-.025:0)/zoom;crop();};
  q('#cropUse').onclick=()=>{state.avatar=canvas.toDataURL('image/jpeg',.88);dialog.close();refresh();};q('#cropCancel').onclick=()=>dialog.close();dialog.onclose=()=>{source=null;drag=null;};
  if(typeof updateName==='function')window.updateName=()=>{};
  const composer=q('.composer');
  composer.onsubmit=e=>{e.preventDefault();const f=q('#draft'),t=f.value.trim();if(!t)return;const line=document.createElement('div'),author=document.createElement('strong');author.textContent=(state.name||'Jedi')+' ';line.append(author,document.createTextNode(t));q('#history').append(line);f.value='';};
})();
