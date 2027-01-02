#!/usr/bin/env python3
"""Genera el sitio estático de Detoprox (portada, documentación HTML y Playground WASM)."""
import argparse
import base64
import html
import json
import os
import re
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO_URL = "https://github.com/juniorvaleraofficial/Detoprox"
PAGES_URL = "https://juniorvaleraofficial.github.io/Detoprox"

DOC_SOURCES = [
    ("README", "README.md", "Inicio / README"),
    ("QUICKSTART", "docs/QUICKSTART.md", "Guía rápida"),
    ("LANGUAGE", "docs/LANGUAGE.md", "Lenguaje .dpx"),
    ("GRAMMAR", "docs/GRAMMAR.md", "Gramática EBNF"),
    ("API", "docs/API.md", "API REST"),
    ("VSCODE_Y_STUDIO", "docs/VSCODE_Y_STUDIO.md", "VS Code y Studio"),
    ("DEPLOY", "docs/DEPLOY.md", "Despliegue"),
    ("PARA_IA", "docs/PARA_IA.md", "Guía para IA"),
    ("ARCHITECTURE", "docs/ARCHITECTURE.md", "Arquitectura"),
    ("ESTADO", "docs/ESTADO.md", "Estado actual"),
    ("ROADMAP", "docs/ROADMAP.md", "Hoja de ruta"),
    ("ESTRATEGIA", "docs/ESTRATEGIA.md", "Estrategia y evolución"),
    ("VISION_VS_ESTADO", "docs/VISION_VS_ESTADO.md", "Visión vs. estado"),
    ("CHANGELOG", "CHANGELOG.md", "Cambios (CHANGELOG)"),
]


def read_version() -> str:
    txt = open(os.path.join(ROOT, "src", "version.hpp"), encoding="utf-8").read()
    m = re.search(r'#define\s+DPX_VERSION\s+"([^"]+)"', txt)
    return m.group(1) if m else "1.3.0"


def slugify(text: str) -> str:
    s = re.sub(r"<[^>]+>", "", text).strip().lower()
    s = re.sub(r"[^\w\s-]", "", s, flags=re.UNICODE)
    s = re.sub(r"[\s_-]+", "-", s).strip("-")
    return s or "sec"


def b64url(text: str) -> str:
    return base64.urlsafe_b64encode(text.encode("utf-8")).decode("ascii").rstrip("=")


def rewrite_link(url: str) -> str:
    if url.startswith(("http://", "https://", "mailto:", "#")):
        return url
    anchor = ""
    if "#" in url:
        url, anchor = url.split("#", 1)
        anchor = "#" + anchor
    base = os.path.basename(url)
    known = {os.path.basename(src): f"{slug}.html" for slug, src, _ in DOC_SOURCES}
    if base in known:
        return known[base] + anchor
    if url.endswith(".md"):
        return os.path.splitext(base)[0] + ".html" + anchor
    return f"{REPO_URL}/blob/main/{url.lstrip('./')}{anchor}"


def inline_md(text: str) -> str:
    tokens = []

    def stash(rep: str) -> str:
        idx = len(tokens)
        tokens.append(rep)
        return f"\x00{idx}\x00"

    # Código en línea primero para no alterar su contenido
    text = re.sub(r"`([^`]+)`", lambda m: stash(f"<code>{html.escape(m.group(1))}</code>"), text)
    # Enlaces [texto](url)
    text = re.sub(
        r"\[([^\]]+)\]\(([^)]+)\)",
        lambda m: stash(f'<a href="{html.escape(rewrite_link(m.group(2)))}">{html.escape(m.group(1))}</a>'),
        text,
    )
    text = html.escape(text)
    text = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", text)
    text = re.sub(r"(?<!\*)\*([^*]+)\*(?!\*)", r"<em>\1</em>", text)
    for idx, rep in enumerate(tokens):
        text = text.replace(f"\x00{idx}\x00", rep)
    return text


