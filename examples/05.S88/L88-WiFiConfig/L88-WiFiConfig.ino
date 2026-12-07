/*********************************************************************
 * Railuino - Hacking your Märklin
 *
 * Copyright (C) 2026 christophe bobille
 *
 * This example is free software; you can redistribute it and/or
 * modify it under the terms of the Creative Commons Zero License,
 * version 1.0, as published by the Creative Commons Organisation.
 * This effectively puts the file into the public domain.
 *
 * This example is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * LICENSE file for more details.
 */

/*
 * FR — L88-WiFiConfig : régler un Link S88 depuis le navigateur (ESP32)
 *
 * L'ESP32 trouve le Link S88 (Märklin L88, 60883) sur le bus CAN, le
 * réveille s'il dort, lit la description de ses réglages (classe LinkS88)
 * et sert une page web, construite à partir de ces descriptions :
 *   - chaque réglage (modules par bus, cycles, durée d'un bit, clavier...),
 *     traduit en français, avec ses limites ; « Appliquer » l'envoie au L88,
 *     qui répond « accepté » ou « refusé » et le garde après une coupure ;
 *   - l'état des contacts, par bus et par module, et les derniers
 *     événements S88.
 * Rien n'est écrit en dur : un autre L88, ou un L88 mis à jour, s'affiche
 * tout seul.
 *
 * Aucune connexion Internet n'est nécessaire : la page est servie par
 * l'ESP32, sur votre réseau WiFi ou sur son propre point d'accès.
 *   - WiFi : copiez secrets.h.example en secrets.h et indiquez votre réseau.
 *   - Sans réseau au bout de 15 s : point d'accès « Railuino-L88 » (mot de
 *     passe « railuino »), page sur http://192.168.4.1/.
 *   - Le moniteur série (115200 bauds) donne l'adresse de la page.
 *
 * Câblage : transceiver CAN (MCP2562, SN65HVD230...), RX GPIO 22, TX
 * GPIO 23, 250 kbit/s. Le L88 est alimenté par sa prise mini-DIN : 18 à
 * 19 V continu sur la broche 1. Sans ESP32 : 05.S88/L88-Monitor, réglages
 * par le moniteur série (Uno, Mega, ESP32).
 *
 * EN — L88-WiFiConfig: set a Link S88 from the browser (ESP32)
 *
 * The ESP32 finds the Link S88 (Märklin L88, 60883) on the CAN bus, wakes
 * it up if it sleeps, reads the description of its settings (LinkS88
 * class) and serves a web page built from these descriptions: every
 * setting, translated into French, with its limits ("Appliquer" sends it;
 * the L88 answers accepted or refused and keeps it after a power cut), the
 * state of the contacts per bus and module, and the last S88 events.
 *
 * No Internet connection is needed: the page is served by the ESP32, on
 * your WiFi network or on its own access point. WiFi: copy
 * secrets.h.example to secrets.h. Without a network after 15 s: access
 * point "Railuino-L88" (password "railuino"), page on http://192.168.4.1/.
 * The Serial Monitor (115200 baud) gives the address of the page.
 *
 * Wiring: CAN transceiver, RX GPIO 22, TX GPIO 23, 250 kbit/s. The L88 is
 * powered through its mini-DIN socket: 18 to 19 V DC on pin 1. Without an
 * ESP32: 05.S88/L88-Monitor, settings from the Serial Monitor.
 */

#ifndef ARDUINO_ARCH_ESP32
#error "L88-WiFiConfig needs an ESP32 (WiFi); without WiFi use 05.S88/L88-Monitor / L88-WiFiConfig nécessite un ESP32 (WiFi) ; sinon 05.S88/L88-Monitor"
#endif

#include <WiFi.h>
#include <WebServer.h>
#include <Railuino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copiez secrets.h.example en secrets.h / Copy secrets.h.example to secrets.h"
#endif

