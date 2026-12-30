// Detoprox Studio — IDE web integrado (editor + diagnósticos + diseñador visual + IA + vista previa viva).
#pragma once

namespace dpx {

static const char* STUDIO_HTML = R"DPXSTUDIO(<!doctype html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Detoprox Studio</title>
<style>
:root{--bg:#0d1117;--pn:#161b22;--pn2:#0f141c;--bd:#2b3240;--tx:#e6edf3;--mu:#8b949e;--ac:#6366f1;--ac2:#8b5cf6;--ok:#22c55e;--er:#ef4444;--wa:#f59e0b}
@media(prefers-color-scheme:light){:root{--bg:#f4f6fb;--pn:#ffffff;--pn2:#f8f9fc;--bd:#dde2ec;--tx:#161a23;--mu:#64748b;--ac:#4f46e5;--ac2:#7c3aed}}
*{box-sizing:border-box}html,body{margin:0;height:100%;font:14px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx)}
body{display:flex;flex-direction:column}
header{display:flex;align-items:center;gap:10px;padding:10px 16px;background:linear-gradient(120deg,var(--ac),var(--ac2));color:#fff;flex-shrink:0;flex-wrap:wrap}
header h1{margin:0;font-size:16px;font-weight:700;letter-spacing:.2px}header .sp{flex:1}
header .pill{font-size:12px;padding:3px 10px;border-radius:999px;background:rgba(255,255,255,.18);max-width:280px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
header button,header a{color:#fff;background:rgba(255,255,255,.14);border:1px solid rgba(255,255,255,.32);border-radius:8px;padding:5px 11px;font:inherit;font-size:12.5px;font-weight:600;cursor:pointer;text-decoration:none}
header button:hover,header a:hover{background:rgba(255,255,255,.24)}
header button.save{background:#fff;color:var(--ac);border-color:#fff}
.split{flex:1;display:grid;grid-template-columns:1fr 1fr;min-height:0}
@media(max-width:960px){.split{grid-template-columns:1fr;grid-template-rows:1fr 1fr}}
.pane{display:flex;flex-direction:column;min-height:0;border-right:1px solid var(--bd);background:var(--pn)}
.pane:last-child{border-right:0}
.tabs{display:flex;gap:4px;padding:6px 10px;background:var(--pn2);border-bottom:1px solid var(--bd);align-items:center;flex-wrap:wrap}
.tab{border:0;background:transparent;color:var(--mu);padding:6px 12px;border-radius:7px;font:inherit;font-size:13px;font-weight:600;cursor:pointer}
.tab.on{background:var(--ac);color:#fff}
.body{flex:1;min-height:0;display:none;flex-direction:column;overflow:auto}
.body.on{display:flex}
.edwrap{flex:1;display:grid;grid-template-columns:44px 1fr;min-height:0;background:var(--bg);font:13.5px/1.55 ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.gutter{padding:12px 8px;text-align:right;color:var(--mu);background:var(--pn2);border-right:1px solid var(--bd);user-select:none;overflow:hidden;white-space:pre}
#ed{width:100%;height:100%;border:0;outline:0;resize:none;padding:12px;background:var(--bg);color:var(--tx);font:inherit;line-height:1.55;tab-size:2;white-space:pre;overflow:auto}
.diag{padding:9px 14px;border-top:1px solid var(--bd);font-size:13px;display:flex;gap:10px;align-items:center;flex-shrink:0;background:var(--pn2)}
.diag.ok{color:var(--ok)}.diag.er{color:var(--er)}
.diag button{margin-left:auto;background:var(--ac);color:#fff;border:0;border-radius:6px;padding:4px 10px;font-size:12px;cursor:pointer;font-weight:600}
.pad{padding:16px;display:grid;gap:14px;align-content:start}
.card{background:var(--bg);border:1px solid var(--bd);border-radius:12px;padding:14px;display:grid;gap:8px}
.card h3{margin:0;font-size:15px;display:flex;align-items:center;gap:8px}
.badge{font-size:11px;padding:2px 7px;border-radius:999px;background:rgba(99,102,241,.16);color:var(--ac);font-weight:600}
.badge.ref{background:rgba(245,158,11,.18);color:var(--wa)}
.badge.ok{background:rgba(34,197,94,.16);color:var(--ok)}
.fld{display:flex;gap:8px;align-items:center;font-size:13px;padding:5px 0;border-bottom:1px solid var(--bd)}
.fld:last-child{border-bottom:0}.fld code{font-family:ui-monospace,monospace}
.btn{border:1px solid var(--bd);background:var(--pn);color:var(--tx);border-radius:8px;padding:7px 12px;font:inherit;font-size:13px;font-weight:600;cursor:pointer}
.btn.pr{background:var(--ac);color:#fff;border-color:var(--ac)}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
input,select,textarea.ai{width:100%;font:inherit;color:var(--tx);background:var(--bg);border:1px solid var(--bd);border-radius:8px;padding:8px 10px;outline:none}
iframe{flex:1;width:100%;height:100%;border:0;background:#fff}
dialog{border:1px solid var(--bd);border-radius:14px;background:var(--pn);color:var(--tx);padding:0;width:min(440px,92vw);box-shadow:0 24px 64px rgba(0,0,0,.45)}
dialog::backdrop{background:rgba(0,0,0,.55)}
dialog form{padding:20px;display:grid;gap:12px}dialog h2{margin:0;font-size:17px}
label{display:grid;gap:4px;font-size:12.5px;color:var(--mu);font-weight:600}
#toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);z-index:20;display:grid;gap:6px}
.t{background:#111827;color:#fff;padding:8px 14px;border-radius:8px;font-size:13px;border:1px solid #374151}.t.e{background:#b91c1c;border-color:#dc2626}
</style></head><body>
<header>
  <h1>Detoprox Studio</h1>
  <span class="pill" id="fname">.dpx</span>
  <span class="pill" id="ver">v—</span>
  <span class="sp"></span>
  <button id="btnFmt" title="Formatear código (.dpx)">Formatear</button>
  <button id="btnSave" class="save" title="Guardar y recargar app (Ctrl+S)">Guardar y aplicar</button>
  <a href="/" target="_blank">Abrir app ↗</a>
</header>
<div class="split">
  <section class="pane">
    <div class="tabs">
      <button class="tab on" data-l="code">Código .dpx</button>
      <button class="tab" data-l="design">Diseñador</button>
      <button class="tab" data-l="ai">Asistente IA</button>
      <span style="flex:1"></span>
      <span id="dirty" style="font-size:12px;color:var(--wa)"></span>
    </div>
    <div class="body on" id="l-code">
      <div class="edwrap">
        <div class="gutter" id="gut">1</div>
        <textarea id="ed" spellcheck="false" autocomplete="off" autocapitalize="off"></textarea>
      </div>
      <div class="diag ok" id="diag">Listo.</div>
    </div>
    <div class="body" id="l-design">
      <div class="pad">
        <div class="row">
          <strong style="font-size:15px">Modelos y relaciones</strong>
          <span style="flex:1"></span>
          <button class="btn pr" id="addModel">+ Nuevo modelo</button>
        </div>
        <div id="designCards" style="display:grid;gap:12px"></div>
      </div>
    </div>
    <div class="body" id="l-ai">
      <div class="pad">
        <div class="card">
          <h3>Describe qué quieres crear o cambiar</h3>
          <textarea class="ai" id="aiGoal" rows="4" placeholder="Ej.: Añade un modelo Pago con factura (ref Factura on_delete cascade), fecha, monto y estado (pendiente, pagado)."></textarea>
          <div class="row">
            <button class="btn pr" id="btnAiRun">Generar con IA (DPX_AI_KEY)</button>
            <button class="btn" id="btnAiCopy">Copiar prompt para ChatGPT/Claude</button>
          </div>
          <div id="aiMsg" style="font-size:12.5px;color:var(--mu)"></div>
        </div>
        <div class="card">
          <h3>Pegar y validar un archivo .dpx</h3>
          <textarea class="ai" id="aiPaste" rows="7" placeholder="Pega aquí el .dpx devuelto por tu IA…"></textarea>
          <div class="row">
            <button class="btn pr" id="btnAiApply">Validar y cargar en el editor</button>
          </div>
        </div>
      </div>
    </div>
  </section>
  <section class="pane">
    <div class="tabs">
      <button class="tab on" data-r="/">App viva</button>
      <button class="tab" data-r="/docs">API docs</button>
      <button class="tab" data-r="/openapi.json">OpenAPI</button>
      <button class="tab" data-r="/client.ts">Cliente TS</button>
      <span style="flex:1"></span>
      <button class="tab" id="btnReloadPrev" title="Recargar vista previa">↻</button>
    </div>
    <iframe id="prev" src="/"></iframe>
  </section>
</div>
<dialog id="dlg"><form method="dialog" id="dfrm"></form></dialog>
<div id="toast"></div>
<script>
const $=s=>document.querySelector(s),$$=s=>[...document.querySelectorAll(s)];
function el(t,p,...k){const e=document.createElement(t);for(const[a,v]of Object.entries(p||{})){if(a==='class')e.className=v;else if(a.startsWith('on'))e.addEventListener(a.slice(2),v);else if(v!==false&&v!=null)e.setAttribute(a,v===true?'':v)}for(const c of k.flat())if(c!=null)e.append(c.nodeType?c:document.createTextNode(c));return e}
function toast(m,err){const t=el('div',{class:'t'+(err?' e':'')},m);$('#toast').append(t);setTimeout(()=>t.remove(),3200)}
const S={saved:'',ver:null,schema:null,diagTimer:null,lastDiag:null,prevUrl:'/'};
function sHdr(json){const h={'X-DPX-Studio':'1'};const tk=sessionStorage.getItem('dpxToken');if(tk)h['Authorization']='Bearer '+tk;if(json)h['Content-Type']='application/json';return h}
function askAuth(msg){return new Promise(res=>{const d=$('#dlg'),f=$('#dfrm');let tokMode=false;
 const u=el('input',{placeholder:'Usuario admin',autocomplete:'username'});
 const p=el('input',{type:'password',placeholder:'Contraseña',autocomplete:'current-password'});
 const t=el('input',{type:'password',placeholder:'Token admin / DPX_TOKEN',style:'display:none'});
 const er=el('div',{style:'color:var(--er);font-size:12.5px'},msg||'');
 const sw=el('button',{type:'button',class:'btn',onclick:()=>{tokMode=!tokMode;u.style.display=p.style.display=tokMode?'none':'';t.style.display=tokMode?'':'none';sw.textContent=tokMode?'Usar usuario':'Usar token'}},'Usar token');
 f.replaceChildren(el('h2',{},'Acceso de administrador a Studio'),er,u,p,t,el('div',{class:'row'},sw,el('button',{type:'submit',class:'btn pr'},'Entrar')));
 f.onsubmit=async e=>{e.preventDefault();if(tokMode){sessionStorage.setItem('dpxToken',t.value.trim());d.close();res(true);return}
  try{const r=await fetch('/_login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({user:u.value.trim(),password:p.value})});const j=await r.json().catch(()=>({}));
   if(r.ok){sessionStorage.setItem('dpxToken',j.token);d.close();res(true)}else er.textContent=(j.error&&j.error.message)||'Error'}catch(x){er.textContent='Sin conexión'}};
 d.showModal();u.focus()})}
async function sFetch(method,path,body,retried){const r=await fetch(path,{method,headers:sHdr(body!==undefined),body:body!==undefined?JSON.stringify(body):undefined});
 if(r.status===401&&!retried){await askAuth('Inicia sesión como admin para usar Studio.');return sFetch(method,path,body,true)}
 return r}
function syncGutter(){const lines=($('#ed').value.match(/\n/g)||[]).length+1;let s='';for(let i=1;i<=lines;i++)s+=i+'\n';$('#gut').textContent=s;$('#dirty').textContent=$('#ed').value!==S.saved?'● Sin guardar':''}
async function checkSource(){const src=$('#ed').value;try{const r=await sFetch('POST','/_studio/check',{source:src});const j=await r.json();const box=$('#diag');
 if(j.ok){S.lastDiag=null;box.className='diag ok';box.replaceChildren('✔ Válido — '+j.models.length+' modelo(s)')}
 else{const d=(j.diagnostics&&j.diagnostics[0])||{line:1,col:1,message:'error'};S.lastDiag=d;box.className='diag er';
  const nodes=['✖ Línea '+d.line+':'+d.col+' — '+d.message];
  if(d.suggestion)nodes.push(el('button',{onclick:()=>applyFix(d)},'Aplicar \''+d.suggestion+'\''));
  box.replaceChildren(...nodes)}}catch(e){}}
function applyFix(d){const ed=$('#ed'),lines=ed.value.split('\n'),li=Math.max(0,d.line-1),ci=Math.max(0,d.col-1);if(li>=lines.length)return;
 const ln=lines[li],m=/^[A-Za-z_]\w*/.exec(ln.slice(ci));if(!m)return;lines[li]=ln.slice(0,ci)+d.suggestion+ln.slice(ci+m[0].length);ed.value=lines.join('\n');syncGutter();checkSource()}
async function loadSource(){const r=await sFetch('GET','/_studio/source');const j=await r.json().catch(()=>({}));
 if(!r.ok){toast((j.error&&j.error.message)||('Error '+r.status),1);return}
 const fp=j.file||'app.dpx';$('#fname').textContent=fp.split(/[\\/]/).pop()||fp;$('#fname').title=fp;$('#ed').value=j.source||'';S.saved=j.source||'';syncGutter();checkSource()}
async function loadSchema(){try{const r=await sFetch('GET','/_schema');if(!r.ok)return;S.schema=await r.json();S.ver=S.schema.version;$('#ver').textContent='v'+S.ver;renderDesign()}catch(e){}}
async function saveSource(overrideText){const src=overrideText!==undefined?overrideText:$('#ed').value;
 const r=await sFetch('POST','/_studio/save',{source:src});const j=await r.json().catch(()=>({}));
 if(!r.ok){toast((j.error&&j.error.message)||'No se pudo guardar',1);if(j.diagnostics)checkSource();return false}
 $('#ed').value=src;S.saved=src;syncGutter();S.ver=j.version;$('#ver').textContent='v'+S.ver;toast('Guardado y recargado');await loadSchema();reloadPreview();checkSource();return true}
async function fmtSource(){const r=await sFetch('POST','/_studio/fmt',{source:$('#ed').value});const j=await r.json().catch(()=>({}));
 if(!r.ok){toast((j.error&&j.error.message)||'Corrige los errores antes de formatear',1);return}
 $('#ed').value=j.source;syncGutter();checkSource();toast('Código formateado')}
function reloadPreview(){$('#prev').src=S.prevUrl+(S.prevUrl.includes('?')?'&':'?')+'_v='+Date.now()}
function renderDesign(){const box=$('#designCards');if(!S.schema){box.replaceChildren('Sin esquema');return}
 const cards=S.schema.models.map(m=>el('div',{class:'card'},
  el('h3',{},m.name,el('span',{class:'badge'},'/api/'+m.route),el('span',{style:'flex:1'}),el('button',{class:'btn',onclick:()=>openAddField(m.name)},'+ Campo')),
  el('div',{},...m.fields.map(f=>el('div',{class:'fld'},el('code',{},f.name),el('span',{class:'badge'+(f.type==='ref'?' ref':'')},f.type==='ref'?'ref '+f.ref+(f.onDelete!=='restrict'?' ('+f.onDelete+')':''):f.type),f.required?el('span',{class:'badge ok'},'req'):null,f.owner?el('span',{class:'badge ref'},'owner'):null,f.computed?el('span',{class:'mu',style:'font-size:12px'},'= '+f.expr):null))),
  m.flows&&m.flows.length?el('div',{class:'mu',style:'font-size:12px'},'Flujo: '+m.flows.map(fl=>fl.field+' ('+fl.initial+' → …'+(fl.guards&&fl.guards.length?', '+fl.guards.length+' cond.':'')+')').join(', ')):null,
  m.maxRules&&m.maxRules.length?el('div',{class:'mu',style:'font-size:12px'},'Límites: '+m.maxRules.map(r=>r.kind+(r.field?' '+r.field:'')+' ≤ '+r.limit+(r.per&&r.per.length?' / '+r.per.join(','):'')).join(' · ')):null,
  m.access&&m.access.declared?el('div',{class:'mu',style:'font-size:12px'},'Permisos: '+[...Object.entries(m.access.actions||{}).map(([k,v])=>k+': '+v.join(',')),...Object.entries(m.access.own||{}).map(([k,v])=>k+' own: '+v.join(','))].join(' · ')):null));
 box.replaceChildren(...cards)}
function openAddModel(){const d=$('#dlg'),f=$('#dfrm'),nm=el('input',{placeholder:'Ej. Producto',required:true}),fn=el('input',{value:'nombre',required:true}),ft=el('select',{},...['text','int','decimal','bool','date','datetime'].map(t=>el('option',{value:t},t)));
 f.replaceChildren(el('h2',{},'Nuevo modelo'),el('label',{},'Nombre (PascalCase, ASCII)',nm),el('label',{},'Primer campo',fn),el('label',{},'Tipo',ft),
  el('div',{class:'row'},el('button',{type:'button',class:'btn',onclick:()=>d.close()},'Cancelar'),el('button',{type:'submit',class:'btn pr'},'Crear y recargar')));
 f.onsubmit=async e=>{e.preventDefault();const n=nm.value.trim(),fl=fn.value.trim();if(!/^[A-Za-z_]\w*$/.test(n)||!/^[A-Za-z_]\w*$/.test(fl)){toast('Usa solo letras ASCII, números y _',1);return}
  const block='\nmodel '+n+' {\n  '+fl+': '+ft.value+' required\n}\n';d.close();await saveSource($('#ed').value.trimEnd()+'\n'+block)};d.showModal();nm.focus()}
function openAddField(modelName){const d=$('#dlg'),f=$('#dfrm'),fn=el('input',{placeholder:'Ej. telefono',required:true}),ft=el('select',{},...['text','int','decimal','bool','date','datetime','enum','ref'].map(t=>el('option',{value:t},t))),extra=el('input',{placeholder:'Valores enum ("a","b") o Modelo destino (ref)'}),rq=el('input',{type:'checkbox',style:'width:auto'});
 f.replaceChildren(el('h2',{},'Añadir campo a '+modelName),el('label',{},'Nombre del campo',fn),el('label',{},'Tipo',ft),el('label',{},'Extra (solo enum o ref)',extra),el('label',{style:'display:flex;align-items:center;gap:8px'},rq,'Obligatorio (required)'),
  el('div',{class:'row'},el('button',{type:'button',class:'btn',onclick:()=>d.close()},'Cancelar'),el('button',{type:'submit',class:'btn pr'},'Añadir y recargar')));
 f.onsubmit=async e=>{e.preventDefault();const name=fn.value.trim(),t=ft.value;if(!/^[A-Za-z_]\w*$/.test(name)){toast('Nombre inválido',1);return}
  let def=t;if(t==='enum')def='enum('+(extra.value.trim()||'"a", "b"')+')';else if(t==='ref')def='ref '+(extra.value.trim()||modelName);
  const line='  '+name+': '+def+(rq.checked?' required':'');
  const src=$('#ed').value,re=new RegExp('(model\\s+'+modelName+'\\s*\\{[\\s\\S]*?\\n)(\\})');
  const next=re.test(src)?src.replace(re,'$1'+line+'\n$2'):src;if(next===src){toast('No se encontró el cierre de '+modelName,1);return}
  d.close();await saveSource(next)};d.showModal();fn.focus()}
$('#addModel').onclick=openAddModel;
$('#btnFmt').onclick=fmtSource;
$('#btnSave').onclick=()=>saveSource();
$('#btnReloadPrev').onclick=reloadPreview;
$('#ed').oninput=()=>{syncGutter();clearTimeout(S.diagTimer);S.diagTimer=setTimeout(checkSource,280)};
$('#ed').onscroll=()=>{$('#gut').scrollTop=$('#ed').scrollTop};
$('#ed').onkeydown=e=>{if(e.key==='Tab'){e.preventDefault();const ed=e.target,s=ed.selectionStart,en=ed.selectionEnd;ed.value=ed.value.slice(0,s)+'  '+ed.value.slice(en);ed.selectionStart=ed.selectionEnd=s+2;syncGutter()}if((e.ctrlKey||e.metaKey)&&e.key==='s'){e.preventDefault();saveSource()}};
$$('[data-l]').forEach(b=>b.onclick=()=>{$$('[data-l]').forEach(x=>x.classList.toggle('on',x===b));$$('.body').forEach(x=>x.classList.toggle('on',x.id==='l-'+b.dataset.l))});
$$('[data-r]').forEach(b=>b.onclick=()=>{$$('[data-r]').forEach(x=>x.classList.toggle('on',x===b));S.prevUrl=b.dataset.r;reloadPreview()});
$('#btnAiCopy').onclick=async()=>{const goal=$('#aiGoal').value.trim();const prompt='Escribe un archivo .dpx válido de Detoprox.\n\nArchivo actual:\n```dpx\n'+$('#ed').value+'\n```\n\nObjetivo:\n'+(goal||'Mejora el esquema.');
 try{await navigator.clipboard.writeText(prompt);toast('Prompt copiado al portapapeles')}catch(e){$('#aiPaste').value=prompt;toast('Prompt puesto abajo para copiar')}};
$('#btnAiApply').onclick=async()=>{const raw=$('#aiPaste').value.trim(),m=/```(?:dpx|dtp)?\s*\n([\s\S]*?)```/.exec(raw),code=m?m[1].trim()+'\n':raw;
 const r=await sFetch('POST','/_studio/check',{source:code});const j=await r.json();
 if(!j.ok){const d=(j.diagnostics&&j.diagnostics[0])||{};toast('Error línea '+d.line+': '+d.message,1);return}
 $('#ed').value=code;syncGutter();checkSource();$$('[data-l="code"]')[0].click();toast('Código válido cargado. Pulsa Guardar y aplicar.')};
$('#btnAiRun').onclick=async()=>{const goal=$('#aiGoal').value.trim();if(!goal){toast('Describe lo que necesitas primero',1);return}
 $('#aiMsg').textContent='Consultando a la IA…';$('#btnAiRun').disabled=true;
 try{const r=await sFetch('POST','/_studio/ask',{prompt:goal,source:$('#ed').value});const j=await r.json().catch(()=>({}));
  if(!r.ok){$('#aiMsg').textContent=(j.error&&j.error.message)||('Error '+r.status)}
  else{$('#aiPaste').value=j.code;$('#ed').value=j.code;syncGutter();checkSource();$('#aiMsg').textContent='✔ Generado y validado en '+j.attempts+' intento(s). Revisa y pulsa Guardar y aplicar.';toast('Código IA validado')}}catch(e){$('#aiMsg').textContent=e.message}
 $('#btnAiRun').disabled=false};
setInterval(async()=>{try{const r=await fetch('/_status');const s=await r.json();if(S.ver!==null&&s.version!==S.ver){S.ver=s.version;$('#ver').textContent='v'+S.ver;loadSchema();reloadPreview()}}catch(e){}},2000);
loadSource();loadSchema();
</script></body></html>)DPXSTUDIO";

}  // namespace dpx
