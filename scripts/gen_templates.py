#!/usr/bin/env python3
"""Genera src/templates.hpp (plantillas de `dpx new`, desde examples/*.dpx) y src/prompt.hpp (`dpx prompt`, desde docs/PARA_IA.md)."""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent
out = ["// GENERADO por scripts/gen_templates.py — no editar a mano.", "#pragma once", "#include <utility>", "namespace dpx {",
       "struct Template { const char* name; const char* body; };", "static const Template TEMPLATES[] = {"]
for p in sorted((root / "examples").glob("*.dpx")):
    out.append(f'  {{"{p.stem}", R"DTP({p.read_text(encoding="utf-8")})DTP"}},')
out += ["};", "}  // namespace dpx", ""]
(root / "src" / "templates.hpp").write_text("\n".join(out), encoding="utf-8")
print("src/templates.hpp generado")

guide = (root / "docs" / "PARA_IA.md").read_text(encoding="utf-8")
assert ')DPXGUIDE"' not in guide
(root / "src" / "prompt.hpp").write_text("// GENERADO por scripts/gen_templates.py desde docs/PARA_IA.md — no editar a mano.\n#pragma once\nnamespace dpx {\nstatic const char* PROMPT_GUIDE = R\"DPXGUIDE(" + guide + ")DPXGUIDE\";\n}  // namespace dpx\n", encoding="utf-8")
print("src/prompt.hpp generado")