def md_to_html(md: str):
    lines = md.replace("\r\n", "\n").split("\n")
    out = []
    toc = []
    i = 0
    n = len(lines)
    while i < n:
        line = lines[i]
        # Bloque de código con ```
        m = re.match(r"^```(\w*)\s*$", line)
        if m:
            lang = m.group(1).lower()
            i += 1
            buf = []
            while i < n and not re.match(r"^```\s*$", lines[i]):
                buf.append(lines[i])
                i += 1
            i += 1
            code = "\n".join(buf)
            play_btn = ""
            if lang in ("dpx", "dtp") and ("model " in code):
                play_btn = f'<a class="cb-btn play" href="../playground/#code={b64url(code)}">Abrir en Playground ↗</a>'
            out.append(
                f'<div class="code-box"><div class="cb-bar"><span class="cb-lang">{html.escape(lang or "texto")}</span>'
                f'<span class="sp"></span>{play_btn}<button class="cb-btn copy" onclick="copyCode(this)">Copiar</button></div>'
                f'<pre><code>{html.escape(code)}</code></pre></div>'
            )
            continue

        # Encabezados
        m = re.match(r"^(#{1,4})\s+(.+)$", line)
        if m:
            lvl = len(m.group(1))
            raw = m.group(2).strip()
            sid = slugify(raw)
            if lvl in (2, 3):
                toc.append((lvl, sid, raw))
            out.append(f'<h{lvl} id="{sid}">{inline_md(raw)}</h{lvl}>')
            i += 1
            continue

        # Separador horizontal
        if re.match(r"^---+\s*$", line):
            out.append("<hr>")
            i += 1
            continue

        # Cita
        if line.startswith(">"):
            qbuf = []
            while i < n and lines[i].startswith(">"):
                qbuf.append(lines[i][1:].lstrip())
                i += 1
            out.append(f"<blockquote>{inline_md(' '.join(qbuf))}</blockquote>")
            continue

        # Tabla GFM
        if "|" in line and i + 1 < n and re.match(r"^\s*\|?[\s:|-]+\|[\s:|-]+\s*$", lines[i + 1]):
            def split_row(r):
                r = r.strip().strip("|")
                return [c.strip() for c in r.split("|")]
            head = split_row(line)
            i += 2
            rows = []
            while i < n and "|" in lines[i] and lines[i].strip():
                rows.append(split_row(lines[i]))
                i += 1
            th = "".join(f"<th>{inline_md(c)}</th>" for c in head)
            tb = "".join("<tr>" + "".join(f"<td>{inline_md(c)}</td>" for c in row) + "</tr>" for row in rows)
            out.append(f'<div class="tbl"><table><thead><tr>{th}</tr></thead><tbody>{tb}</tbody></table></div>')
            continue

        # Lista no ordenada
        if re.match(r"^\s*[-*]\s+", line):
            items = []
            while i < n and re.match(r"^\s*[-*]\s+", lines[i]):
                items.append(re.sub(r"^\s*[-*]\s+", "", lines[i]))
                i += 1
            out.append("<ul>" + "".join(f"<li>{inline_md(it)}</li>" for it in items) + "</ul>")
            continue

        # Lista ordenada
        if re.match(r"^\s*\d+\.\s+", line):
            items = []
            while i < n and re.match(r"^\s*\d+\.\s+", lines[i]):
                items.append(re.sub(r"^\s*\d+\.\s+", "", lines[i]))
                i += 1
            out.append("<ol>" + "".join(f"<li>{inline_md(it)}</li>" for it in items) + "</ol>")
            continue

        if not line.strip():
            i += 1
            continue

        pbuf = [line.strip()]
        i += 1
        while i < n and lines[i].strip() and not re.match(r"^(```|#{1,4}\s|[-*]\s|\d+\.\s|>|---)", lines[i]):
            if "|" in lines[i] and i + 1 < n and re.match(r"^\s*\|?[\s:|-]+\|[\s:|-]+\s*$", lines[i + 1]):
                break
            pbuf.append(lines[i].strip())
            i += 1
        out.append(f"<p>{inline_md(' '.join(pbuf))}</p>")

    return "\n".join(out), toc


