// Detoprox para VS Code — errores en vivo (usa `dpx check - --json`) y comandos para ejecutar.
// Sin dependencias ni paso de compilación: JavaScript plano.
"use strict";
const cp = require("child_process");
const LS = require("./language.js");

/** Convierte la salida de `dpx check --json` en datos de diagnóstico independientes de VS Code (0-based). */
function toDiagnosticData(stdout) {
  let j;
  try { j = JSON.parse(stdout); } catch (e) { return [{ line: 0, col: 0, message: "dpx devolvió una respuesta no válida", suggestion: null }]; }
  return (j.diagnostics || []).map((d) => ({
    line: Math.max(0, (d.line || 1) - 1),
    col: Math.max(0, (d.col || 1) - 1),
    message: d.message + (d.suggestion ? "" : ""),
    suggestion: d.suggestion || null,
  }));
}

/** Ejecuta `dpx check - --json` con el texto dado (aunque no esté guardado). */
function runCheck(dpxPath, text, name) {
  return new Promise((resolve) => {
    const child = cp.execFile(dpxPath, ["check", "-", "--json", "--name", name], { timeout: 5000, maxBuffer: 1 << 20 }, (err, stdout) => {
      if (err && !stdout) return resolve({ error: err.code === "ENOENT" ? "No se encontró 'dpx'. Configura detoprox.path." : String(err.message) });
      resolve({ diagnostics: toDiagnosticData(stdout) });
    });
    child.stdin.on("error", () => {});
    child.stdin.end(text);
  });
}

function activate(context) {
  const vscode = require("vscode");
  const collection = vscode.languages.createDiagnosticCollection("detoprox");
  context.subscriptions.push(collection);
  let warnedMissing = false;
  const timers = new Map();

  async function validate(doc) {
    if (doc.languageId !== "detoprox") return;
    const cfg = vscode.workspace.getConfiguration("detoprox");
    const res = await runCheck(cfg.get("path", "dpx"), doc.getText(), doc.fileName);
    if (res.error) {
      collection.delete(doc.uri);
      if (!warnedMissing) { warnedMissing = true; vscode.window.showWarningMessage("Detoprox: " + res.error); }
      return;
    }
    collection.set(doc.uri, res.diagnostics.map((d) => {
      const line = Math.min(d.line, doc.lineCount - 1);
      const range = doc.getWordRangeAtPosition(new vscode.Position(line, d.col)) || new vscode.Range(line, d.col, line, d.col + 1);
      const diag = new vscode.Diagnostic(range, d.message, vscode.DiagnosticSeverity.Error);
      diag.source = "dpx";
      return diag;
    }));
  }

  function schedule(doc, delay) {
    const key = doc.uri.toString();
    clearTimeout(timers.get(key));
    timers.set(key, setTimeout(() => validate(doc), delay));
  }

  context.subscriptions.push(
    vscode.workspace.onDidOpenTextDocument((d) => schedule(d, 0)),
    vscode.workspace.onDidSaveTextDocument((d) => schedule(d, 0)),
    vscode.workspace.onDidChangeTextDocument((e) => {
      if (vscode.workspace.getConfiguration("detoprox").get("checkOnType", true)) schedule(e.document, 300);
    }),
    vscode.workspace.onDidCloseTextDocument((d) => collection.delete(d.uri)),
    vscode.commands.registerCommand("detoprox.run", () => {
      const ed = vscode.window.activeTextEditor;
      if (!ed || ed.document.languageId !== "detoprox") return vscode.window.showInformationMessage("Abre un archivo .dpx primero.");
      ed.document.save().then(() => {
        const cfg = vscode.workspace.getConfiguration("detoprox");
        const t = vscode.window.createTerminal("Detoprox");
        t.show();
        t.sendText(JSON.stringify(cfg.get("path", "dpx")) + " run " + JSON.stringify(ed.document.fileName) + " --port " + Number(cfg.get("port", 3000)));
      });
    }),
    vscode.commands.registerCommand("detoprox.studio", () => {
      const ed = vscode.window.activeTextEditor;
      if (!ed || ed.document.languageId !== "detoprox") return vscode.window.showInformationMessage("Abre un archivo .dpx primero.");
      ed.document.save().then(() => {
        const cfg = vscode.workspace.getConfiguration("detoprox");
        const port = Number(cfg.get("port", 3000));
        const t = vscode.window.createTerminal("Detoprox Studio");
        t.show();
        t.sendText(JSON.stringify(cfg.get("path", "dpx")) + " studio " + JSON.stringify(ed.document.fileName) + " --port " + port);
        setTimeout(() => vscode.env.openExternal(vscode.Uri.parse("http://localhost:" + port + "/studio")), 800);
      });
    }),
    vscode.commands.registerCommand("detoprox.openPanel", () => {
      const port = Number(vscode.workspace.getConfiguration("detoprox").get("port", 3000));
      vscode.env.openExternal(vscode.Uri.parse("http://localhost:" + port));
    })
  );
  // Autocompletado y ayuda al pasar el cursor (lógica en language.js, probada sin VS Code).
  const KIND = {
    keyword: vscode.CompletionItemKind.Keyword, type: vscode.CompletionItemKind.TypeParameter, field: vscode.CompletionItemKind.Field,
    function: vscode.CompletionItemKind.Function, model: vscode.CompletionItemKind.Class, annotation: vscode.CompletionItemKind.Property,
    value: vscode.CompletionItemKind.EnumMember,
  };
  context.subscriptions.push(
    vscode.languages.registerCompletionItemProvider("detoprox", {
      provideCompletionItems(doc, pos) {
        return LS.completions(doc.getText(), pos.line, pos.character).map((c) => {
          const it = new vscode.CompletionItem(c.label, KIND[c.kind] || vscode.CompletionItemKind.Text);
          it.detail = c.detail;
          if (c.doc) it.documentation = new vscode.MarkdownString(c.doc);
          if (c.snippet) it.insertText = new vscode.SnippetString(c.snippet);
          return it;
        });
      },
    }, " ", "(", ":", "\""),
    vscode.languages.registerHoverProvider("detoprox", {
      provideHover(doc, pos) {
        const h = LS.hoverAt(doc.getText(), pos.line, pos.character);
        return h ? new vscode.Hover(new vscode.MarkdownString(h.markdown), new vscode.Range(h.line, h.start, h.line, h.end)) : null;
      },
    }),
    vscode.commands.registerCommand("detoprox.preview", () => {
      const port = Number(vscode.workspace.getConfiguration("detoprox").get("port", 3000));
      const panel = vscode.window.createWebviewPanel("detoproxPreview", "Detoprox: vista previa", vscode.ViewColumn.Beside, { enableScripts: true });
      const url = "http://localhost:" + port + "/";
      panel.webview.html = `<!doctype html><html><head><meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="default-src 'none'; frame-src http://localhost:* http://127.0.0.1:*; style-src 'unsafe-inline';"><style>html,body,iframe{margin:0;padding:0;width:100%;height:100%;border:0}</style></head><body><iframe src="${url}"></iframe></body></html>`;
    })
  );
  vscode.workspace.textDocuments.forEach((d) => schedule(d, 0));
}

function deactivate() {}

module.exports = { activate, deactivate, toDiagnosticData, runCheck };