// ============================================================================
// À ADAPTER / TO ADAPT
// ============================================================================
constexpr uint8_t CAN_RX = 22;
constexpr uint8_t CAN_TX = 23;
static const char *AP_NAME = "Railuino-L88";
static const char *AP_PASSWORD = "railuino"; // FR : 8 caractères au moins / EN : 8 characters at least
constexpr uint32_t WIFI_WAIT_MS = 15000;

// ============================================================================
// CAN, L88
// ============================================================================
Esp32IdfTwaiDriver can(CAN_RX, CAN_TX);
TrackController ctrl(can, 0, false, 500);
LinkS88 l88(ctrl);
WebServer server(80);

// FR : derniers événements S88, du plus ancien au plus récent (anneau).
// EN : last S88 events, oldest to newest (ring).
struct Event
{
  uint32_t at;       // millis()
  uint16_t contact;
  uint8_t state;
  uint16_t duration; // FR : état précédent, en 10 ms (0xFFFF : inconnu) / EN : former state, in 10 ms
};
constexpr uint8_t MAX_EVENTS = 40;
Event events[MAX_EVENTS];
uint8_t eventCount = 0, eventHead = 0;

// FR : contacts vus au moins une fois / EN : contacts seen at least once
struct Contact
{
  uint16_t number;
  uint8_t state;
};
constexpr uint8_t MAX_CONTACTS = 160;
Contact contacts[MAX_CONTACTS];
uint8_t contactCount = 0;

void onContact(uint16_t device, uint16_t contact, bool occupied, uint16_t duration, void *)
{
  (void)device;
  Serial.printf("Contact %u : %s\n", contact, occupied ? "occupé / occupied" : "libre / free");
  events[eventHead] = {millis(), contact, static_cast<uint8_t>(occupied), duration};
  eventHead = (eventHead + 1) % MAX_EVENTS;
  if (eventCount < MAX_EVENTS)
    eventCount++;
  for (uint8_t i = 0; i < contactCount; i++)
    if (contacts[i].number == contact)
    {
      contacts[i].state = occupied;
      return;
    }
  if (contactCount < MAX_CONTACTS)
    contacts[contactCount++] = {contact, static_cast<uint8_t>(occupied)};
}

void onChannelResult(uint8_t channel, uint16_t value, bool accepted, void *)
{
  Serial.printf("Réglage / setting %u = %u : %s\n", channel, value, accepted ? "accepté / accepted" : "REFUSÉ / REFUSED");
}

// ============================================================================
// PAGE WEB / WEB PAGE
// ============================================================================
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

// FR : chaîne JSON (les textes du L88 sont en UTF-8 : Länge, µs).
// EN : JSON string (the texts of the L88 are UTF-8: Länge, µs).
void jsonString(String &out, const char *s)
{
  out += '"';
  for (; *s; s++)
  {
    const char c = *s;
    if (c == '"' || c == '\\')
    {
      out += '\\';
      out += c;
    }
    else if (static_cast<uint8_t>(c) < 0x20)
      out += ' ';
    else
      out += c;
  }
  out += '"';
}