SITE_CSS = """
:root{
  --bg:#0d1117;--panel:#161b22;--panel2:#1c2330;--bd:#2d3643;--fg:#e6edf3;--mu:#8b949e;
  --ac:#14b8a6;--ac2:#0d9488;--mono:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
  --sans:system-ui,-apple-system,"Segoe UI",Roboto,Ubuntu,sans-serif;
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.6 var(--sans)}
a{color:var(--ac);text-decoration:none}
a:hover{text-decoration:underline}
.nav{position:sticky;top:0;z-index:20;display:flex;align-items:center;gap:14px;padding:12px 24px;background:rgba(13,17,23,.92);backdrop-filter:blur(8px);border-bottom:1px solid var(--bd)}
.brand{display:flex;align-items:center;gap:9px;font-weight:700;font-size:16px;color:var(--fg)}
.brand .dot{width:11px;height:11px;border-radius:3px;background:linear-gradient(135deg,var(--ac),#38bdf8)}
.ver{font:11px var(--mono);padding:2px 8px;border-radius:99px;background:var(--panel2);border:1px solid var(--bd);color:var(--ac)}
.sp{flex:1}
.btn{display:inline-flex;align-items:center;gap:6px;padding:8px 16px;border-radius:8px;background:var(--panel2);border:1px solid var(--bd);color:var(--fg);font-weight:600;font-size:13.5px;text-decoration:none;cursor:pointer}
.btn:hover{border-color:var(--ac);text-decoration:none}
.btn.pri{background:var(--ac);border-color:var(--ac);color:#042f2e}
.btn.pri:hover{background:#2dd4bf}
.hero{max-width:1020px;margin:0 auto;padding:64px 24px 40px;text-align:center}
.hero h1{font-size:clamp(34px,5vw,56px);line-height:1.1;margin:0 0 18px;letter-spacing:-.02em}
.hero h1 span{background:linear-gradient(90deg,var(--ac),#38bdf8);-webkit-background-clip:text;color:transparent}
.hero p{font-size:18px;color:var(--mu);max-width:680px;margin:0 auto 28px}
.cta{display:flex;gap:12px;justify-content:center;flex-wrap:wrap}
.sec{max-width:1020px;margin:0 auto;padding:24px}
.install-card{background:var(--panel);border:1px solid var(--bd);border-radius:12px;overflow:hidden}
.itabs{display:flex;border-bottom:1px solid var(--bd);background:var(--panel2);overflow-x:auto}
.itab{background:transparent;border:0;border-bottom:2px solid transparent;padding:11px 16px;color:var(--mu);font:600 13px var(--sans);cursor:pointer;white-space:nowrap}
.itab.on{color:var(--ac);border-bottom-color:var(--ac)}
.ipane{padding:18px 20px;display:none}
.ipane.on{display:block}
.cmd{display:flex;align-items:center;gap:10px;background:#0a0e14;border:1px solid var(--bd);border-radius:8px;padding:12px 14px;font:13px var(--mono);overflow-x:auto}
.cmd code{flex:1;white-space:pre}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:16px;margin-top:20px}
.card{background:var(--panel);border:1px solid var(--bd);border-radius:12px;padding:18px}
.card h3{margin:0 0 8px;font-size:16px}
.card p{margin:0;color:var(--mu);font-size:14px}
.doc-shell{display:grid;grid-template-columns:250px minmax(0,1fr) 210px;max-width:1360px;margin:0 auto;min-height:calc(100vh - 58px)}
.side{border-right:1px solid var(--bd);padding:18px 14px;background:var(--panel);position:sticky;top:58px;height:calc(100vh - 58px);overflow:auto}
.side input{width:100%;padding:7px 10px;background:var(--bg);border:1px solid var(--bd);border-radius:6px;color:var(--fg);font:13px var(--sans);margin-bottom:12px}
.side a{display:block;padding:6px 9px;border-radius:6px;color:var(--mu);font-size:13.5px}
.side a:hover{background:var(--panel2);color:var(--fg);text-decoration:none}
.side a.on{background:rgba(20,184,166,.15);color:var(--ac);font-weight:600}
article{padding:28px 36px 60px;min-width:0}
article h1{font-size:32px;margin:0 0 14px;border-bottom:1px solid var(--bd);padding-bottom:10px}
article h2{font-size:22px;margin:30px 0 10px}
article h3{font-size:17px;margin:22px 0 8px}
article code{font:13px var(--mono);background:var(--panel2);padding:2px 5px;border-radius:4px}
.code-box{background:#0a0e14;border:1px solid var(--bd);border-radius:8px;overflow:hidden;margin:14px 0}
.cb-bar{display:flex;align-items:center;gap:8px;padding:6px 12px;background:var(--panel);border-bottom:1px solid var(--bd);font:11.5px var(--mono);color:var(--mu)}
.cb-btn{background:var(--panel2);border:1px solid var(--bd);color:var(--fg);padding:2px 8px;border-radius:5px;font:11px var(--sans);cursor:pointer;text-decoration:none}
.cb-btn:hover{border-color:var(--ac);text-decoration:none}
.cb-btn.play{color:var(--ac);border-color:#115e59}
.code-box pre{margin:0;padding:12px 14px;overflow-x:auto}
.code-box pre code{background:transparent;padding:0;font-size:12.5px;line-height:1.5}
.tbl{overflow-x:auto;margin:14px 0;border:1px solid var(--bd);border-radius:8px}
table{width:100%;border-collapse:collapse;font-size:13.5px}
th,td{padding:8px 12px;border-bottom:1px solid var(--bd);text-align:left}
th{background:var(--panel2)}
tr:last-child td{border-bottom:0}
blockquote{margin:14px 0;padding:8px 16px;border-left:3px solid var(--ac);background:var(--panel);color:var(--mu);border-radius:0 6px 6px 0}
hr{border:0;border-top:1px solid var(--bd);margin:24px 0}
.toc{padding:22px 16px;position:sticky;top:58px;height:calc(100vh - 58px);overflow:auto;font-size:12.5px}
.toc b{display:block;color:var(--mu);margin-bottom:8px;font-size:11px;text-transform:uppercase;letter-spacing:.06em}
.toc a{display:block;padding:3px 0;color:var(--mu)}
.toc a.l3{padding-left:12px;font-size:12px}
footer{max-width:1020px;margin:30px auto 0;padding:24px;border-top:1px solid var(--bd);color:var(--mu);font-size:13px;display:flex;justify-content:space-between;flex-wrap:wrap;gap:12px}
@media(max-width:980px){.doc-shell{grid-template-columns:220px 1fr}.toc{display:none}}
@media(max-width:720px){.doc-shell{grid-template-columns:1fr}.side{position:static;height:auto;border-right:0;border-bottom:1px solid var(--bd)}article{padding:20px}}
"""


