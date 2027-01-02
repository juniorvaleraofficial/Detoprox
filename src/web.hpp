// Detoprox — páginas generadas: panel de administración (/) y documentación interactiva (/docs).
#pragma once

namespace dpx {

static const char* UI_HTML = R"DPXHTML(<!doctype html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Detoprox</title>
<style>
:root{--bg:#f6f7fb;--card:#fff;--tx:#161a23;--mu:#6b7280;--bd:#e4e7ee;--ac:#5b5bf0;--ac2:#7c3aed;--ok:#16a34a;--er:#dc2626;--hv:#f1f2fb;--sh:0 1px 2px rgba(16,24,40,.06),0 8px 24px rgba(16,24,40,.06)}
@media(prefers-color-scheme:dark){:root{--bg:#0e1017;--card:#171a24;--tx:#e8eaf2;--mu:#8b92a6;--bd:#272b3a;--hv:#1d2130;--sh:0 1px 2px rgba(0,0,0,.4),0 8px 24px rgba(0,0,0,.35)}}
*{box-sizing:border-box}body{margin:0;font:15px/1.5 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx)}
header{display:flex;align-items:center;gap:12px;padding:14px 24px;background:linear-gradient(120deg,var(--ac),var(--ac2));color:#fff;flex-wrap:wrap}
header h1{font-size:18px;margin:0;font-weight:650;letter-spacing:.2px}header .sp{flex:1}
header a{color:#fff;text-decoration:none;font-size:13px;padding:6px 12px;border:1px solid rgba(255,255,255,.4);border-radius:8px;cursor:pointer}header a:hover{background:rgba(255,255,255,.15)}
main{max-width:1180px;margin:24px auto;padding:0 16px}
.tabs{display:flex;gap:6px;margin-bottom:16px;flex-wrap:wrap}
.tab{padding:8px 16px;border-radius:999px;border:1px solid var(--bd);background:var(--card);cursor:pointer;font-weight:550;color:var(--tx)}
.tab.on{background:var(--ac);border-color:var(--ac);color:#fff}
.card{background:var(--card);border:1px solid var(--bd);border-radius:14px;box-shadow:var(--sh)}
.bar{display:flex;gap:8px;padding:14px;align-items:center;flex-wrap:wrap;border-bottom:1px solid var(--bd)}
.bar .sp{flex:1}
.fbar{display:none;gap:10px;padding:12px 14px;background:var(--hv);border-bottom:1px solid var(--bd);flex-wrap:wrap;align-items:flex-end}
.fbar.open{display:flex}
.fctl{display:grid;gap:3px;font-size:12px;color:var(--mu)}
.fctl input,.fctl select{font-size:13px;padding:6px 9px;min-width:120px}
.fpair{display:flex;gap:4px;align-items:center}
.fpair input{width:130px;min-width:110px}
.printhead{display:none;margin-bottom:12px;font-size:13px;color:#333}
.printhead h2{margin:0 0 4px;font-size:20px}
input,select,textarea{font:inherit;color:var(--tx);background:var(--card);border:1px solid var(--bd);border-radius:9px;padding:8px 11px;outline:none}
input:focus,select:focus{border-color:var(--ac);box-shadow:0 0 0 3px rgba(91,91,240,.18)}
input[type=checkbox]{width:18px;height:18px;accent-color:var(--ac)}
button{font:inherit;border:0;border-radius:9px;padding:8px 14px;cursor:pointer;font-weight:600}
.pr{background:var(--ac);color:#fff}.pr:hover{filter:brightness(1.08)}.gh{background:transparent;color:var(--tx);border:1px solid var(--bd)}.gh:hover{background:var(--hv)}.dn{background:transparent;color:var(--er);border:1px solid var(--bd)}.dn:hover{background:rgba(220,38,38,.08)}
.sm{padding:4px 10px;font-size:13px}
.wrap{overflow-x:auto}table{border-collapse:collapse;width:100%}
th,td{padding:11px 14px;text-align:left;border-bottom:1px solid var(--bd);white-space:nowrap}
th{font-size:12px;text-transform:uppercase;letter-spacing:.06em;color:var(--mu);cursor:pointer;user-select:none}th:hover{color:var(--tx)}
tbody tr:hover{background:var(--hv)}td.act{text-align:right;display:flex;gap:6px;justify-content:flex-end;flex-wrap:wrap}
.chip{font-size:13px;padding:5px 12px;border:1px solid rgba(255,255,255,.4);border-radius:999px;margin-right:4px}a.out{cursor:pointer}a.lnk{color:var(--ac);cursor:pointer;font-size:13px;margin-right:auto;align-self:center}
.sumctl{display:flex;gap:10px;flex-wrap:wrap}.sumctl select{flex:1;min-width:150px}.mchips{display:flex;gap:6px;flex-wrap:wrap;align-items:center}.mchip{display:inline-flex;align-items:center;gap:5px;padding:4px 10px;border:1px solid var(--bd);border-radius:999px;font-size:12.5px;cursor:pointer;background:var(--card);color:var(--mu);user-select:none}.mchip.on{border-color:var(--ac);background:rgba(91,91,240,.12);color:var(--ac);font-weight:600}.mchip input{width:14px;height:14px;margin:0;accent-color:var(--ac)}.sumout{max-height:52vh;overflow:auto}.sumout td,.sumout th{padding:8px 10px}.sumout tr.sumtotrow td{font-weight:650;border-top:2px solid var(--bd);border-bottom:0;color:var(--tx)}.sumbar{height:10px;border-radius:6px;background:linear-gradient(90deg,var(--ac),var(--ac2));min-width:2px}.sumtot{padding:10px;color:var(--mu);font-size:13px;border-top:1px solid var(--bd);margin-top:6px}
.pill.st{background:rgba(91,91,240,.14);color:var(--ac)}button.st{color:var(--ac);border-color:rgba(91,91,240,.35)}button.rel{color:var(--mu);font-weight:550}
.pill{padding:2px 9px;border-radius:999px;font-size:12px;font-weight:600}.y{background:rgba(22,163,74,.14);color:var(--ok)}.n{background:rgba(107,114,128,.16);color:var(--mu)}
.mu{color:var(--mu)}.foot{display:flex;align-items:center;gap:10px;padding:12px 14px;color:var(--mu);font-size:13px}.foot .sp{flex:1}
.empty{padding:48px 16px;text-align:center;color:var(--mu)}.empty b{display:block;font-size:17px;color:var(--tx);margin-bottom:4px}
dialog{border:0;border-radius:16px;padding:0;width:min(480px,92vw);max-height:88vh;overflow:auto;background:var(--card);color:var(--tx);box-shadow:0 24px 64px rgba(0,0,0,.35)}
dialog::backdrop{background:rgba(8,10,20,.55);backdrop-filter:blur(2px)}
dialog form{padding:22px;display:grid;gap:14px}dialog h2{margin:0;font-size:18px}
label.f{display:grid;gap:5px;font-size:13px;font-weight:600}label.f small{font-weight:400;color:var(--mu)}label.f input,label.f select{width:100%}label.f input[type=checkbox]{width:18px;height:18px;justify-self:start}.refbox{display:grid;gap:5px}.refq{font-size:13px;padding:6px 10px}
.er{color:var(--er);font-size:12.5px;font-weight:500}.row{display:flex;gap:10px;justify-content:flex-end;margin-top:4px;flex-wrap:wrap}
#toast{position:fixed;bottom:22px;left:50%;transform:translateX(-50%);display:grid;gap:8px;z-index:9}
.t{background:#161a23;color:#fff;padding:10px 16px;border-radius:10px;box-shadow:var(--sh);font-size:14px;animation:in .2s}.t.e{background:var(--er)}
@keyframes in{from{opacity:0;transform:translateY(8px)}}
#ban{display:none;background:var(--er);color:#fff;padding:10px 24px;font-size:14px;font-family:ui-monospace,monospace}
@media print{
  body{background:#fff;color:#000;font-size:12px}
  header,.tabs,.bar,.fbar,.foot,#toast,#ban,td.act,th:last-child,button,.row{display:none!important}
  main{max-width:none;margin:0;padding:0}
  .card{border:0;box-shadow:none}
  .printhead{display:block}
  th,td{padding:6px 8px;border-bottom:1px solid #ccc;color:#000}
  .sumbar{print-color-adjust:exact;-webkit-print-color-adjust:exact;background:#5b5bf0!important}
  dialog[open]{position:static;box-shadow:none;width:100%;max-width:none}
  dialog::backdrop{display:none}
  .sumout{max-height:none;overflow:visible}
}
</style></head><body>
<div id="ban"></div>
<header><h1 id="ttl">Detoprox</h1><span class="sp"></span><span id="who"></span><a href="/docs">API docs</a><a href="/client.ts" download="client.ts">client.ts</a></header>
<main><div class="tabs" id="tabs"></div><div class="printhead" id="phead"></div><div class="card"><div class="bar">
<input id="q" type="search" placeholder="Buscar…" style="min-width:200px"><button class="gh" id="flt" title="Filtros por campo">Filtros</button><span class="sp"></span><span class="mu" id="cnt"></span><button class="gh" id="rsm" title="Totales y agrupación">Resumen</button><button class="gh" id="prt" title="Imprimir informe">Imprimir</button><button class="gh" id="exp" title="Descargar CSV">Exportar CSV</button><button class="gh" id="imp" title="Importar CSV con encabezado">Importar CSV</button><input type="file" id="file" accept=".csv,text/csv" hidden><button class="pr" id="new">+ Nuevo</button></div>
<div class="fbar" id="fbar"></div>
<div class="wrap"><table><thead id="th"></thead><tbody id="tb"></tbody></table></div><div id="emp"></div>
<div class="foot"><button class="gh sm" id="prev">← Anterior</button><button class="gh sm" id="nxt">Siguiente →</button><span class="sp"></span><span id="pg"></span></div></div></main>
<dialog id="dlg"><form method="dialog" id="frm" novalidate></form></dialog><dialog id="sumdlg" style="width:min(780px,95vw)"><form method="dialog" id="sumfrm"></form></dialog><div id="toast"></div>
<script>
const $=s=>document.querySelector(s);
function el(t,p,...k){const e=document.createElement(t);for(const[a,v]of Object.entries(p||{})){if(a==='class')e.className=v;else if(a.startsWith('on'))e.addEventListener(a.slice(2),v);else if(v!==false&&v!=null)e.setAttribute(a,v===true?'':v)}for(const c of k.flat())if(c!=null)e.append(c.nodeType?c:document.createTextNode(c));return e}
const S={schema:null,mi:0,page:0,size:10,order:'id',desc:true,q:'',filters:{},fltOpen:false,ver:null,refs:{},refTotal:{}};
const M=()=>S.schema.models[S.mi];
function toast(m,err){const t=el('div',{class:'t'+(err?' e':'')},m);$('#toast').append(t);setTimeout(()=>t.remove(),3200)}
const hdr=(h={})=>{const t=sessionStorage.getItem('dpxToken');if(t)h['Authorization']='Bearer '+t;return h};
function askToken(msg){return new Promise(res=>{const d=document.createElement('dialog');let tokenMode=false;
const u=el('input',{type:'text',placeholder:'Usuario',autocomplete:'username',autocapitalize:'off',spellcheck:'false'});
const pw=el('input',{type:'password',placeholder:'Contraseña',autocomplete:'current-password'});
const tk=el('input',{type:'password',placeholder:'Token de API',autocomplete:'off',style:'display:none'});
const er=el('p',{class:'er'},msg||'');
const sw=el('a',{class:'lnk',onclick:()=>{tokenMode=!tokenMode;u.style.display=pw.style.display=tokenMode?'none':'';tk.style.display=tokenMode?'':'none';sw.textContent=tokenMode?'Entrar con usuario y contraseña':'Usar un token de API';er.textContent='';(tokenMode?tk:u).focus()}},'Usar un token de API');
const go=el('button',{type:'submit',class:'pr'},'Entrar');
const f=el('form',{method:'dialog'},el('h2',{},'Acceso protegido'),el('p',{class:'mu'},'Este servidor pide identificarte. La sesión se guarda solo en esta pestaña.'),u,pw,tk,er,el('div',{class:'row'},sw,el('button',{type:'button',class:'gh',onclick:()=>{d.close();res(null)}},'Cancelar'),go));
f.onsubmit=async e=>{e.preventDefault();if(tokenMode){d.close();res(tk.value.trim());return}
go.disabled=true;er.textContent='';
try{const r=await fetch('/_login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({user:u.value.trim(),password:pw.value})});const j=await r.json().catch(()=>({}));
if(r.ok){d.close();res(j.token)}else{er.textContent=(j.error&&j.error.message)||'No se pudo entrar';pw.value='';pw.focus()}}catch(x){er.textContent='No se pudo conectar con el servidor'}
go.disabled=false};
d.append(f);document.body.append(d);d.addEventListener('close',()=>d.remove());d.showModal();u.focus()})}
let asking=null;const ensureToken=m=>asking||(asking=askToken(m).finally(()=>{asking=null}));
async function authed(path,opts={},tries=0){const r=await fetch(path,{...opts,headers:hdr(opts.headers||{})});if(r.status===401&&tries<3){const bad=!!sessionStorage.getItem('dpxToken');sessionStorage.removeItem('dpxToken');const t=await ensureToken(bad?'Tu sesión caducó o el token ya no vale. Entra de nuevo.':(tries>0?'Token incorrecto. Inténtalo de nuevo.':null));if(t){sessionStorage.setItem('dpxToken',t);return authed(path,opts,tries+1)}}return r}
async function api(method,path,body){const r=await authed(path,{method,headers:body?{'Content-Type':'application/json'}:{},body:body?JSON.stringify(body):undefined});if(r.status===204)return null;const j=await r.json().catch(()=>({}));if(!r.ok){const e=new Error(j.error?.message||('HTTP '+r.status));e.details=j.error?.details||[];e.status=r.status;throw e}return j}
async function loadSchema(){S.schema=await api('GET','/_schema');S.ver=S.schema.version;$('#ttl').textContent=S.schema.app;document.title=S.schema.app+' · Detoprox';if(S.mi>=S.schema.models.length)S.mi=0;try{S.me=await api('GET','/_me')}catch(e){S.me=null}whoBar();tabs();await load()}
function tabs(){const t=$('#tabs');t.replaceChildren(...S.schema.models.map((m,i)=>el('button',{class:'tab'+(i===S.mi?' on':''),onclick:()=>{S.mi=i;S.page=0;S.order='id';S.desc=true;S.q='';S.filters={};$('#q').value='';tabs();load()}},m.name)))}
function flowOf(n){return((M()&&M().flows)||[]).find(x=>x.field===n)}
function can(a,route){const r=route||M().route;const c=S.me&&S.me.can&&S.me.can[r];return !c||c[a]!==false}
function deny(to){const c=S.me&&S.me.can&&S.me.can[M().route];return !!(c&&(c.denyEnter||[]).includes(to))}
function whoBar(){const w=$('#who');w.replaceChildren();
 const canAudit=!S.me||!S.me.auth||S.me.super||S.me.role==='admin';
 if(canAudit)w.append(el('a',{class:'out',id:'audBtn',onclick:showAudit},'Auditoría'));
 if(S.me&&S.me.auth){w.append(el('span',{class:'chip',title:'Tu sesión'},S.me.name+' · '+S.me.role));
  if(S.me.session)w.append(el('a',{class:'out',onclick:showPasswd},'Contraseña'));
  w.append(el('a',{class:'out',onclick:()=>{const t=sessionStorage.getItem('dpxToken');fetch('/_logout',{method:'POST',headers:t?{Authorization:'Bearer '+t}:{}}).finally(()=>{sessionStorage.removeItem('dpxToken');location.reload()})}},'Salir'))}}
function showPasswd(){const d=document.createElement('dialog');
 const cur=el('input',{type:'password',placeholder:'Contraseña actual',autocomplete:'current-password',required:true});
 const nw=el('input',{type:'password',placeholder:'Nueva contraseña (mín. 10 caracteres)',autocomplete:'new-password',required:true});
 const er=el('div',{class:'er'});
 const f=el('form',{method:'dialog'},el('h2',{},'Cambiar contraseña'),cur,nw,er,el('div',{class:'row'},el('button',{type:'button',class:'gh',onclick:()=>d.close()},'Cancelar'),el('button',{type:'submit',class:'pr'},'Guardar')));
 f.onsubmit=async e=>{e.preventDefault();er.textContent='';
  try{const res=await api('POST','/_password',{currentPassword:cur.value,newPassword:nw.value});sessionStorage.setItem('dpxToken',res.token);d.close();toast('Contraseña actualizada')}
  catch(err){er.textContent=(err.details&&err.details[0]&&err.details[0].message)||err.message}};
 d.append(f);document.body.append(d);d.addEventListener('close',()=>d.remove());d.showModal();cur.focus()}
function showAudit(){const d=document.createElement('dialog');d.style.width='min(880px,95vw)';
 const actor=el('input',{placeholder:'Filtrar actor…',style:'max-width:160px'});
 const act=el('select',{style:'max-width:210px'},el('option',{value:''},'(todas las acciones)'),...['login','login_failed','logout','password_change','create','update','transition','delete','import'].map(a=>el('option',{value:a},a)));
 const out=el('div',{class:'sumout'});
 async function run(){const qs=new URLSearchParams({limit:'50'});if(actor.value.trim())qs.set('actor',actor.value.trim());if(act.value)qs.set('action',act.value);
  try{const r=await api('GET','/api/_audit?'+qs);
   if(!r.data.length){out.replaceChildren(el('div',{class:'empty'},'Sin eventos registrados.'));return}
   out.replaceChildren(el('table',{},el('thead',{},el('tr',{},['Fecha (UTC)','Actor','Rol','IP','Acción','Recurso','ID','Detalle'].map(h=>el('th',{style:'cursor:default'},h)))),
    el('tbody',{},...r.data.map(x=>el('tr',{},el('td',{},x.ts.replace('T',' ').slice(0,19)),el('td',{},x.actor),el('td',{},x.role||'—'),el('td',{},x.ip),el('td',{},el('span',{class:'pill st'},x.action)),el('td',{},x.resource),el('td',{},x.record_id==null?'—':'#'+x.record_id),el('td',{},x.detail||''))))))}
  catch(e){out.replaceChildren(el('div',{class:'empty'},e.message))}}
 actor.oninput=run;act.onchange=run;
 const f=el('form',{method:'dialog'},el('h2',{},'Registro de auditoría'),el('div',{class:'sumctl'},actor,act,el('button',{type:'button',class:'gh sm',onclick:run},'Actualizar')),out,el('div',{class:'row'},el('button',{type:'button',class:'gh',onclick:()=>d.close()},'Cerrar')));
 d.append(f);document.body.append(d);d.addEventListener('close',()=>d.remove());d.showModal();run()}
function activeFilterCount(){return Object.values(S.filters).filter(v=>v!==''&&v!=null).length}
function applyFilterParams(qs){for(const[k,v]of Object.entries(S.filters))if(v!==''&&v!=null)qs.set(k,v)}
function updatePrintHead(){const m=M(),fs=Object.entries(S.filters).filter(([,v])=>v!==''&&v!=null).map(([k,v])=>k+'='+v);if(S.q)fs.unshift('buscar="'+S.q+'"');$('#phead').replaceChildren(el('h2',{},S.schema.app+' — '+m.name),el('div',{},'Fecha: '+new Date().toLocaleString()+(fs.length?' · Filtros: '+fs.join(', '):'')))}
function renderFilterBar(){const m=M(),fb=$('#fbar');const n=activeFilterCount();$('#flt').textContent=n?'Filtros ('+n+')':'Filtros';fb.classList.toggle('open',S.fltOpen);if(!S.fltOpen)return;
 const ctrls=[];
 const setF=(k,v)=>{if(v===''||v==null)delete S.filters[k];else S.filters[k]=v;S.page=0;load()};
 for(const f of m.fields){
  const flab=f.name+(f.computed?' (ƒ)':'');
  if(f.type==='enum'){const s=el('select',{onchange:e=>setF(f.name,e.target.value)},el('option',{value:''},'(todos)'),...f.values.map(o=>el('option',{value:o,selected:S.filters[f.name]===o},o)));ctrls.push(el('label',{class:'fctl'},flab,s))}
  else if(f.type==='bool'){const s=el('select',{onchange:e=>setF(f.name,e.target.value)},el('option',{value:''},'(todos)'),el('option',{value:'true',selected:S.filters[f.name]==='true'},'Sí'),el('option',{value:'false',selected:S.filters[f.name]==='false'},'No'));ctrls.push(el('label',{class:'fctl'},flab,s))}
  else if(f.type==='ref'){const mp=S.refs[f.refRoute]||new Map();const s=el('select',{onchange:e=>setF(f.name,e.target.value)},el('option',{value:''},'(todos)'));mp.forEach((lab,rid)=>s.append(el('option',{value:String(rid),selected:S.filters[f.name]===String(rid)},lab)));ctrls.push(el('label',{class:'fctl'},flab,s))}
  else if(f.type==='date'||f.type==='datetime'||f.type==='int'||f.type==='decimal'){
   const tp=f.type==='date'?'date':f.type==='datetime'?'datetime-local':'number';
   const i1=el('input',{type:tp,placeholder:'desde',value:S.filters[f.name+'_gte']||'',step:f.type==='decimal'?'any':null,onchange:e=>setF(f.name+'_gte',e.target.value)});
   const i2=el('input',{type:tp,placeholder:'hasta',value:S.filters[f.name+'_lte']||'',step:f.type==='decimal'?'any':null,onchange:e=>setF(f.name+'_lte',e.target.value)});
   ctrls.push(el('div',{class:'fctl'},el('span',{},flab+' (desde / hasta)'),el('div',{class:'fpair'},i1,i2)))
  }}
 if(n)ctrls.push(el('button',{class:'gh sm',type:'button',onclick:()=>{S.filters={};S.page=0;load()}},'Limpiar filtros'));
 fb.replaceChildren(...(ctrls.length?ctrls:[el('span',{class:'mu'},'Este modelo no tiene filtros por campo; usa la búsqueda de texto.')]))}
function relBtns(r){const ch=(M().children)||[];return ch.filter(c=>can('read',c.route)).map(c=>el('button',{class:'gh sm rel',title:'Ver '+c.model+' relacionados',onclick:()=>{const idx=S.schema.models.findIndex(x=>x.route===c.route);if(idx<0)return;S.mi=idx;S.page=0;S.order='id';S.desc=true;S.q='';$('#q').value='';S.filters={[c.field]:String(r.id)};S.fltOpen=true;tabs();load()}},c.model))}
function canRow(a,r){if(!can(a))return false;const c=S.me&&S.me.can&&S.me.can[M().route];if(c&&(c.ownOnly||[]).includes(a)&&c.ownerField)return !!(S.me.name&&r[c.ownerField]===S.me.name);return true}
function transBtns(r){if(!canRow('update',r))return[];return((M().flows)||[]).flatMap(fl=>(fl.next[r[fl.field]]||[]).filter(to=>!deny(to)).map(to=>el('button',{class:'gh sm st',title:'Pasar a '+to,onclick:()=>move(r,fl,to)},'→ '+to)))}
async function move(r,fl,to){try{await api('PUT','/api/'+M().route+'/'+r.id,{[fl.field]:to});toast('Pasó a '+to);load()}catch(e){toast((e.details&&e.details[0]&&e.details[0].message)||e.message,1)}}
function cell(f,v){if(v===null||v===undefined)return el('span',{class:'mu'},'—');if(f.type==='enum'&&flowOf(f.name))return el('span',{class:'pill st'},String(v));if(f.type==='ref'){const mp=S.refs[f.refRoute];return mp&&mp.get(v)?mp.get(v):'#'+v}if(f.type==='bool')return el('span',{class:'pill '+(v?'y':'n')},v?'Sí':'No');if(f.type==='decimal')return Number(v).toLocaleString(undefined,{minimumFractionDigits:2,maximumFractionDigits:6});return String(v)}
function refLabel(tm,r){if(!tm||!r)return r?'#'+r.id:'';let fs=tm.fields.filter(x=>x.type==='text'&&!x.owner);if(!fs.length)fs=tm.fields.filter(x=>x.type==='text'||x.type==='enum');const parts=[];for(const x of fs){const v=r[x.name];if(v!==null&&v!==undefined&&String(v).trim()!==''){const s=String(v).trim();parts.push(s.length>42?s.slice(0,41)+'…':s);if(parts.length>=2)break}}return'#'+r.id+(parts.length?' · '+parts.join(' · '):'')}
async function loadRefs(m){for(const f of m.fields)if(f.type==='ref'&&f.refRoute){try{const d=await api('GET','/api/'+f.refRoute+'?limit=200&order=id');const tm=S.schema.models.find(x=>x.route===f.refRoute);S.refTotal[f.refRoute]=d.total!=null?d.total:d.data.length;S.refs[f.refRoute]=new Map(d.data.map(r=>[r.id,refLabel(tm,r)]))}catch(e){}}}
async function ensureVisibleRefs(m,rows){const tasks=[];for(const f of m.fields){if(f.type!=='ref'||!f.refRoute)continue;const tm=S.schema.models.find(x=>x.route===f.refRoute);const mp=S.refs[f.refRoute]||(S.refs[f.refRoute]=new Map());const miss=[...new Set(rows.map(r=>r[f.name]).filter(id=>id!=null&&!mp.has(id)))].slice(0,25);for(const rid of miss)tasks.push(api('GET','/api/'+f.refRoute+'/'+rid).then(rec=>{if(rec&&rec.id!=null)mp.set(rec.id,refLabel(tm,rec))}).catch(()=>{}))}if(tasks.length)await Promise.all(tasks)}
async function load(){const m=M();$('#new').style.display=can('create')?'':'none';$('#imp').style.display=can('create')?'':'none';$('#exp').style.display=can('read')?'':'none';$('#rsm').style.display=can('read')?'':'none';await loadRefs(m);renderFilterBar();updatePrintHead();const ord=(S.desc?'-':'')+S.order;const qs=new URLSearchParams({limit:S.size,offset:S.page*S.size,order:ord});if(S.q)qs.set('search',S.q);applyFilterParams(qs);
 const cols=[{name:'id',type:'int'},...m.fields];
 $('#th').replaceChildren(el('tr',{},cols.map(c=>el('th',{title:c.computed?'Calculado: '+c.expr:null,onclick:()=>{if(S.order===c.name)S.desc=!S.desc;else{S.order=c.name;S.desc=false}load()}},c.name+(c.computed?' ƒ':'')+(S.order===c.name?(S.desc?' ▼':' ▲'):''))),el('th',{})));
 let d;try{d=await api('GET','/api/'+m.route+'?'+qs)}catch(e){$('#tb').replaceChildren();$('#emp').replaceChildren(el('div',{class:'empty'},el('b',{},'No se pudo cargar '+m.name),e.message));toast(e.message,1);return}
 await ensureVisibleRefs(m,d.data);
 $('#tb').replaceChildren(...d.data.map(r=>el('tr',{},cols.map(c=>el('td',{},cell(c,r[c.name]))),el('td',{class:'act'},...relBtns(r),...transBtns(r),canRow('update',r)?el('button',{class:'gh sm',onclick:()=>form(r)},'Editar'):null,canRow('delete',r)?el('button',{class:'dn sm',onclick:()=>del(r)},'Borrar'):null))));
 $('#emp').replaceChildren(d.data.length?'':el('div',{class:'empty'},el('b',{},S.q||activeFilterCount()?'Sin resultados':'Aún no hay datos'),S.q||activeFilterCount()?'Prueba ajustando la búsqueda o los filtros.':'Pulsa “+ Nuevo” para crear el primer registro de '+m.name+'.'));
 const pages=Math.max(1,Math.ceil(d.total/S.size));$('#cnt').textContent=d.total+' registro'+(d.total===1?'':'s');$('#pg').textContent='Página '+(S.page+1)+' de '+pages;
 $('#prev').disabled=S.page<=0;$('#nxt').disabled=S.page+1>=pages}
function input(f,v){const id='f_'+f.name;if(f.type==='bool')return el('input',{type:'checkbox',id,name:f.name,checked:v===undefined?f.default===true:!!v});
 if(f.type==='enum'){const s=el('select',{id,name:f.name});const fl=flowOf(f.name);const vals=fl?(v===undefined?[fl.initial]:v===null?f.values:[v,...(fl.next[v]||[])]):f.values;if(!fl&&(!f.required||v==null))s.append(el('option',{value:''},f.required?'Selecciona…':'—'));vals.forEach(o=>s.append(el('option',{value:o,selected:(v===undefined?f.default===o:v===o)},o)));return s}
 if(f.type==='ref'){const tm=S.schema.models.find(x=>x.route===f.refRoute);const s=el('select',{id,name:f.name});
  const fill=(mp,selVal)=>{const keep=selVal==null?'':String(selVal);s.replaceChildren(el('option',{value:''},f.required?'Selecciona…':'—'));let seen=false;mp.forEach((lab,rid)=>{const isSel=keep!==''&&String(rid)===keep;if(isSel)seen=true;s.append(el('option',{value:String(rid),selected:isSel},lab))});if(keep!==''&&!seen){const known=S.refs[f.refRoute]&&S.refs[f.refRoute].get(Number(keep));s.append(el('option',{value:keep,selected:true},known||'#'+keep))}};
  const base=S.refs[f.refRoute]||new Map();fill(base,v);
  if(v!=null&&v!==''&&!base.has(Number(v))){api('GET','/api/'+f.refRoute+'/'+v).then(rec=>{if(rec&&rec.id!=null){const mp=S.refs[f.refRoute]||(S.refs[f.refRoute]=new Map());const lab=refLabel(tm,rec);mp.set(rec.id,lab);const op=[...s.options].find(o=>o.value===String(rec.id));if(op)op.textContent=lab;else if(s.value===String(rec.id))fill(mp,rec.id)}}).catch(()=>{})}
  const tot=S.refTotal[f.refRoute]||0;if(tot<=15&&base.size>=tot)return s;
  let tmr;const sq=el('input',{type:'search',class:'refq',placeholder:'Buscar en '+(tm?tm.name:f.refRoute)+'…',oninput:e=>{clearTimeout(tmr);const q=e.target.value.trim();tmr=setTimeout(async()=>{const keep=s.value;try{const qs=new URLSearchParams({limit:'200',order:'id'});if(q)qs.set('search',q);const d=await api('GET','/api/'+f.refRoute+'?'+qs);const mp=new Map(d.data.map(r=>[r.id,refLabel(tm,r)]));const cache=S.refs[f.refRoute]||(S.refs[f.refRoute]=new Map());mp.forEach((lab,rid)=>cache.set(rid,lab));fill(mp,keep)}catch(err){}},220)}});
  return el('div',{class:'refbox'},sq,s)}
 const a={id,name:f.name,value:v==null?(v===undefined&&f.default!==undefined?f.default:''):v};
 if(f.type==='int'||f.type==='decimal'){a.type='number';a.step=f.type==='int'?'1':'any';if(f.min!==undefined)a.min=f.min;if(f.max!==undefined)a.max=f.max}else if(f.type==='date'||f.type==='datetime'){a.type=f.type==='date'?'date':'datetime-local';if(typeof a.value==='string')a.value=a.value.slice(0,f.type==='date'?10:16)}else{a.type='text';if(f.maxlen)a.maxlength=f.maxlen}if(f.owner&&S.me&&S.me.auth&&!S.me.super&&S.me.role!=='admin')a.disabled=true;return el('input',a)}
function hint(f){const h=[];if(f.owner)h.push('propietario');if(f.required)h.push('obligatorio');if(f.unique)h.push('único');if(f.min!==undefined)h.push('mín '+f.min);if(f.max!==undefined)h.push('máx '+f.max);if(f.minlen)h.push('mín '+f.minlen+' car.');return h.length?el('small',{},' · '+h.join(' · ')):null}
function form(row){const m=M(),dlg=$('#dlg'),frm=$('#frm');const errs={};const fer=el('div',{class:'er'});
 const ef=m.fields.filter(f=>!f.computed);const fields=ef.map(f=>{const er=el('div',{class:'er'});errs[f.name]=er;const ownDef=f.owner&&S.me&&S.me.auth?S.me.name:undefined;const pre=(!row&&f.type==='ref'&&S.filters[f.name])?Number(S.filters[f.name]):(!row&&ownDef?ownDef:undefined);return el('label',{class:'f',for:'f_'+f.name},el('span',{},f.name,hint(f)),input(f,row?row[f.name]:pre),er)});
 frm.replaceChildren(el('h2',{},(row?'Editar ':'Nuevo ')+m.name),...fields,fer,el('div',{class:'row'},el('button',{type:'button',class:'gh',onclick:()=>dlg.close()},'Cancelar'),el('button',{type:'submit',class:'pr'},'Guardar')));
 frm.onsubmit=async ev=>{ev.preventDefault();const body={};for(const f of ef){const i=frm.elements[f.name];if(i.disabled)continue;if(f.type==='bool')body[f.name]=i.checked;else if(i.value===''){if(row||!f.required)body[f.name]=null;else if(!f.defaultSet){}}else body[f.name]=(f.type==='int'||f.type==='decimal'||f.type==='ref')?Number(i.value):i.value}
  for(const f of ef){if(body[f.name]===null&&(f.required||f.owner))delete body[f.name]}
  Object.values(errs).forEach(e=>e.textContent='');fer.textContent='';
  try{await api(row?'PUT':'POST','/api/'+m.route+(row?'/'+row.id:''),body);dlg.close();toast(row?'Cambios guardados':'Creado');load()}
  catch(e){if(e.details&&e.details.length){const unmapped=[];e.details.forEach(d=>{if(errs[d.field])errs[d.field].textContent=d.message;else unmapped.push(d.message)});if(unmapped.length){fer.textContent=unmapped.join(' · ');toast(unmapped[0],1)}else if(!e.details.some(d=>errs[d.field])){fer.textContent=e.message;toast(e.message,1)}}else{fer.textContent=e.message;toast(e.message,1)}}};
 dlg.showModal();const first=frm.querySelector('input:not(.refq),select,textarea');if(first)first.focus()}
async function del(r){if(!confirm('¿Borrar el registro #'+r.id+'?'))return;try{await api('DELETE','/api/'+M().route+'/'+r.id);toast('Eliminado');if(S.page>0&&$('#tb').children.length===1)S.page--;load()}catch(e){toast(e.message,1)}}
async function showSummary(){const m=M(),dlg=$('#sumdlg'),frm=$('#sumfrm');
 const groups=m.fields.filter(f=>['enum','text','bool','ref','date','datetime','int'].includes(f.type));const nums=m.fields.filter(f=>f.type==='int'||f.type==='decimal');
 const fmt=v=>v===null||v===undefined?'—':(typeof v==='number'?v.toLocaleString(undefined,{maximumFractionDigits:2}):String(v));
 const gsel=el('select',{},el('option',{value:''},'(sin agrupar)'),...groups.map(f=>el('option',{value:f.name},'Agrupar por '+f.name+(f.computed?' (ƒ)':''))));
 const dflt=groups.find(f=>['enum','bool','ref'].includes(f.type)&&!f.computed)||groups.find(f=>['enum','bool','ref'].includes(f.type))||groups[0];if(dflt)gsel.value=dflt.name;
 const bsel=el('select',{style:'display:none'},el('option',{value:'day'},'por día'),el('option',{value:'month'},'por mes'),el('option',{value:'year'},'por año'));bsel.value='month';
 const avail=[{id:'count',fn:null,field:null,key:'count',label:'Registros'},...nums.flatMap(f=>[{id:'sum:'+f.name,fn:'sum',field:f.name,key:'sum_'+f.name,label:'Suma '+f.name+(f.computed?' (ƒ)':'')},{id:'avg:'+f.name,fn:'avg',field:f.name,key:'avg_'+f.name,label:'Prom. '+f.name+(f.computed?' (ƒ)':'')}])];
 const sel=new Set(['count']);nums.slice(0,2).forEach(f=>sel.add('sum:'+f.name));
 let primary=nums.length?'sum_'+nums[0].name:'count',orderCol=null,orderDesc=true;
 const activeList=()=>avail.filter(x=>sel.has(x.id));
 const chips=el('div',{class:'mchips'},el('span',{class:'mu',style:'font-size:12px'},'Métricas:'),...avail.map(mt=>{
  const cb=el('input',{type:'checkbox',checked:sel.has(mt.id)});
  const lb=el('label',{class:'mchip'+(sel.has(mt.id)?' on':'')},cb,mt.label);
  cb.onchange=()=>{
   if(!cb.checked&&sel.size<=1){cb.checked=true;return}
   if(cb.checked){const nonCnt=avail.filter(x=>x.fn&&sel.has(x.id)).length;if(mt.fn&&nonCnt>=10){cb.checked=false;toast('Máximo 10 métricas por resumen',1);return}sel.add(mt.id)}else sel.delete(mt.id);
   lb.classList.toggle('on',cb.checked);
   const act=activeList();if(!act.some(x=>x.key===primary))primary=act[0].key;
   if(orderCol&&orderCol!=='group'&&!act.some(x=>x.key===orderCol)){orderCol=null}
   run()};
  return lb}));
 const out=el('div',{class:'sumout'});
 async function run(){const gf=groups.find(f=>f.name===gsel.value);const isDate=gf&&(gf.type==='date'||gf.type==='datetime');bsel.style.display=isDate?'':'none';
  const active=activeList();const qs=new URLSearchParams();if(gf)qs.set('group',gf.name+(isDate?':'+bsel.value:''));
  const sums=active.filter(x=>x.fn==='sum').map(x=>x.field),avgs=active.filter(x=>x.fn==='avg').map(x=>x.field);
  if(sums.length)qs.set('sum',sums.join(','));if(avgs.length)qs.set('avg',avgs.join(','));
  const barKey=active.some(x=>x.key===primary)?primary:active[0].key;
  const effOrd=orderCol==='group'?'group':(active.some(x=>x.key===orderCol)?orderCol:(isDate?'group':barKey));
  const effDesc=orderCol===null?!isDate:orderDesc;
  qs.set('order',(effDesc?'-':'')+effOrd);if(S.q)qs.set('search',S.q);applyFilterParams(qs);
  let d;try{d=await api('GET','/api/'+m.route+'/summary?'+qs)}catch(e){out.replaceChildren(el('div',{class:'empty'},e.message));return}
  if(!d.rows.length){out.replaceChildren(el('div',{class:'empty'},'Sin datos para resumir.'));return}
  const vals=d.rows.map(r=>Math.max(0,Number(r[barKey])||0)),mx=Math.max(1,...vals);
  const lab=v=>v===null?el('span',{class:'mu'},'(vacío)'):gf&&gf.type==='bool'?(v?'Sí':'No'):gf&&gf.type==='ref'&&S.refs[gf.refRoute]&&S.refs[gf.refRoute].get(v)?S.refs[gf.refRoute].get(v):String(v);
  const arrow=k=>effOrd===k?(effDesc?' ▼':' ▲'):'';
  const hdrs=el('tr',{},
   el('th',{onclick:()=>{if(effOrd==='group')orderDesc=!effDesc;else{orderCol='group';orderDesc=false}run()}},(gf?gf.name:'Todos')+arrow('group')),
   el('th',{style:'width:28%;cursor:default'},''),
   ...active.map(mt=>el('th',{style:'text-align:right',title:'Ordenar y mostrar barra por '+mt.label,onclick:()=>{primary=mt.key;if(effOrd===mt.key)orderDesc=!effDesc;else{orderCol=mt.key;orderDesc=true}run()}},mt.label+arrow(mt.key))));
  const bodyRows=d.rows.map((r,i)=>el('tr',{},el('td',{},gf?lab(r[gf.name]):'Todos'),el('td',{style:'width:28%'},el('div',{class:'sumbar',style:'width:'+Math.round(100*vals[i]/mx)+'%'})),...active.map(mt=>el('td',{style:'text-align:right'},fmt(r[mt.key])))));
  const footRow=el('tr',{class:'sumtotrow'},el('td',{},'Total'),el('td',{}),...active.map(mt=>el('td',{style:'text-align:right'},fmt(d.total[mt.key]))));
  const fNote=[];if(S.q)fNote.push('búsqueda «'+S.q+'»');if(activeFilterCount())fNote.push(activeFilterCount()+' filtro(s)');
  out.replaceChildren(el('table',{},el('thead',{},hdrs),el('tbody',{},...bodyRows),el('tfoot',{},footRow)),
   el('div',{class:'sumtot'},'Total: '+fmt(d.total.count)+' registro'+(d.total.count===1?'':'s')+(fNote.length?' · '+fNote.join(' · '):'')))}
 gsel.onchange=()=>{orderCol=null;run()};bsel.onchange=run;
 frm.replaceChildren(el('h2',{},'Resumen de '+m.name),el('div',{class:'sumctl'},gsel,bsel),chips,out,el('div',{class:'row'},el('button',{type:'button',class:'gh',onclick:()=>window.print()},'Imprimir'),el('button',{type:'button',class:'gh',onclick:()=>dlg.close()},'Cerrar')));
 dlg.showModal();run()}
$('#rsm').onclick=showSummary;
$('#prt').onclick=()=>{updatePrintHead();window.print()};
$('#flt').onclick=()=>{S.fltOpen=!S.fltOpen;renderFilterBar()};
$('#exp').onclick=async()=>{const m=M();const qs=new URLSearchParams({format:'csv',order:(S.desc?'-':'')+S.order});if(S.q)qs.set('search',S.q);applyFilterParams(qs);const r=await authed('/api/'+m.route+'?'+qs);if(!r.ok){toast('No se pudo exportar ('+r.status+')',1);return}const u=URL.createObjectURL(await r.blob());const a=el('a',{href:u,download:m.route+'.csv'});document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(u),1000)};
$('#imp').onclick=()=>$('#file').click();
$('#file').onchange=async e=>{const f=e.target.files[0];e.target.value='';if(!f)return;const txt=await f.text();try{const r=await authed('/api/'+M().route+'/import',{method:'POST',headers:{'Content-Type':'text/csv'},body:txt});const j=await r.json();if(!r.ok){const d=(j.error.details||[]).slice(0,3).map(x=>(x.row?'fila '+x.row+': ':'')+(x.field?x.field+' ':'')+x.message).join(' | ');toast((j.error.message||'Error')+(d?' — '+d:''),1);return}toast(j.inserted+' registros importados');S.page=0;load()}catch(err){toast(err.message,1)}};
$('#new').onclick=()=>form();$('#prev').onclick=()=>{S.page--;load()};$('#nxt').onclick=()=>{S.page++;load()};
let tm;$('#q').oninput=e=>{clearTimeout(tm);tm=setTimeout(()=>{S.q=e.target.value.trim();S.page=0;load()},250)};
async function pollStatus(){if(document.visibilityState==='hidden'||asking||!S.schema)return;try{const r=await fetch('/_status',{headers:hdr()});if(!r.ok)return;const s=await r.json();const b=$('#ban');if(s.error){b.style.display='block';b.textContent='⚠ '+s.error}else b.style.display='none';if(S.ver!==null&&s.version!==S.ver){await loadSchema();toast('Modelo actualizado desde el .dpx')}}catch(e){}}
setInterval(pollStatus,2000);
document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='visible')pollStatus()});
loadSchema().catch(e=>toast(e.message,1));
</script></body></html>)DPXHTML";

static const char* DOCS_HTML = R"DPXHTML(<!doctype html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>API · Detoprox</title>
<style>
:root{--bg:#f6f7fb;--card:#fff;--tx:#161a23;--mu:#6b7280;--bd:#e4e7ee;--ac:#5b5bf0}
@media(prefers-color-scheme:dark){:root{--bg:#0e1017;--card:#171a24;--tx:#e8eaf2;--mu:#8b92a6;--bd:#272b3a}}
*{box-sizing:border-box}body{margin:0;font:15px/1.5 system-ui,sans-serif;background:var(--bg);color:var(--tx)}
header{padding:18px 24px;background:linear-gradient(120deg,#5b5bf0,#7c3aed);color:#fff;display:flex;gap:14px;align-items:center}header h1{margin:0;font-size:18px}header a{color:#fff;font-size:13px}
main{max-width:900px;margin:22px auto;padding:0 16px;display:grid;gap:12px}
.op{background:var(--card);border:1px solid var(--bd);border-radius:12px;overflow:hidden}
.hd{display:flex;gap:12px;align-items:center;padding:12px 14px;cursor:pointer}.hd code{font-size:14px}.hd span{color:var(--mu);font-size:13px}
.m{min-width:64px;text-align:center;padding:3px 0;border-radius:6px;color:#fff;font-weight:700;font-size:12px}
.GET{background:#2563eb}.POST{background:#16a34a}.PUT{background:#d97706}.DELETE{background:#dc2626}
.bd{display:none;padding:14px;border-top:1px solid var(--bd);gap:10px}.op.open .bd{display:grid}
input,textarea{font:13px ui-monospace,monospace;color:var(--tx);background:var(--bg);border:1px solid var(--bd);border-radius:8px;padding:7px 10px;width:100%}
label{font-size:12px;color:var(--mu);display:grid;gap:3px}textarea{min-height:90px}
button{border:0;background:var(--ac);color:#fff;font-weight:600;padding:8px 16px;border-radius:8px;cursor:pointer;justify-self:start}
pre{margin:0;background:var(--bg);border:1px solid var(--bd);border-radius:8px;padding:10px;overflow:auto;font-size:12.5px;max-height:320px}
h2{margin:14px 0 0;font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:var(--mu)}
</style></head><body><header><h1 id="t">API</h1><input id="tk" type="password" placeholder="Token (si el servidor lo exige)" autocomplete="off" style="max-width:240px;margin-left:auto"><a href="/" style="margin-left:0">← Volver a la app</a></header><main id="m"></main>
<script>
function el(t,p,...k){const e=document.createElement(t);for(const[a,v]of Object.entries(p||{})){if(a==='class')e.className=v;else if(a.startsWith('on'))e.addEventListener(a.slice(2),v);else if(v!=null)e.setAttribute(a,v)}for(const c of k.flat())if(c!=null)e.append(c.nodeType?c:document.createTextNode(c));return e}
function example(sc,spec){const r=sc.$ref?spec.components.schemas[sc.$ref.split('/').pop()]:sc;const o={};for(const[k,v]of Object.entries(r.properties||{})){if(v.readOnly)continue;o[k]=v.default!==undefined?v.default:v.type==='integer'?0:v.type==='number'?0:v.type==='boolean'?false:''}return JSON.stringify(o,null,2)}
{const tk=document.getElementById('tk');tk.value=sessionStorage.getItem('dpxToken')||'';tk.oninput=()=>sessionStorage.setItem('dpxToken',tk.value.trim())}
fetch('/openapi.json').then(r=>r.json()).then(spec=>{document.getElementById('t').textContent=spec.info.title;const m=document.getElementById('m');let tag='';
for(const[path,ops]of Object.entries(spec.paths))for(const[verb,op]of Object.entries(ops)){const V=verb.toUpperCase();const t=(op.tags||[''])[0];if(t!==tag){tag=t;m.append(el('h2',{},t))}
const inputs={};const ps=(op.parameters||[]);const fields=ps.map(p=>{const i=el('input',{placeholder:p.in==='path'?'obligatorio':'opcional'});inputs[p.name]=[p,i];return el('label',{},p.name+' ('+p.in+') — '+(p.description||''),i)});
let ta=null;if(op.requestBody){ta=el('textarea',{spellcheck:'false'});ta.value=example(op.requestBody.content['application/json'].schema,spec);fields.push(el('label',{},'cuerpo JSON',ta))}
const out=el('pre',{style:'display:none'});
const go=el('button',{onclick:async()=>{let u=path;const q=new URLSearchParams();for(const[n,[p,i]]of Object.entries(inputs)){if(p.in==='path')u=u.replace('{'+n+'}',encodeURIComponent(i.value));else if(i.value!=='')q.set(n,i.value)}
 const qs=q.toString();const th=sessionStorage.getItem('dpxToken');const r=await fetch(u+(qs?'?'+qs:''),{method:V,headers:Object.assign(ta?{'Content-Type':'application/json'}:{},th?{Authorization:'Bearer '+th}:{}),body:ta?ta.value:undefined});const txt=await r.text();let pretty=txt;try{pretty=JSON.stringify(JSON.parse(txt),null,2)}catch(e){}
 out.style.display='block';out.textContent=r.status+' '+r.statusText+'\n\n'+pretty}},'Probar');
const card=el('div',{class:'op'},el('div',{class:'hd',onclick:()=>card.classList.toggle('open')},el('span',{class:'m '+V},V),el('code',{},path),el('span',{},op.summary||'')),el('div',{class:'bd'},...fields,go,out));m.append(card)}});
</script></body></html>)DPXHTML";

}  // namespace dpx
