/*
 * FR : la page web de L88-WiFiConfig. Elle est dans un .h et non dans le
 *      .ino : l'outil qui prépare les .ino (prototypes des fonctions) lit
 *      les « function ... » du JavaScript comme du C++ et casse la
 *      compilation.
 * EN : the web page of L88-WiFiConfig. It is in a .h, not in the .ino: the
 *      tool that prepares the .ino files (function prototypes) reads the
 *      "function ..." of the JavaScript as C++ and breaks the build.
 */
#ifndef L88_WIFICONFIG_PAGE_H
#define L88_WIFICONFIG_PAGE_H

#include <Arduino.h>

static const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Link S88 · réglages</title>
<style>
:root{--bg:#0f1720;--panel:#17222e;--panel2:#1d2b39;--ink:#e8f0f6;--muted:#8fa3b5;--line:#2a3b4c;
 --brand:#2bb3d9;--on:#22e36b;--onglow:rgba(34,227,107,.55);--bad:#ff5a4f;--badbg:rgba(255,90,79,.14)}
*{box-sizing:border-box}
body{margin:0;background:radial-gradient(1200px 600px at 10% -10%,#1b3242 0,transparent 60%),var(--bg);color:var(--ink);
 font:15px/1.45 system-ui,-apple-system,"Segoe UI",sans-serif;min-height:100vh}
.shell{max-width:1000px;margin:auto;padding:16px 16px 40px}
header{display:flex;align-items:center;gap:16px;padding:18px 22px;border-radius:18px;
 background:linear-gradient(120deg,#123446,#0f5a6e 55%,#0d7a6a);box-shadow:0 10px 30px rgba(0,0,0,.35)}
header .dot{width:14px;height:14px;border-radius:50%;background:#556;flex:none}
header .dot.live{background:var(--on);box-shadow:0 0 0 4px rgba(34,227,107,.2),0 0 18px var(--onglow);animation:pulse 2s infinite}
@keyframes pulse{50%{box-shadow:0 0 0 7px rgba(34,227,107,.08),0 0 26px var(--onglow)}}
header h1{margin:0;font-size:1.6rem;letter-spacing:.3px}header p{margin:2px 0 0;color:#bfe3ea;font-size:.92rem}
.card{background:linear-gradient(180deg,var(--panel2),var(--panel));border:1px solid var(--line);border-radius:16px;
 padding:18px 20px;margin-top:16px;box-shadow:0 6px 20px rgba(0,0,0,.25)}
.card h2{margin:0 0 6px;font-size:1.05rem;text-transform:uppercase;letter-spacing:1.2px;color:var(--brand)}
.hint{color:var(--muted);margin:0 0 12px;font-size:.9rem}
table{width:100%;border-collapse:collapse}td,th{text-align:left;padding:9px 6px;border-bottom:1px solid var(--line);vertical-align:middle}
th{color:var(--muted);font-weight:600;font-size:.8rem;text-transform:uppercase;letter-spacing:.8px}
td small{display:block;color:var(--muted);font-size:.8rem}
input,select{font:inherit;padding:6px 9px;border:1px solid var(--line);border-radius:9px;width:120px;background:#0f1923;color:var(--ink)}
input:focus,select:focus{outline:none;border-color:var(--brand);box-shadow:0 0 0 3px rgba(43,179,217,.25)}
button{font:inherit;background:linear-gradient(180deg,#34c3ea,#1a93b8);color:#04141c;border:0;border-radius:999px;
 padding:6px 16px;font-weight:700;cursor:pointer;transition:transform .1s,filter .1s}
button:hover{filter:brightness(1.12)}button:active{transform:scale(.96)}button:disabled{opacity:.5}
.ok{color:var(--on);font-weight:700}.err{color:var(--bad);font-weight:700}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(56px,1fr));gap:8px;margin:8px 0 16px}
.c{border:1px solid var(--line);border-radius:10px;text-align:center;padding:9px 0;font-size:.85rem;color:var(--muted);
 background:#111c26;font-variant-numeric:tabular-nums;transition:background .15s,box-shadow .15s,color .15s,transform .15s}
.c.on{background:var(--on);border-color:#7dffad;color:#03210f;font-weight:800;transform:translateY(-1px);
 box-shadow:0 0 0 2px rgba(34,227,107,.25),0 0 16px var(--onglow),0 0 34px rgba(34,227,107,.25)}
.grp{font-weight:700;margin-top:8px;color:var(--ink);font-size:.9rem}
.log{font-family:ui-monospace,Menlo,monospace;font-size:.84rem;max-height:260px;overflow:auto;color:#c7d6e2}
.log .occ{color:var(--on);font-weight:700}.log .free{color:var(--muted)}
.badge{display:inline-block;padding:2px 10px;border-radius:999px;font-size:.8rem;font-weight:700;
 background:rgba(34,227,107,.16);color:var(--on)}
.badge.off{background:var(--badbg);color:var(--bad)}
</style></head><body><div class="shell">
<header><span class="dot" id="dot"></span><div><h1 id="title">Link S88</h1><p id="ident">recherche du L88…</p></div></header>

<div class="card"><h2>Réglages</h2>
<p class="hint">Construits à partir des descriptions que le L88 envoie lui-même (commande 0x1D). Le L88 répond « accepté » ou « refusé » et garde ses réglages après une coupure.</p>
<table><thead><tr><th>Canal</th><th>Réglage</th><th>Valeur</th><th></th><th></th></tr></thead><tbody id="rows"></tbody></table>
<p style="margin-top:12px"><button id="reload">Relire le L88</button> <span id="rmsg"></span></p></div>

<div class="card"><h2>Contacts</h2>
<p class="hint">Entrées du L88 : 1 à 16. Bus 1 : à partir de 1001, bus 2 : 2001, bus 3 : 3001 (16 contacts par module). Vert : occupé.</p>
<div id="contacts"></div></div>

<div class="card"><h2>Derniers événements S88</h2><div class="log" id="log">aucun</div></div>
<p class="hint" style="margin-top:16px">Page servie par l'ESP32 lui-même : aucune connexion Internet n'est nécessaire.</p>
</div>
<script>
const $=id=>document.getElementById(id);
const FR={"Auswertung 1 - 16":"Mode des entrées 1 à 16","Einzeln":"individuelles","Tastaturmatrix":"matrice de clavier",
"Länge Bus 1 (RJ45-1)":"Modules sur le bus 1 (RJ45-1)","Länge Bus 2 (RJ45-2)":"Modules sur le bus 2 (RJ45-2)",
"Länge Bus 3 (6-Polig)":"Modules sur le bus 3 (6 broches)","Zykluszeit Bus 1 (RJ45-1)":"Cycle de lecture du bus 1",
"Zykluszeit Bus 2 (RJ45-2)":"Cycle de lecture du bus 2","Zykluszeit Bus 3 (6-Polig)":"Cycle de lecture du bus 3",
"Bitzeit S88":"Durée d'un bit S88","Zykluszeit 1 - 16":"Cycle de lecture des entrées 1 à 16",
"Zykluszeit Tastatur":"Cycle de lecture du clavier","Spalten Tastatur":"Colonnes du clavier","Zeilen Tastatur":"Lignes du clavier"};
const fr=s=>FR[s]||s;
let shown='';
function rows(chs){
  const key=JSON.stringify(chs);if(key===shown)return;shown=key; // ne pas effacer pendant la saisie
  $('rows').innerHTML=chs.map(c=>{
    let input;
    if(c.type===1)input='<select id="v'+c.n+'">'+c.choices.map((x,i)=>'<option value="'+i+'"'+(i===c.value?' selected':'')+'>'+fr(x)+'</option>').join('')+'</select>';
    else input='<input id="v'+c.n+'" type="number" min="'+c.low+'" max="'+c.high+'" value="'+c.value+'"> '+(c.unit||'');
    const range=c.type===2?(c.low+' à '+c.high+(c.unit?' '+c.unit:'')):'';
    return '<tr><td>'+c.n+'</td><td>'+fr(c.label)+'<small>'+c.label+(range?' · '+range:'')+'</small></td><td>'+input+
      '</td><td><button onclick="setCh('+c.n+')">Appliquer</button></td><td id="m'+c.n+'"></td></tr>';
  }).join('');
}
function contacts(list){
  const groups={};
  list.forEach(c=>{const g=c.n<=16?'Entrées du L88':('Bus '+Math.floor(c.n/1000)+', module '+(Math.floor((c.n%1000-1)/16)+1));
    (groups[g]=groups[g]||[]).push(c);});
  const names=Object.keys(groups).sort((a,b)=>Math.min(...groups[a].map(c=>c.n))-Math.min(...groups[b].map(c=>c.n))); // entrées du L88 d'abord
  $('contacts').innerHTML=names.length?names.map(g=>'<div class="grp">'+g+'</div><div class="grid">'+
    groups[g].sort((a,b)=>a.n-b.n).map(c=>'<div class="c'+(c.s?' on':'')+'">'+c.n+'</div>').join('')+'</div>').join('')
    :'<p class="hint">Aucun contact vu pour l\'instant : fermez-en un.</p>';
}
async function state(){
  try{
    const s=await (await fetch('/api/state')).json();
    const l=s.l88;
    $('title').textContent=l.name||'Link S88';
    $('ident').innerHTML=l.present?('<span class="badge">présent</span> UID '+l.uid+' · version '+l.version+
      (l.article?' · article '+l.article+' · n° de série '+l.serial:'')+' · identifiant '+l.id+(l.described?'':' · lecture des réglages…')):'<span class="badge off">absent</span> recherche du L88…';
    $('dot').className='dot'+(l.present?' live':'');
    rows(s.channels);contacts(s.contacts);
    $('log').innerHTML=s.events.length?s.events.map(e=>'il y a '+e.ago+' s · contact '+e.n+' : '+(e.s?'<span class="occ">occupé</span>':'<span class="free">libre</span>')+
      (e.d!==65535?' (état précédent : '+(e.d/100).toFixed(2)+' s)':'')).join('<br>'):'aucun';
  }catch(e){}
}
async function setCh(n){
  const v=$('v'+n).value;$('m'+n).textContent='…';$('m'+n).className='';
  try{
    const r=await (await fetch('/api/set',{method:'POST',body:new URLSearchParams({channel:n,value:v})})).json();
    if(!r.sent){$('m'+n).textContent=r.error||'refusé';$('m'+n).className='err';return;}
    // la réponse du L88 arrive en quelques dizaines de ms : on la guette 3 s au plus
    for(let i=0;i<15;i++){
      await new Promise(ok=>setTimeout(ok,200));
      const s=await (await fetch('/api/state')).json();
      const c=s.channels.find(x=>x.n===n);
      if(c&&c.result>=0){$('m'+n).textContent=c.result?'accepté':'refusé';$('m'+n).className=c.result?'ok':'err';shown='';state();return;}
    }
    $('m'+n).textContent='pas de réponse';$('m'+n).className='err';
  }catch(e){$('m'+n).textContent='pas de réponse';$('m'+n).className='err';}
}
$('reload').onclick=async()=>{$('rmsg').textContent='lecture… (quelques secondes)';await fetch('/api/reload',{method:'POST'});shown='';setTimeout(()=>{$('rmsg').textContent='';},4000);};
state();setInterval(state,1000);
</script></body></html>)HTML";

#endif