def build_index(version: str) -> str:
    return f"""<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Detoprox v{version} — Donde las ideas se convierten en sistemas</title>
<style>{SITE_CSS}</style>
</head>
<body>
<nav class="nav">
  <a class="brand" href="./"><span class="dot"></span>Detoprox</a>
  <span class="ver">v{version}</span>
  <span class="sp"></span>
  <a href="docs/LANGUAGE.html">Documentación</a>
  <a href="playground/">Playground</a>
  <a href="{REPO_URL}/releases">Releases</a>
  <a class="btn pri" href="playground/">Probar en el navegador →</a>
</nav>

<section class="hero">
  <h1>Un archivo <code>.dpx</code>.<br><span>Un sistema completo en segundos.</span></h1>
  <p>Detoprox compila una especificación declarativa en una API REST, base de datos SQLite, panel web, OpenAPI 3.0, cliente TypeScript, servidor LSP, auditoría y Studio — en un solo binario nativo C++17 o directamente en WebAssembly.</p>
  <div class="cta">
    <a class="btn pri" href="playground/">Abrir Playground WebAssembly</a>
    <a class="btn" href="docs/QUICKSTART.html">Guía rápida</a>
    <a class="btn" href="{REPO_URL}">GitHub</a>
  </div>
</section>

<section class="sec">
  <div class="install-card">
    <div class="itabs">
      <button class="itab on" data-i="unix">Linux / macOS (1 comando)</button>
      <button class="itab" data-i="win">Windows PowerShell (1 comando)</button>
      <button class="itab" data-i="pkg">Homebrew / winget</button>
      <button class="itab" data-i="docker">Docker</button>
    </div>
    <div class="ipane on" id="i-unix">
      <div class="cmd"><code>curl -fsSL {PAGES_URL}/install.sh | sh</code><button class="cb-btn copy" onclick="copyText(this)">Copiar</button></div>
      <p class="mu" style="margin:10px 0 0;font-size:13px">Verifica SHA-256 automáticamente. Añade <code>-s -- --with-vscode</code> para instalar también la extensión de VS Code.</p>
    </div>
    <div class="ipane" id="i-win">
      <div class="cmd"><code>irm {PAGES_URL}/install.ps1 | iex</code><button class="cb-btn copy" onclick="copyText(this)">Copiar</button></div>
      <p class="mu" style="margin:10px 0 0;font-size:13px">Descarga el ZIP UCRT64 con todas las DLLs, verifica SHA-256, instala en <code>%LOCALAPPDATA%\\Programs\\Detoprox</code> y añade al PATH.</p>
    </div>
    <div class="ipane" id="i-pkg">
      <div class="cmd"><code># Homebrew (fórmula oficial en Releases / packaging/homebrew/detoprox.rb)
curl -fsSLO {REPO_URL}/releases/download/v{version}/detoprox.rb && brew install ./detoprox.rb
# winget (manifiestos en packaging/winget/ o en Releases)
winget validate --manifest packaging/winget</code><button class="cb-btn copy" onclick="copyText(this)">Copiar</button></div>
    </div>
    <div class="ipane" id="i-docker">
      <div class="cmd"><code>docker build -t detoprox . && docker run -p 3000:3000 detoprox run examples/facturacion.dpx</code><button class="cb-btn copy" onclick="copyText(this)">Copiar</button></div>
    </div>
  </div>
</section>

<section class="sec">
  <div class="grid">
    <div class="card"><h3>Propiedad por registro (v1.2)</h3><p>Anotación <code>text owner</code> y permisos <code>read|update|delete own</code> aplicados en listados, resúmenes, export CSV y rutas anidadas.</p></div>
    <div class="card"><h3>Guardas y reglas agregadas (v1.2)</h3><p><code>on [desde →] estado require</code>, <code>max_count</code>/<code>max_sum</code> atómicos con <code>per</code>/<code>ignoring</code> y funciones <code>child_count</code>/<code>child_sum</code>.</p></div>
    <div class="card"><h3>Campos calculados reales (v1.1)</h3><p>Filtra con <code>_gte</code>/<code>_lte</code>, ordena por columnas calculadas <code>(ƒ)</code> y agrupa en <code>/summary</code> desde la API y el panel.</p></div>
    <div class="card"><h3>Playground WebAssembly (v1.3)</h3><p>Compilador C++17 real ejecutándose en tu navegador con simulador CRUD, flujos, permisos y exportación OpenAPI/TypeScript.</p></div>
    <div class="card"><h3>Seguridad y operación (v1.0)</h3><p>PBKDF2-HMAC-SHA256, sesiones con caducidad, tokens expirables, auditoría persistente, backups en caliente y soporte proxy HTTPS.</p></div>
    <div class="card"><h3>Studio, LSP y VS Code</h3><p>Editor web integrado (<code>dpx studio</code>), formateador canónico (<code>dpx fmt</code>), servidor LSP y extensión <code>.vsix</code> lista para instalar.</p></div>
  </div>
</section>

<footer>
  <span>Detoprox v{version} · Licencia MIT · Hecho en C++17 con SQLite embebido</span>
  <span><a href="docs/README.html">README</a> · <a href="docs/API.html">API</a> · <a href="docs/CHANGELOG.html">Cambios</a> · <a href="playground/">Playground</a></span>
</footer>

<script>
document.querySelectorAll('.itab').forEach(b=>b.onclick=()=>{{
  document.querySelectorAll('.itab').forEach(x=>x.classList.remove('on'));
  document.querySelectorAll('.ipane').forEach(x=>x.classList.remove('on'));
  b.classList.add('on');
  document.getElementById('i-'+b.dataset.i).classList.add('on');
}});
function copyText(btn){{
  const c=btn.parentElement.querySelector('code').textContent;
  navigator.clipboard.writeText(c);
  const old=btn.textContent; btn.textContent='¡Copiado!'; setTimeout(()=>btn.textContent=old,1500);
}}
</script>
</body>
</html>
"""


