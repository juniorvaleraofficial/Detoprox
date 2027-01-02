#!/usr/bin/env python3
"""Genera la fórmula de Homebrew y los manifiestos de winget para Detoprox."""
import argparse
import os
import re
import subprocess
import tempfile
import urllib.request

REPO = "juniorvaleraofficial/Detoprox"


def read_sha(path: str) -> str:
    txt = open(path, encoding="utf-8").read().strip()
    m = re.match(r"^([0-9a-fA-F]{64})\b", txt)
    if not m:
        raise ValueError(f"SHA-256 inválido en {path}: {txt!r}")
    return m.group(1).lower()


def validate_sha(name: str, val: str) -> str:
    v = val.strip().lower()
    if not re.fullmatch(r"[0-9a-f]{64}", v):
        raise ValueError(f"SHA-256 inválido para {name}: {val!r}")
    return v


def fetch_sha_from_release(tag: str, asset: str, tmpdir: str) -> str:
    # Intentar primero con gh release download; si falla, urllib contra GitHub Releases público
    dest = os.path.join(tmpdir, asset)
    r = subprocess.run(
        ["gh", "release", "download", tag, "-p", asset, "-D", tmpdir, "--clobber"],
        capture_output=True,
        text=True,
    )
    if r.returncode != 0 or not os.path.exists(dest):
        url = f"https://github.com/{REPO}/releases/download/{tag}/{asset}"
        urllib.request.urlretrieve(url, dest)
    return read_sha(dest)


def generate(version: str, sha_linux: str, sha_macos: str, sha_windows: str, out_dir: str) -> None:
    version = version.lstrip("v")
    tag = f"v{version}"
    sha_linux = validate_sha("linux", sha_linux)
    sha_macos = validate_sha("macos", sha_macos)
    sha_windows = validate_sha("windows", sha_windows)

    url_linux = f"https://github.com/{REPO}/releases/download/{tag}/dpx-{tag}-Linux-x86_64.tar.gz"
    url_macos = f"https://github.com/{REPO}/releases/download/{tag}/dpx-{tag}-macOS-arm64.tar.gz"
    url_windows = f"https://github.com/{REPO}/releases/download/{tag}/dpx-{tag}-Windows-x86_64.zip"

    hb_dir = os.path.join(out_dir, "homebrew")
    wg_dir = os.path.join(out_dir, "winget")
    os.makedirs(hb_dir, exist_ok=True)
    os.makedirs(wg_dir, exist_ok=True)

    formula = f'''class Detoprox < Formula
  desc "Compilador declarativo spec-to-system (.dpx -> API REST, SQLite, Web UI y Studio)"
  homepage "https://github.com/{REPO}"
  version "{version}"
  license "MIT"

  on_macos do
    url "{url_macos}"
    sha256 "{sha_macos}"
  end

  on_linux do
    url "{url_linux}"
    sha256 "{sha_linux}"
  end

  def install
    bin.install "dpx"
    pkgshare.install "examples" if Dir.exist?("examples")
  end

  test do
    assert_match "dpx {version}", shell_output("#{{bin}}/dpx version")
  end
end
'''
    open(os.path.join(hb_dir, "detoprox.rb"), "w", encoding="utf-8").write(formula)

    wg_version = f'''# yaml-language-server: $schema=https://aka.ms/winget-manifest.version.1.6.0.schema.json

PackageIdentifier: JuniorValera.Detoprox
PackageVersion: {version}
DefaultLocale: es-ES
ManifestType: version
ManifestVersion: 1.6.0
'''

    wg_installer = f'''# yaml-language-server: $schema=https://aka.ms/winget-manifest.installer.1.6.0.schema.json

PackageIdentifier: JuniorValera.Detoprox
PackageVersion: {version}
InstallerType: zip
NestedInstallerType: portable
NestedInstallerFiles:
  - RelativeFilePath: dpx-{tag}-Windows-x86_64\\dpx.exe
    PortableCommandAlias: dpx
Installers:
  - Architecture: x64
    InstallerUrl: {url_windows}
    InstallerSha256: {sha_windows.upper()}
ManifestType: installer
ManifestVersion: 1.6.0
'''

    wg_es = f'''# yaml-language-server: $schema=https://aka.ms/winget-manifest.defaultLocale.1.6.0.schema.json

PackageIdentifier: JuniorValera.Detoprox
PackageVersion: {version}
PackageLocale: es-ES
Publisher: Junior Valera
PublisherUrl: https://github.com/juniorvaleraofficial
PackageName: Detoprox
PackageUrl: https://github.com/{REPO}
License: MIT
LicenseUrl: https://github.com/{REPO}/blob/main/LICENSE
ShortDescription: Convierte archivos declarativos .dpx en API REST, SQLite, panel web y Studio.
Description: Detoprox es una herramienta spec-to-system en C++17 con SQLite embebido que transforma un archivo .dpx en una API REST, base de datos SQLite, panel web, OpenAPI 3.0, cliente TypeScript, servidor LSP y Detoprox Studio.
Tags:
  - cli
  - api
  - rest
  - sqlite
  - dsl
  - low-code
ReleaseNotesUrl: https://github.com/{REPO}/releases/tag/{tag}
ManifestType: defaultLocale
ManifestVersion: 1.6.0
'''

    wg_en = f'''# yaml-language-server: $schema=https://aka.ms/winget-manifest.locale.1.6.0.schema.json

PackageIdentifier: JuniorValera.Detoprox
PackageVersion: {version}
PackageLocale: en-US
Publisher: Junior Valera
PublisherUrl: https://github.com/juniorvaleraofficial
PackageName: Detoprox
PackageUrl: https://github.com/{REPO}
License: MIT
LicenseUrl: https://github.com/{REPO}/blob/main/LICENSE
ShortDescription: Turn declarative .dpx specs into a REST API, SQLite DB, web panel, and Studio.
Description: Detoprox is a C++17 spec-to-system tool with embedded SQLite that compiles a single .dpx file into a REST API, SQLite database, web admin UI, OpenAPI 3.0 docs, TypeScript client, LSP server, and Detoprox Studio.
Tags:
  - cli
  - api
  - rest
  - sqlite
  - dsl
  - low-code
ReleaseNotesUrl: https://github.com/{REPO}/releases/tag/{tag}
ManifestType: locale
ManifestVersion: 1.6.0
'''

    open(os.path.join(wg_dir, "JuniorValera.Detoprox.yaml"), "w", encoding="utf-8").write(wg_version)
    open(os.path.join(wg_dir, "JuniorValera.Detoprox.installer.yaml"), "w", encoding="utf-8").write(wg_installer)
    open(os.path.join(wg_dir, "JuniorValera.Detoprox.locale.es-ES.yaml"), "w", encoding="utf-8").write(wg_es)
    open(os.path.join(wg_dir, "JuniorValera.Detoprox.locale.en-US.yaml"), "w", encoding="utf-8").write(wg_en)