void handleState()
{
  String o;
  o.reserve(6000);
  char b[96];
  snprintf(b, sizeof(b), "{\"l88\":{\"present\":%s,\"described\":%s,\"uid\":\"%08lX\",\"version\":\"%u.%u\",",
           l88.present() ? "true" : "false", l88.described() ? "true" : "false",
           static_cast<unsigned long>(l88.uid()), l88.versionMajor(), l88.versionMinor());
  o += b;
  snprintf(b, sizeof(b), "\"serial\":%lu,\"id\":%u,\"name\":\"Link S88\",\"article\":",
           static_cast<unsigned long>(l88.serialNumber()), l88.identifier());
  o += b;
  jsonString(o, l88.article());
  o += "},\"channels\":[";
  for (uint8_t i = 0; i < l88.channelCount(); i++)
  {
    const LinkS88::Channel &c = l88.channel(i);
    if (i)
      o += ',';
    snprintf(b, sizeof(b), "{\"n\":%u,\"type\":%u,\"value\":%u,\"low\":%u,\"high\":%u,\"result\":%d,", c.number,
             c.type, c.value, c.low, c.high, l88.channelResult(c.number));
    o += b;
    o += "\"label\":";
    jsonString(o, c.label);
    o += ",\"unit\":";
    jsonString(o, c.unit);
    o += ",\"choices\":[";
    const uint8_t n = c.choices < LinkS88::MAX_CHOICES ? c.choices : LinkS88::MAX_CHOICES;
    for (uint8_t k = 0; k < n; k++)
    {
      if (k)
        o += ',';
      jsonString(o, c.choice[k]);
    }
    o += "]}";
  }
  o += "],\"contacts\":[";
  for (uint8_t i = 0; i < contactCount; i++)
  {
    snprintf(b, sizeof(b), "%s{\"n\":%u,\"s\":%u}", i ? "," : "", contacts[i].number, contacts[i].state);
    o += b;
  }
  o += "],\"events\":[";
  for (uint8_t i = 0; i < eventCount; i++)
  {
    const Event &e = events[(eventHead + MAX_EVENTS - 1 - i) % MAX_EVENTS]; // FR : du plus récent / EN : newest first
    snprintf(b, sizeof(b), "%s{\"n\":%u,\"s\":%u,\"d\":%u,\"ago\":%lu}", i ? "," : "", e.contact, e.state,
             e.duration, static_cast<unsigned long>((millis() - e.at) / 1000));
    o += b;
  }
  o += "]}";
  server.send(200, "application/json", o);
}

// FR : envoie le réglage ; la réponse du L88 arrive dans ctrl.poll() (channelResult()).
// EN : sends the setting; the answer of the L88 comes in ctrl.poll() (channelResult()).
void handleSet()
{
  if (!l88.present())
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"L88 absent\"}");
  const long ch = server.arg("channel").toInt();
  const long val = server.arg("value").toInt();
  if (ch < 1 || ch > 255 || l88.findChannel(static_cast<uint8_t>(ch)) == nullptr)
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"canal inconnu\"}");
  if (val < 0 || val > 65535 || !l88.setChannel(static_cast<uint8_t>(ch), static_cast<uint16_t>(val)))
    return server.send(200, "application/json", "{\"sent\":false,\"error\":\"hors limites\"}");
  server.send(200, "application/json", "{\"sent\":true}");
}

// FR : relit les descriptions du L88 / EN : reads the descriptions of the L88 again
void handleReload()
{
  l88.describe();
  server.send(200, "application/json", "{\"ok\":true}");
}

// ============================================================================
// SETUP & LOOP
// ============================================================================
void setup()
{
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\n=== L88-WiFiConfig ==="));

  if (!ctrl.begin())
  {
    Serial.println(F("CAN : démarrage impossible / start failed"));
    while (true)
      delay(1000);
  }
  l88.onContact(onContact);
  l88.onChannelResult(onChannelResult);
  l88.begin();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("WiFi : %s", WIFI_SSID);
  const uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_WAIT_MS)
  {
    delay(250);
    ctrl.poll(); // FR : la recherche du L88 continue / EN : the search for the L88 goes on
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED)
    Serial.printf("Page : http://%s/\n", WiFi.localIP().toString().c_str());
  else
  {
    WiFi.disconnect();
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_NAME, AP_PASSWORD);
    Serial.printf("Pas de réseau / no network : point d'accès / access point \"%s\" (%s), page : http://%s/\n",
                  AP_NAME, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
  }

  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/set", HTTP_POST, handleSet);
  server.on("/api/reload", HTTP_POST, handleReload);
  server.begin();
  Serial.println(F("Searching for the Link S88..."));
}

void loop()
{
  // FR : recherche, réveil, descriptions, réponses, contacts : tout est dans poll().
  // EN : search, wake-up, descriptions, answers, contacts: all in poll().
  ctrl.poll();
  server.handleClient();

  static bool shown = false;
  if (l88.described() && !shown)
  {
    shown = true;
    l88.printTo(Serial);
  }
  if (!l88.present())
    shown = false;
}
