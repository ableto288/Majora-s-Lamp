#ifndef WEBUI_H
#define WEBUI_H

#include <Arduino.h>

/* ==========================================================================
 *  Interfaz web mínima estilo OpenBeken / Tasmota.
 *  Una sola página (~7 KB) en flash: vista principal + vista de configuración.
 *  Toda la comunicación va por /api/... (JSON), sin recargar la página.
 * ========================================================================== */

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Majora GUIFI</title>
<style>
body{font-family:verdana,sans-serif;background:#0b1730;color:#e3e9f5;margin:0}
#w{max-width:360px;margin:0 auto;padding:8px;text-align:center}
h1{font-size:1.6em;margin:.3em 0;color:#fff}h3{margin:.4em 0;color:#8ea3c7;font-weight:normal}
fieldset{border:1px solid #2a4170;border-radius:.3rem;margin:10px 0;text-align:left;background:#10213f}
legend{font-weight:bold;padding:0 4px;color:#9fc3ff}
button,.b{border:0;border-radius:.3rem;background:#1fa3ec;color:#fff;line-height:2.4rem;
font-size:1.1rem;width:100%;margin:4px 0;cursor:pointer;-webkit-transition-duration:.4s;transition-duration:.4s}
button:hover{background:#0e70a4}.on{background:#47c266}.on:hover{background:#5aaf6f}
.off{background:#d43535}.off:hover{background:#931f1f}.g2{display:grid;grid-template-columns:1fr 1fr;gap:0 6px}
input,select{width:100%;box-sizing:border-box;padding:5px;margin:3px 0 8px;font-size:1em;
background:#0b1730;color:#e3e9f5;border:1px solid #2f4a7d;border-radius:.2rem}
input[type=color]{height:2.2rem;padding:2px}input[type=checkbox]{width:auto}
input[type=range]{padding:0;border:0;background:none;accent-color:#1fa3ec}label{font-size:.9em;color:#b8c6e0}
#st{font-size:1.4em;font-weight:bold;margin:6px 0}
.ft{font-size:.75em;color:#6f84aa;margin:12px 0;line-height:1.5}
.wr{background:#5a3b00;color:#ffd28a;border-radius:.3rem;padding:6px;font-size:.85em;margin:6px 0}
</style></head><body><div id="w">
<h3>Majora GUIFI</h3><h1 id="nm">Máscara</h1>
<div id="st">...</div>
<div id="dw" class="wr" style="display:none">Contraseña por defecto: cámbiala en Configuración</div>

<div id="main">
<button id="all" onclick="tog('all')">Todo</button>
<fieldset><legend>Cuernos</legend>
<button id="h_on" onclick="tog('h')">Cuernos</button>
<label>Efecto</label><select id="h_fx" onchange="set('h','fx',this.value)"></select>
<label>Color (efecto Color fijo)</label><input type="color" id="h_c" onchange="set('h','rgb',this.value.slice(1))">
<label>Brillo <span id="h_bv"></span></label><input type="range" id="h_bri" min="1" max="255" oninput="lbl(this)" onchange="set('h','bri',this.value)">
<label>Velocidad <span id="spv"></span></label><input type="range" id="sp" min="1" max="10" oninput="lbl(this)" onchange="api('set?speed='+this.value)">
</fieldset>
<fieldset><legend>Ojos</legend>
<button id="e_on" onclick="tog('e')">Ojos</button>
<label>Modo</label><select id="e_fx" onchange="set('e','fx',this.value)"></select>
<label>Color</label><input type="color" id="e_c" onchange="set('e','rgb',this.value.slice(1))">
<label>Brillo <span id="e_bv"></span></label><input type="range" id="e_bri" min="1" max="255" oninput="lbl(this)" onchange="set('e','bri',this.value)">
<div class="g2">
<button onclick="act('blink')">Parpadear</button><button onclick="act('double_blink')">Doble</button>
<button onclick="act('wink_l')">Guiño izq.</button><button onclick="act('wink_r')">Guiño der.</button>
<button onclick="act('red')">Ojos rojos</button><button onclick="act('wake')">Despertar</button>
</div></fieldset>
<button onclick="view('cfg')">Configuración</button>
<button class="off" onclick="location.href='/logout'">Cerrar sesión</button>
</div>

<div id="cfg" style="display:none">
<form id="f" onsubmit="return save()">
<fieldset><legend>General</legend>
<label>Nombre (Home Assistant)</label><input name="name" id="c_name" maxlength="31">
</fieldset>
<fieldset><legend>Acceso web</legend>
<label>Usuario</label><input name="web_user" id="c_web_user" maxlength="31">
<label>Nueva contraseña (vacío = no cambiar)</label><input name="web_pass" type="password" maxlength="63">
<label><input type="checkbox" name="web_off" value="1"> Quitar el login (no recomendado)</label>
</fieldset>
<fieldset><legend>WiFi</legend>
<label>SSID</label><input name="ssid" id="c_ssid" maxlength="32">
<label>Contraseña (vacío = no cambiar)</label><input name="pass" type="password" maxlength="64">
</fieldset>
<fieldset><legend>MQTT / Home Assistant</legend>
<label><input type="checkbox" name="mq_en" id="c_mq_en" value="1"> Activar MQTT</label><br>
<label>Servidor</label><input name="mq_host" id="c_mq_host" placeholder="192.168.1.10">
<label>Puerto</label><input name="mq_port" id="c_mq_port" type="number" value="1883">
<label>Usuario</label><input name="mq_user" id="c_mq_user">
<label>Contraseña (vacío = no cambiar)</label><input name="mq_pass" type="password">
<label>Topic base</label><input name="mq_topic" id="c_mq_topic" maxlength="31">
</fieldset>
<button type="submit" class="on">Guardar y reiniciar</button>
</form>
<fieldset><legend>Actualizar firmware (OTA)</legend>
<input type="file" id="fw" accept=".bin">
<button onclick="ota()">Subir firmware</button><div id="op"></div>
</fieldset>
<button class="off" onclick="if(confirm('¿Reiniciar?'))api('reboot')">Reiniciar</button>
<button onclick="view('main')">Volver</button>
</div>
<div class="ft" id="ft"></div>
</div>
<script>
var S={},F=0;
function $(i){return document.getElementById(i)}
function ck(r){if(r.status==401){location.href='/login';throw 0}return r}
function api(p){return fetch('/api/'+p).then(ck).then(function(r){return r.json()}).then(upd).catch(function(){})}
function set(p,k,v){api('set?p='+p+'&'+k+'='+v)}
function act(a){fetch('/api/act?a='+a)}
function lbl(e){var s=$(e.id=='sp'?'spv':e.id[0]+'_bv');if(s)s.textContent=e.id=='sp'?e.value:Math.round(e.value/2.55)+'%'}
function tog(p){if(p=='all')api('set?all='+((S.h&&S.h.on)||(S.e&&S.e.on)?0:1));else set(p,'on',S[p].on?0:1)}
function hex(c){return'#'+((1<<24)|(c[0]<<16)|(c[1]<<8)|c[2]).toString(16).slice(1)}
function fill(id,l){var s=$(id);if(s.options.length)return;l.forEach(function(n,i){var o=document.createElement('option');o.value=i;o.textContent=n;s.appendChild(o)})}
function v(id,x){var e=$(id);if(e&&document.activeElement!==e){e.value=x;if(e.type=='range')lbl(e)}}
function btn(id,on,txt){var b=$(id);b.className=on?'on':'off';b.textContent=txt+': '+(on?'ENCENDIDO':'APAGADO')}
function upd(d){if(!d||!d.h)return;S=d;
fill('h_fx',d.fxH);fill('e_fx',d.fxE);
['h','e'].forEach(function(p){var x=d[p];v(p+'_fx',x.fx);v(p+'_c',hex(x.c));v(p+'_bri',x.bri)});
v('sp',d.speed);btn('h_on',d.h.on,'Cuernos');btn('e_on',d.e.on,'Ojos');
var any=d.h.on||d.e.on;$('all').className=any?'off':'on';$('all').textContent=any?'Apagar todo':'Encender todo';
$('st').textContent=any?'ENCENDIDA':'APAGADA';$('nm').textContent=d.i.name;document.title=d.i.name;
var i=d.i,u=i.up,t=Math.floor(u/86400)+'d '+Math.floor(u%86400/3600)+'h '+Math.floor(u%3600/60)+'m';
$('ft').innerHTML='Majora GUIFI '+i.ver+' · '+i.chip+'<br>'+(i.ap?'AP de configuración · ':'WiFi: '+i.ssid+' ('+i.rssi+' dBm) · ')+i.ip+
'<br>MQTT: '+(i.mq_en?(i.mq?'conectado':'desconectado'):'desactivado')+' · Activo: '+t+' · RAM libre: '+i.heap;
$('dw').style.display=i.defpw?'':'none';
if(!F){F=1;if(i.ap&&!i.ssid)view('cfg')}}
function view(n){$('main').style.display=n=='main'?'':'none';$('cfg').style.display=n=='cfg'?'':'none';
if(n=='cfg')fetch('/api/cfg').then(function(r){return r.json()}).then(function(c){for(var k in c){var e=$('c_'+k);if(!e)continue;if(e.type=='checkbox')e.checked=c[k];else e.value=c[k]}})}
function save(){fetch('/api/cfg',{method:'POST',body:new FormData($('f'))}).then(function(){alert('Guardado. Reiniciando...');setTimeout(function(){location.href='/'},8000)});return false}
function ota(){var f=$('fw').files[0];if(!f)return;var x=new XMLHttpRequest(),d=new FormData();d.append('fw',f,f.name);
x.upload.onprogress=function(e){$('op').textContent=Math.round(e.loaded*100/e.total)+'%'};
x.onload=function(){$('op').textContent=x.responseText;setTimeout(function(){location.href='/'},10000)};x.open('POST','/update');x.send(d)}
api('state');setInterval(function(){if($('main').style.display!='none')api('state')},3000);
if(location.hash=='#cfg')view('cfg');
</script></body></html>)rawliteral";

static const char LOGIN_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Majora GUIFI - Login</title>
<style>
body{font-family:verdana,sans-serif;background:#0b1730;color:#e3e9f5;margin:0}
#w{max-width:300px;margin:12vh auto 0;padding:8px;text-align:center}
h1{font-size:1.6em;color:#fff}h3{color:#8ea3c7;font-weight:normal;margin:.4em 0}
fieldset{border:1px solid #2a4170;border-radius:.3rem;background:#10213f;text-align:left}
input{width:100%;box-sizing:border-box;padding:7px;margin:3px 0 10px;font-size:1em;background:#0b1730;
color:#e3e9f5;border:1px solid #2f4a7d;border-radius:.2rem}label{font-size:.9em;color:#b8c6e0}
button{border:0;border-radius:.3rem;background:#1fa3ec;color:#fff;line-height:2.4rem;font-size:1.1rem;width:100%;cursor:pointer}
button:hover{background:#0e70a4}.e{color:#ff7b7b;min-height:1.3em;font-size:.9em}
</style></head><body><div id="w">
<h3>Majora GUIFI</h3><h1>Iniciar sesión</h1>
<form method="POST" action="/login"><fieldset>
<label>Usuario</label><input name="user" autocomplete="username" autofocus>
<label>Contraseña</label><input name="pass" type="password" autocomplete="current-password">
<button type="submit">Entrar</button></fieldset></form>
<p class="e" id="e"></p></div>
<script>var q=location.search;if(q.indexOf('e=1')>0)document.getElementById('e').textContent='Usuario o contraseña incorrectos';
if(q.indexOf('e=2')>0)document.getElementById('e').textContent='Demasiados intentos, espera unos segundos'</script>
</body></html>)rawliteral";

#endif
