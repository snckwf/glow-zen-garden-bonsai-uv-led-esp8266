// giardino_zen_bonsai - pagina web (un solo file, nessuna risorsa esterna)
// Servita su "/" da webPagina(); dati da GET /api/stato ogni 2 s.
#pragma once
#include <Arduino.h>

const char PAGINA_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Giardino Zen</title>
<style>
:root{--bg:#111318;--card:#1b1e26;--txt:#e8e8ee;--dim:#9aa0ad;--uv:#9b6bff;--ok:#3ecf8e;--ko:#ff6b6b;--bord:#2c303b}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt)}
header{padding:16px;text-align:center;background:linear-gradient(180deg,#24193f,#111318)}
h1{margin:0;font-size:1.4em;font-weight:600}
.sub{color:var(--dim);font-size:.85em;margin-top:4px}
main{max-width:520px;margin:0 auto;padding:12px}
.card{background:var(--card);border:1px solid var(--bord);border-radius:12px;padding:14px;margin-bottom:12px}
.card h2{margin:0 0 10px;font-size:1em;color:var(--dim);font-weight:600;text-transform:uppercase;letter-spacing:.05em}
.led{display:flex;align-items:center;gap:12px}
.pallino{width:44px;height:44px;border-radius:50%;background:#333;flex:none;transition:.3s}
.pallino.on{background:var(--uv);box-shadow:0 0 18px var(--uv)}
.grande{font-size:1.3em;font-weight:600}
.righe div{display:flex;justify-content:space-between;padding:6px 0;border-bottom:1px solid var(--bord)}
.righe div:last-child{border:0}
.righe span:first-child{color:var(--dim)}
.nota{color:var(--dim);font-size:.8em}
.bottoni{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px}
button{font:inherit;padding:12px 8px;border-radius:10px;border:1px solid var(--bord);background:#262a35;color:var(--txt);cursor:pointer}
button:active{transform:scale(.97)}
button.primario{background:var(--uv);border-color:var(--uv);color:#fff}
button.largo{width:100%;margin-top:8px}
.param{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:6px 0}
.param label{flex:1}
.param input{width:96px;font:inherit;padding:8px;border-radius:8px;border:1px solid var(--bord);background:#12141a;color:var(--txt);text-align:right}
.param input.mod{border-color:var(--uv)}
.param .u{width:30px;color:var(--dim);font-size:.85em}
.interr{display:flex;align-items:center;justify-content:space-between;padding:6px 0 10px}
.interr input{width:22px;height:22px}
.ok{color:var(--ok)}.ko{color:var(--ko)}
#msg{min-height:1.2em;text-align:center;font-size:.85em;color:var(--dim)}
</style>
</head>
<body>
<header><h1>Giardino Zen</h1><div class="sub">LED UV per il filamento fosforescente</div></header>
<main>
<div class="card">
 <div class="led"><div id="pal" class="pallino"></div>
  <div><div class="grande" id="ledtxt">-</div><div class="nota" id="modo">-</div></div></div>
 <div class="righe" style="margin-top:10px">
  <div><span>Fase</span><span id="fase">-</span></div>
  <div><span>Tempo rimanente</span><span id="rim">-</span></div>
  <div><span>Luce</span><span id="luce">-</span></div>
  <div><span>Buio</span><span id="buio">-</span></div>
 </div>
 <div class="nota" id="lucenota"></div>
</div>

<div class="card">
 <h2>Comandi</h2>
 <div class="bottoni">
  <button class="primario" onclick="comando('accendi')">Accendi</button>
  <button onclick="comando('spegni')">Spegni</button>
  <button onclick="comando('auto')">Auto</button>
 </div>
 <div class="nota" style="margin-top:8px">Accendi/Spegni = manuale (con la durata impostata, 0 = senza scadenza). Auto = torna al ciclo automatico.</div>
</div>

<div class="card">
 <h2>Impostazioni</h2>
 <div class="interr"><label for="automatico">Automatico (buio = ciclo acceso/spento)</label><input type="checkbox" id="automatico" onchange="impostaAuto()"></div>
 <div id="params"></div>
 <button class="primario largo" onclick="salva()">Salva impostazioni</button>
 <button class="largo" onclick="sogliaDaLuce()">Usa la luce attuale come soglia</button>
</div>

<div class="card">
 <h2>Rete</h2>
 <div class="righe">
  <div><span>WiFi</span><span id="wifi">-</span></div>
  <div><span>MQTT</span><span id="mqtt">-</span></div>
  <div><span>IP</span><span id="ip">-</span></div>
  <div><span>Acceso da</span><span id="up">-</span></div>
  <div><span>Versione</span><span id="ver">-</span></div>
 </div>
 <button class="largo" onclick="if(confirm('Riavviare il giardino?'))comando('riavvia')">Riavvia</button>
</div>
<div id="msg"></div>
</main>
<script>
const $=id=>document.getElementById(id);
let costruiti=false;const mod={};
function durata(s){if(s==null)return'nessuna scadenza';s=Math.max(0,Math.round(s));
 const h=Math.floor(s/3600),m=Math.floor(s%3600/60),x=s%60;
 return h?h+' h '+m+' min':(m?m+' min '+x+' s':x+' s');}
function costruisci(pa){let h='';pa.forEach(p=>{h+='<div class="param"><label for="p_'+p.id+'">'+p.nome+
 ' <span class="nota">('+p.min+'-'+p.max+')</span></label><input type="number" id="p_'+p.id+'" min="'+p.min+
 '" max="'+p.max+'" step="'+p.passo+'" oninput="mod[\''+p.id+'\']=1;this.classList.add(\'mod\')"><span class="u">'+p.unita+'</span></div>';});
 $('params').innerHTML=h;costruiti=true;}
function mostra(d){
 if(!costruiti)costruisci(d.parametri);
 $('pal').className='pallino'+(d.led_fisico?' on':'');
 $('ledtxt').textContent=d.led?'LED UV accesi':'LED UV spenti';
 $('modo').textContent='Modo: '+d.modo+(d.automatico?'':' (automatico disattivato)');
 $('fase').textContent=d.fase;
 $('rim').textContent=d.fase_id=='giorno'?'-':durata(d.rimanente_s);
 if(d.luce==null){$('luce').textContent='nessuna lettura';$('lucenota').textContent='La luce si legge solo a LED spenti da almeno 3 s.';}
 else{$('luce').textContent=d.luce.toFixed(1)+' %';
  $('lucenota').textContent=d.luce_live?'Lettura in corso (LED spenti).':'Ultima lettura valida a LED spenti, '+durata(d.luce_eta_s)+' fa (i LED UV disturbano la fotoresistenza).';}
 $('buio').textContent=d.buio?'si':'no';
 $('automatico').checked=d.automatico;
 d.parametri.forEach(p=>{const e=$('p_'+p.id);if(e&&!mod[p.id]&&document.activeElement!==e)e.value=p.valore;});
 $('wifi').innerHTML=d.wifi?'<span class="ok">connesso</span> ('+d.rssi+' dBm)':'<span class="ko">non connesso</span>';
 $('mqtt').innerHTML=d.mqtt?'<span class="ok">connesso</span>':'<span class="ko">non connesso</span>';
 $('ip').textContent=d.ip+' ('+d.host+'.local)';
 $('up').textContent=durata(d.uptime);
 $('ver').textContent=d.versione;}
function avviso(t){$('msg').textContent=t;setTimeout(()=>{if($('msg').textContent==t)$('msg').textContent='';},4000);}
async function invia(url,corpo){try{const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(corpo)});
 const d=await r.json();if(!r.ok){avviso('Errore: '+(d.errore||r.status));return false;}mostra(d);return true;}catch(e){avviso('Dispositivo non raggiungibile');return false;}}
async function aggiorna(){try{const r=await fetch('/api/stato');mostra(await r.json());}catch(e){avviso('Dispositivo non raggiungibile');}}
function comando(c){invia('/api/comando',{comando:c}).then(ok=>{if(ok&&c=='riavvia')avviso('Riavvio in corso...');});}
function impostaAuto(){invia('/api/imposta',{automatico:$('automatico').checked});}
function salva(){const b={};document.querySelectorAll('#params input').forEach(e=>{const v=parseFloat(e.value);if(!isNaN(v))b[e.id.substring(2)]=v;});
 invia('/api/imposta',b).then(ok=>{if(ok){for(const k in mod)delete mod[k];document.querySelectorAll('#params input').forEach(e=>e.classList.remove('mod'));
  aggiorna();avviso('Impostazioni salvate');}});}
function sogliaDaLuce(){invia('/api/imposta',{soglia_da_luce:true}).then(ok=>{if(ok){delete mod.soglia;$('p_soglia').classList.remove('mod');aggiorna();avviso('Soglia impostata alla luce attuale');}});}
aggiorna();setInterval(aggiorna,2000);
</script>
</body>
</html>)rawliteral";
