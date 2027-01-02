// Prueba del módulo WebAssembly de Detoprox en Node 22.
const assert = require("node:assert/strict");
const path = require("node:path");
const createDetoproxWasm = require(path.resolve(__dirname, "../build/wasm/dpx_playground.js"));

(async () => {
  const mod = await createDetoproxWasm();
  const version = mod.cwrap("dpx_wasm_version", "string", []);
  const templates = mod.cwrap("dpx_wasm_templates", "string", []);
  const compile = mod.cwrap("dpx_wasm_compile", "string", ["string"]);
  const simReset = mod.cwrap("dpx_wasm_sim_reset", "string", ["string"]);
  const simReq = mod.cwrap("dpx_wasm_sim_request", "string", ["string"]);

  const call = (req) => JSON.parse(simReq(JSON.stringify(req)));

  // 1. Versión y plantillas
  assert.equal(version(), "1.3.1");
  const tplRes = JSON.parse(templates());
  assert.equal(tplRes.version, "1.3.1");
  assert.ok(tplRes.prompt.includes(".dpx"));
  assert.ok(tplRes.templates.length >= 10, `esperaba >= 10 plantillas, hay ${tplRes.templates.length}`);
  const crm = tplRes.templates.find((t) => t.name === "crm_v12");
  assert.ok(crm && crm.body.includes("owner") && crm.body.includes("child_sum"));

  // 2. Compilación de todas las plantillas y sugerencia de error
  for (const t of tplRes.templates) {
    const c = JSON.parse(compile(t.body));
    assert.equal(c.ok, true, `plantilla ${t.name} falló: ${JSON.stringify(c)}`);
  }
  const bad = JSON.parse(compile("model A {\n  x: txt\n}\n"));
  assert.equal(bad.ok, false);
  assert.equal(bad.diagnostics[0].line, 2);
  assert.equal(bad.diagnostics[0].suggestion, "text");

  const ok = JSON.parse(compile(crm.body));
  assert.equal(ok.ok, true);
  assert.ok(ok.formatted.includes("model Cuenta"));
  assert.ok(ok.openapi.openapi === "3.0.3");
  assert.ok(ok.ts.includes("ownerField?: string | null"));

  // 3. Simulación completa con crm_v12
  const rst = JSON.parse(simReset(crm.body));
  assert.equal(rst.ok, true);
  assert.deepEqual(rst.roles, ["vendedor", "gerente", "admin"]);

  // /_me y owner/own
  const meAna = call({ method: "GET", path: "/_me", user: "ana", role: "vendedor" });
  assert.equal(meAna.status, 200);
  assert.equal(meAna.body.can.cuentas.ownerField, "propietario");
  assert.deepEqual(meAna.body.can.cuentas.ownOnly.sort(), ["delete", "read", "update"]);

  // Auto-asignación y bloqueo anti-spoofing
  const c1 = call({ method: "POST", path: "/api/cuentas", body: { nombre: "Acme" }, user: "ana", role: "vendedor" });
  assert.equal(c1.status, 201);
  assert.equal(c1.body.propietario, "ana");
  assert.equal(c1.body.num_ops, 0);

  const spoof = call({ method: "POST", path: "/api/cuentas", body: { nombre: "Fake", propietario: "luis" }, user: "ana", role: "vendedor" });
  assert.equal(spoof.status, 403);

  const c2 = call({ method: "POST", path: "/api/cuentas", body: { nombre: "Beta" }, user: "luis", role: "vendedor" });
  assert.equal(c2.status, 201);
  assert.equal(c2.body.propietario, "luis");

  // Listado filtrado por read own vs gerente
  const listAna = call({ method: "GET", path: "/api/cuentas", user: "ana", role: "vendedor" });
  assert.equal(listAna.body.total, 1);
  assert.equal(listAna.body.data[0].nombre, "Acme");

  const listGer = call({ method: "GET", path: "/api/cuentas", user: "ger", role: "gerente" });
  assert.equal(listGer.body.total, 2);

  // GET ajeno -> 403
  assert.equal(call({ method: "GET", path: `/api/cuentas/${c2.body.id}`, user: "ana", role: "vendedor" }).status, 403);

  // Flow guard require antes de oportunidades -> 422
  const failClose = call({ method: "PUT", path: `/api/cuentas/${c1.body.id}`, body: { estado: "cerrada" }, user: "ana", role: "vendedor" });
  assert.equal(failClose.status, 422);
  assert.ok(failClose.body.error.details[0].message.includes("oportunidad"));

  // Crear oportunidades y probar max_count / max_sum / child_count / child_sum
  const o1 = call({ method: "POST", path: "/api/oportunidades", body: { cuenta: c1.body.id, titulo: "Op 1", monto: 4000 }, user: "ana", role: "vendedor" });
  const o2 = call({ method: "POST", path: "/api/oportunidades", body: { cuenta: c1.body.id, titulo: "Op 2", monto: 3000 }, user: "ana", role: "vendedor" });
  const o3 = call({ method: "POST", path: "/api/oportunidades", body: { cuenta: c1.body.id, titulo: "Op 3", monto: 1000 }, user: "ana", role: "vendedor" });
  assert.equal(o1.status, 201);
  assert.equal(o2.status, 201);
  assert.equal(o3.status, 201);

  const o4Count = call({ method: "POST", path: "/api/oportunidades", body: { cuenta: c1.body.id, titulo: "Op 4", monto: 100 }, user: "ana", role: "vendedor" });
  assert.equal(o4Count.status, 422);
  assert.ok(o4Count.body.error.details[0].message.includes("Máximo 3"));

  // Marcar o3 como perdida libera cupo y permite probar max_sum
  const o3Lost = call({ method: "PUT", path: `/api/oportunidades/${o3.body.id}`, body: { estado: "perdida" }, user: "ana", role: "vendedor" });
  assert.equal(o3Lost.status, 200);
  const oSumFail = call({ method: "POST", path: "/api/oportunidades", body: { cuenta: c1.body.id, titulo: "Grande", monto: 4000 }, user: "ana", role: "vendedor" });
  assert.equal(oSumFail.status, 422);
  assert.ok(oSumFail.body.error.details[0].message.includes("10000"));

  // Transición con acción automática `on ganada set cierre = today()`
  const o1Win = call({ method: "PUT", path: `/api/oportunidades/${o1.body.id}`, body: { estado: "ganada" }, user: "ana", role: "vendedor" });
  assert.equal(o1Win.status, 200);
  assert.ok(o1Win.body.cierre && o1Win.body.cierre.length === 10);

  // child_count / child_sum en Cuenta + summary sobre calculados
  const c1After = call({ method: "GET", path: `/api/cuentas/${c1.body.id}`, user: "ana", role: "vendedor" });
  assert.equal(c1After.body.num_ops, 3);
  assert.equal(c1After.body.total_monto, 8000);

  const sumGer = call({ method: "GET", path: "/api/cuentas/summary", query: { group: "propietario", sum: "num_ops,total_monto" }, user: "ger", role: "gerente" });
  assert.equal(sumGer.status, 200);
  assert.equal(sumGer.body.group, "propietario");
  assert.equal(sumGer.body.total.count, 2);
  assert.equal(sumGer.body.total.sum_total_monto, 8000);
  assert.equal(sumGer.body.total.sum_num_ops, 3);
  const rowAna = sumGer.body.rows.find((r) => r.propietario === "ana");
  const rowLuis = sumGer.body.rows.find((r) => r.propietario === "luis");
  assert.ok(rowAna && rowAna.sum_total_monto === 8000 && rowAna.sum_num_ops === 3);
  assert.ok(rowLuis && rowLuis.sum_total_monto === 0 && rowLuis.sum_num_ops === 0);

  const sumGlobal = call({ method: "GET", path: "/api/cuentas/summary", query: { sum: "total_monto" }, user: "ger", role: "gerente" });
  assert.equal(sumGlobal.status, 200);
  assert.equal(sumGlobal.body.group, null);
  assert.equal(sumGlobal.body.rows.length, 1);
  assert.equal(sumGlobal.body.rows[0].sum_total_monto, 8000);

  const sumBadOrd = call({ method: "GET", path: "/api/cuentas/summary", query: { order: "inexistente" }, user: "ger", role: "gerente" });
  assert.equal(sumBadOrd.status, 400);

  // Ahora sí puede cerrar la cuenta
  const c1Close = call({ method: "PUT", path: `/api/cuentas/${c1.body.id}`, body: { estado: "cerrada" }, user: "ana", role: "vendedor" });
  assert.equal(c1Close.status, 200);

  // Sin motivo no archiva
  const c1ArchFail = call({ method: "PUT", path: `/api/cuentas/${c1.body.id}`, body: { estado: "archivada" }, user: "ana", role: "vendedor" });
  assert.equal(c1ArchFail.status, 422);
  const c1ArchOk = call({ method: "PUT", path: `/api/cuentas/${c1.body.id}`, body: { estado: "archivada", motivo: "Cierre anual" }, user: "ana", role: "vendedor" });
  assert.equal(c1ArchOk.status, 200);

  // on_delete cascade + auditoría solo admin
  assert.equal(call({ method: "GET", path: "/api/_audit", user: "ger", role: "gerente" }).status, 403);
  const aud = call({ method: "GET", path: "/api/_audit", user: "root", role: "admin" });
  assert.equal(aud.status, 200);
  assert.ok(aud.body.total >= 5);

  const del = call({ method: "DELETE", path: `/api/cuentas/${c1.body.id}`, user: "ana", role: "vendedor" });
  assert.equal(del.status, 204);
  const opsLeft = call({ method: "GET", path: "/api/oportunidades", user: "ger", role: "gerente" });
  assert.equal(opsLeft.body.total, 0);

  console.log("WASM_TEST_OK (todas las pruebas del núcleo y simulador pasaron)");
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