def build_doc_page(version: str, slug: str, title: str, body_html: str, toc, search_index_json: str) -> str:
    nav_links = "\n".join(
        f'<a href="{s}.html" data-slug="{s}" class="{"on" if s == slug else ""}">{html.escape(label)}</a>'
        for s, _, label in DOC_SOURCES
    )
    toc_links = "\n".join(
        f'<a href="#{sid}" class="l{lvl}">{html.escape(text)}</a>' for lvl, sid, text in toc
    )
    return f"""<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{html.escape(title)} — Detoprox v{version}</title>
<style>{SITE_CSS}</style>
</head>
<body>
<nav class="nav">
  <a class="brand" href="../"><span class="dot"></span>Detoprox</a>
  <span class="ver">v{version}</span>
  <span class="sp"></span>
  <a href="../playground/">Playground</a>
  <a href="{REPO_URL}/releases">Releases</a>
  <a class="btn pri" href="../playground/">Probar ahora</a>
</nav>
<div class="doc-shell">
  <aside class="side">
    <input type="search" id="docSearch" placeholder="Buscar en docs…">
    <div id="navList">{nav_links}</div>
  </aside>
  <article>{body_html}</article>
  <aside class="toc"><b>En esta página</b>{toc_links or '<span class="mu">—</span>'}</aside>
</div>
<script>
const SEARCH_IDX = {search_index_json};
document.getElementById('docSearch').addEventListener('input', e => {{
  const q = e.target.value.trim().toLowerCase();
  document.querySelectorAll('#navList a').forEach(a => {{
    if (!q) {{ a.style.display = ''; return; }}
    const item = SEARCH_IDX.find(x => x.slug === a.dataset.slug);
    const hit = a.textContent.toLowerCase().includes(q) || (item && item.text.includes(q));
    a.style.display = hit ? '' : 'none';
  }});
}});
function copyCode(btn){{
  const c = btn.closest('.code-box').querySelector('code').textContent;
  navigator.clipboard.writeText(c);
  const old = btn.textContent; btn.textContent = '¡Copiado!'; setTimeout(() => btn.textContent = old, 1500);
}}
</script>
</body>
</html>
"""


