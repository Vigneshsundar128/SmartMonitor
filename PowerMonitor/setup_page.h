#pragma once
// Setup page served at /setup (and by the captive portal). Plain HTML so it works on any phone
// without internet. Talks to GET/POST /api/settings and GET /api/wifi/scan.
#include <Arduino.h>

static const char kSetupHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Monitor setup</title>
<style>
*{box-sizing:border-box}body{margin:0;font:16px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#0f1724;color:#e8eef7}
main{max-width:480px;margin:0 auto;padding:20px 16px 40px}h1{font-size:22px;margin:4px 0 2px}p.sub{margin:0 0 16px;color:#9fb0c6;font-size:14px}
.card{background:#182235;border-radius:14px;padding:16px;margin:12px 0}h2{font-size:15px;margin:0 0 10px;color:#ffb547;letter-spacing:.02em}
label{display:block;font-size:13px;color:#9fb0c6;margin:10px 0 4px}
input,select{width:100%;padding:11px 12px;border-radius:10px;border:1px solid #2c3a52;background:#0f1724;color:#e8eef7;font-size:16px}
input:focus{outline:2px solid #ffb547;border-color:transparent}
.row{display:flex;gap:10px}.row>div{flex:1}
button{font:inherit;border:0;border-radius:10px;padding:12px 14px;cursor:pointer}
.pri{background:#ffb547;color:#1b1300;font-weight:600;width:100%;margin-top:14px}.sec{background:#26334b;color:#e8eef7}
.danger{background:transparent;color:#ff7a7a;border:1px solid #5a2c35;width:100%;margin-top:10px}
#nets{list-style:none;margin:8px 0 0;padding:0;max-height:240px;overflow:auto}
#nets li{display:flex;justify-content:space-between;padding:10px 12px;border-radius:10px;cursor:pointer}
#nets li:hover,#nets li.sel{background:#26334b}#nets small{color:#9fb0c6}
.hint{font-size:12px;color:#7f90a8;margin-top:4px}.status{font-size:14px;padding:10px 12px;border-radius:10px;background:#0f1724;margin-top:8px}
.ok{color:#7be0a2}.err{color:#ff7a7a}
</style></head><body><main>
<h1>Smart Monitor setup</h1><p class="sub" id="state">Loading...</p>

<form id="f" autocomplete="off">
<div class="card"><h2>Wi-Fi</h2>
<div class="row"><div><button type="button" class="sec" id="scan" style="width:100%">Scan networks</button></div></div>
<ul id="nets"></ul>
<label for="ssid">Network name (SSID)</label><input id="ssid" name="ssid" maxlength="32" required>
<label for="pass">Password</label><input id="pass" name="pass" type="password" maxlength="64">
<div class="hint" id="passHint">Leave empty for an open network.</div>
</div>

<div class="card"><h2>Weather (optional)</h2>
<label for="city">City, country code</label><input id="city" name="city" maxlength="47" placeholder="Chennai,IN">
<label for="wkey">OpenWeatherMap API key</label><input id="wkey" name="wkey" maxlength="47" placeholder="free key from openweathermap.org">
<div class="hint" id="wkeyHint"></div>
</div>

<div class="card"><h2>Region and billing</h2>
<div class="row"><div><label for="utc">UTC offset (hours)</label><input id="utc" name="utc" type="number" step="0.25" min="-12" max="14" required></div>
<div><label for="tariff">Price per kWh</label><input id="tariff" name="tariff" type="number" step="0.01" min="0" max="1000" required></div></div>
<div class="hint">India is 5.5. A price of 0 hides costs.</div>
</div>

<div class="card"><h2>Security</h2>
<label for="admin">Admin password</label><input id="admin" name="admin" type="password" maxlength="32">
<div class="hint" id="adminHint">Protects this page and firmware updates (user name: admin).</div>
</div>

<button class="pri" id="save" type="submit">Save and restart</button>
<div class="status" id="msg" hidden></div>
<button class="danger" id="reset" type="button">Factory reset (erase settings)</button>
</form>
</main>
<script>
var $=function(i){return document.getElementById(i)},S={};
function msg(t,c){var m=$('msg');m.hidden=false;m.className='status '+(c||'');m.textContent=t}
function bars(r){return r>-55?'\u2582\u2584\u2586\u2588':r>-67?'\u2582\u2584\u2586':r>-78?'\u2582\u2584':'\u2582'}
function load(){fetch('/api/settings',{cache:'no-store'}).then(function(r){return r.json()}).then(function(s){S=s;
  $('ssid').value=s.ssid||'';$('city').value=s.city||'';$('utc').value=(s.utcOffsetMin/60);$('tariff').value=s.tariff;
  if(s.hasPass)$('passHint').textContent='Leave empty to keep the saved password.';
  if(s.hasWeatherKey)$('wkeyHint').textContent='Saved. Leave empty to keep it.';
  if(s.hasAdmin)$('adminHint').textContent='Set. Leave empty to keep it. Type "-" to remove the login.';
  $('state').innerHTML=s.connected?'<span class="ok">Connected to '+esc(s.ssid)+'</span> &middot; '+s.ip+' &middot; http://'+s.host+'.local':
    (s.ssid?'<span class="err">Not connected to '+esc(s.ssid)+'</span>':'Choose your Wi-Fi network to finish setup.');
}).catch(function(){$('state').textContent='Cannot reach the device.'})}
function esc(t){var d=document.createElement('div');d.textContent=t;return d.innerHTML}
function scan(){$('scan').disabled=true;$('scan').textContent='Scanning...';
  fetch('/api/wifi/scan?start=1',{cache:'no-store'}).then(poll).catch(done)}
function poll(){setTimeout(function(){fetch('/api/wifi/scan',{cache:'no-store'}).then(function(r){return r.json()}).then(function(j){
  if(j.scanning)return poll();var ul=$('nets');ul.innerHTML='';
  if(!j.networks.length)ul.innerHTML='<li><small>No networks found</small></li>';
  j.networks.forEach(function(n){var li=document.createElement('li');
    li.innerHTML='<span>'+esc(n.ssid)+(n.secure?' &#128274;':'')+'</span><small>'+bars(n.rssi)+' '+n.rssi+' dBm</small>';
    li.onclick=function(){$('ssid').value=n.ssid;[].forEach.call(ul.children,function(c){c.className=''});li.className='sel';$('pass').focus()};
    ul.appendChild(li)});done()}).catch(done)},1500)}
function done(){$('scan').disabled=false;$('scan').textContent='Scan again'}
$('scan').onclick=scan;
$('f').onsubmit=function(e){e.preventDefault();var b=new URLSearchParams();
  ['ssid','pass','city','wkey','admin','tariff'].forEach(function(k){b.append(k,$(k).value)});
  b.append('utcMin',Math.round(parseFloat($('utc').value)*60));
  $('save').disabled=true;msg('Saving...');
  fetch('/api/settings',{method:'POST',body:b}).then(function(r){return r.json().then(function(j){return{ok:r.ok,j:j}})}).then(function(x){
    if(!x.ok){$('save').disabled=false;return msg(x.j.error||'Not saved','err')}
    msg('Saved. The device is restarting and will join "'+$('ssid').value+'". Reconnect your phone to that Wi-Fi, then open http://'+(S.host||'smartmonitor')+'.local','ok')})
  .catch(function(){$('save').disabled=false;msg('Not saved: device not reachable','err')})};
$('reset').onclick=function(){if(!confirm('Erase Wi-Fi, weather and admin settings? Energy history is kept.'))return;
  fetch('/api/factory-reset',{method:'POST'}).then(function(){msg('Settings erased. The device restarts into setup mode.','ok')})};
load();scan();
</script></body></html>)rawliteral";
