#!/usr/bin/env python3
"""Para com erro se uma pasta a partilhar tiver a ROM, conteudo tirado dela, programas compilados ou dados pessoais.
uso: confirmar_limpo.py launcher|repositorio PASTA [ROM]
"""
import getpass
import os
import re
import subprocess
import sys

RES = "Eight Reds Launcher.app/Contents/Resources/"
LAUNCHER = {
    "README.txt", "CREDITS.txt", "LICENSE.txt",
    "Eight Reds Launcher.app/Contents/Info.plist", "Eight Reds Launcher.app/Contents/MacOS/launcher",
    "Eight Reds Launcher.app/Contents/_CodeSignature/CodeResources",
} | {RES + n for n in ("icone.icns", "construir.sh", "bgfx_unix.sh", "transferir.py", "imagens_dos_modelos.py", "transferencias.txt", "CREDITOS.txt",
                       "LICENCA.txt", "alteracoes.patch")}
TEXT = r"\.(c|h|m|cpp|sc|py|sh|command|bat|cs|patch|md|txt|yml|yaml)$|(^|/)(Makefile|LICENSE|\.gitignore|\.gitattributes)$"
TABLE = r"(?:0x[0-9A-Fa-f]{2,8}\s*,\s*){24}"
SHADERS = {
    "codigo/src/pc/gfx/gfx_bgfx_shaders.h",
    "codigo/src/pc/gfx/gfx_bgfx_shaders_mtl.h",
}  # As unicas tabelas permitidas: os shaders de src/pc/gfx/shaders, compilados


def main():
    kind, package = sys.argv[1:3]
    rom = sys.argv[3] if len(sys.argv) > 3 else ""
    problems = []
    found = {}
    for folder, folders, names in os.walk(package):
        if ".git" in folders:
            folders.remove(".git")
        for name in names:
            path = os.path.join(folder, name)
            with open(path, "rb") as f:
                found[os.path.relpath(path, package).replace(os.sep, "/")] = f.read()

    prefix = RES if kind == "launcher" else ""
    ours = {n for n in found if n.startswith(prefix + "codigo/")}
    if kind == "launcher":
        texts = ours
        problems += ["a mais: " + n for n in sorted(set(found) - LAUNCHER - ours)] + ["em falta: " + n for n in sorted(LAUNCHER - set(found))]
    else:
        texts = set(found)
    if not ours or prefix + "alteracoes.patch" not in found:
        problems.append("falta o codigo")
    for name in sorted(texts):
        content = found[name]
        if not re.search(TEXT, name):
            problems.append("tipo de ficheiro inesperado: " + name)
        try:
            text = content.decode()
        except UnicodeDecodeError:
            text = "\0"
        if "\0" in text:
            problems.append("nao e texto: " + name)
        elif re.search(TABLE, text) and name not in {prefix + s for s in SHADERS}:
            problems.append("uma tabela de dados, que pode ter vindo da ROM, em " + name)

    patch = found.get(prefix + "alteracoes.patch", b"").decode()
    for name in re.findall(r"^\+\+\+ b/(.*)$", patch, re.M):
        if not re.search(TEXT, name):
            problems.append("ficheiro inesperado nas alteracoes: " + name)
    if "GIT binary patch" in patch or "Binary files" in patch:
        problems.append("dados binarios nas alteracoes")
    if re.search(TABLE, "\n".join(l[1:] for l in patch.split("\n") if l.startswith("+"))):
        problems.append("uma tabela de dados nas alteracoes, que pode ter vindo da ROM")

    # Pedacos da ROM (menos os que sao iguais por serem so repeticoes)
    if os.path.exists(rom):
        with open(rom, "rb") as f:
            data = f.read()
        blocks = {data[i:i + 32] for i in range(0, len(data) - 31, 32)}
        blocks = {b for b in blocks if len(set(b)) > 12}
        compiled = {}
        for shader_path in SHADERS:
            shaders = found.get(prefix + shader_path, b"").decode()
            if shaders:
                compiled[prefix + shader_path + " (os numeros)"] = bytes(int(n, 16) for n in re.findall(r"\b0x([0-9A-Fa-f]{2})\b", shaders))
        for name, content in {**found, **compiled}.items():
            if any(content[i:i + 32] in blocks for i in range(len(content) - 31)):
                problems.append("dados iguais aos da ROM em " + name)
    else:
        print("Aviso: sem a ROM, nao foi comparado com ela")

    # Um nome de utilizador curto ("user") aparece em qualquer texto: esse so conta dentro de um caminho
    user = getpass.getuser()
    personal = {user, os.path.expanduser("~")} if len(user) > 7 else {"/" + user + "/", "\\" + user + "\\", os.path.expanduser("~")}
    for key in ("user.name", "user.email"):
        r = subprocess.run(["git", "config", key], capture_output=True, text=True)
        personal.add(r.stdout.strip())
    for name, content in found.items():
        for p in personal:
            if len(p) > 3 and p.encode().lower() in content.lower():
                problems.append("dados pessoais em " + name)
    if problems:
        sys.exit("Isto nao pode ser partilhado:\n  " + "\n  ".join(problems))
    print("Limpo: %d ficheiros, %d KB" % (len(found), sum(map(len, found.values())) // 1024))


main()