def main() -> None:
    ap = argparse.ArgumentParser(description="Genera el sitio estático de Detoprox y el Playground WASM.")
    ap.add_argument("--out", default="dist-site", help="Directorio de salida (por defecto: dist-site)")
    ap.add_argument("--allow-missing-wasm", action="store_true", help="Permite generar el sitio sin build/wasm (útil para pruebas en CI sin Emscripten)")
    args = ap.parse_args()

    out = os.path.abspath(args.out)
    wasm_js = os.path.join(ROOT, "build", "wasm", "dpx_playground.js")
    wasm_bin = os.path.join(ROOT, "build", "wasm", "dpx_playground.wasm")

    if not args.allow_missing_wasm and not (os.path.exists(wasm_js) and os.path.exists(wasm_bin)):
        raise SystemExit(
            "error: faltan build/wasm/dpx_playground.{js,wasm}. "
            "Ejecuta 'bash wasm/build_wasm.sh' primero (o usa --allow-missing-wasm para pruebas HTML)."
        )

    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(os.path.join(out, "docs"), exist_ok=True)
    os.makedirs(os.path.join(out, "playground"), exist_ok=True)

    version = read_version()
    open(os.path.join(out, ".nojekyll"), "w", encoding="utf-8").write("")
    open(os.path.join(out, "index.html"), "w", encoding="utf-8").write(build_index(version))

    shutil.copy2(os.path.join(ROOT, "site", "playground.html"), os.path.join(out, "playground", "index.html"))
    if os.path.exists(wasm_js) and os.path.exists(wasm_bin):
        shutil.copy2(wasm_js, os.path.join(out, "playground", "dpx_playground.js"))
        shutil.copy2(wasm_bin, os.path.join(out, "playground", "dpx_playground.wasm"))

    for inst in ("install.sh", "install.ps1"):
        src = os.path.join(ROOT, "packaging", inst)
        if os.path.exists(src):
            shutil.copy2(src, os.path.join(out, inst))

    # Construir índice de búsqueda primero
    docs_parsed = []
    search_index = []
    for slug, rel, label in DOC_SOURCES:
        full = os.path.join(ROOT, rel)
        if not os.path.exists(full):
            continue
        md = open(full, encoding="utf-8").read()
        body_html, toc = md_to_html(md)
        docs_parsed.append((slug, label, body_html, toc))
        plain = re.sub(r"\s+", " ", re.sub(r"```.*?```", " ", md, flags=re.S)).lower()[:4000]
        search_index.append({"slug": slug, "title": label, "text": plain})

    idx_json = json.dumps(search_index, ensure_ascii=False)
    for slug, label, body_html, toc in docs_parsed:
        page = build_doc_page(version, slug, label, body_html, toc, idx_json)
        open(os.path.join(out, "docs", f"{slug}.html"), "w", encoding="utf-8").write(page)

    print(f"Sitio generado en {out} ({len(docs_parsed)} páginas de documentación, v{version})")


if __name__ == "__main__":
    main()