def main() -> None:
    ap = argparse.ArgumentParser(description="Genera manifiestos Homebrew y winget para Detoprox.")
    ap.add_argument("--version", help="Versión sin 'v', p. ej. 1.3.0")
    ap.add_argument("--dir", help="Directorio que contiene los archivos *.sha256 descargados")
    ap.add_argument("--from-release", dest="from_release", help="Descarga los *.sha256 desde un release de GitHub (p. ej. v1.2.0)")
    ap.add_argument("--sha-linux", dest="sha_linux")
    ap.add_argument("--sha-macos", dest="sha_macos")
    ap.add_argument("--sha-windows", dest="sha_windows")
    ap.add_argument("--out-dir", dest="out_dir", default="packaging")
    args = ap.parse_args()

    if args.from_release:
        tag = args.from_release if args.from_release.startswith("v") else f"v{args.from_release}"
        version = tag.lstrip("v")
        with tempfile.TemporaryDirectory() as tmp:
            sl = fetch_sha_from_release(tag, f"dpx-{tag}-Linux-x86_64.tar.gz.sha256", tmp)
            sm = fetch_sha_from_release(tag, f"dpx-{tag}-macOS-arm64.tar.gz.sha256", tmp)
            sw = fetch_sha_from_release(tag, f"dpx-{tag}-Windows-x86_64.zip.sha256", tmp)
        generate(version, sl, sm, sw, args.out_dir)
    elif args.dir:
        if not args.version:
            raise SystemExit("error: --dir requiere --version")
        version = args.version.lstrip("v")
        tag = f"v{version}"
        sl = read_sha(os.path.join(args.dir, f"dpx-{tag}-Linux-x86_64.tar.gz.sha256"))
        sm = read_sha(os.path.join(args.dir, f"dpx-{tag}-macOS-arm64.tar.gz.sha256"))
        sw = read_sha(os.path.join(args.dir, f"dpx-{tag}-Windows-x86_64.zip.sha256"))
        generate(version, sl, sm, sw, args.out_dir)
    else:
        if not (args.version and args.sha_linux and args.sha_macos and args.sha_windows):
            raise SystemExit("error: especifica --from-release, --dir + --version, o --version + --sha-linux/macos/windows")
        generate(args.version, args.sha_linux, args.sha_macos, args.sha_windows, args.out_dir)

    print(f"Manifiestos generados en {args.out_dir}/homebrew y {args.out_dir}/winget")


if __name__ == "__main__":
    main()
