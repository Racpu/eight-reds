#!/usr/bin/env python3
"""Descarrega os grupos pedidos de transferencias.txt e confirma cada ficheiro.
uso: transferir.py LISTA PASTA GRUPO...

Os ficheiros que ja la estao e estao certos nao sao descarregados outra vez.
"""
import hashlib
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor


def is_good(item):
    kind, code, size, path = item["kind"], item["code"], item["size"], item["path"]
    if not os.path.isfile(path) or os.path.getsize(path) != size:
        return False
    with open(path, "rb") as f:
        data = f.read()
    if kind == "git":  # O codigo que o git da a cada ficheiro
        return hashlib.sha1(b"blob %d\0" % size + data).hexdigest() == code
    return hashlib.sha256(data).hexdigest() == code


def size_of(path):
    try:
        return os.path.getsize(path)
    except OSError:
        return 0


def fetch(items, done, total):
    config = "".join('url = "%s"\noutput = "%s"\n' % (i["url"], i["path"] + ".parte") for i in items)
    curl = subprocess.Popen(["/usr/bin/curl", "--config", "-", "--parallel", "--parallel-max", "12", "--silent", "--show-error",
                             "--fail", "--location", "--proto", "=https", "--retry", "4", "--connect-timeout", "20",
                             "--speed-limit", "500", "--speed-time", "60"], stdin=subprocess.PIPE)
    curl.stdin.write(config.encode())
    curl.stdin.close()
    while curl.poll() is None:
        time.sleep(0.5)
        print("@parte %.3f" % min(1, (done + sum(size_of(i["path"] + ".parte") for i in items)) / total), flush=True)
    for i in items:
        if os.path.exists(i["path"] + ".parte"):
            os.replace(i["path"] + ".parte", i["path"])


def main():
    listing, folder, groups = sys.argv[1], sys.argv[2], sys.argv[3:]
    items = []
    with open(listing) as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            group, kind, code, size, url, path = line.rstrip("\n").split("|")
            if group in groups:
                items.append({"kind": kind, "code": code, "size": int(size), "url": url, "path": os.path.join(folder, group, path)})
    total = max(1, sum(i["size"] for i in items))
    for i in items:
        os.makedirs(os.path.dirname(i["path"]), exist_ok=True)
    for attempt in range(3):
        with ThreadPoolExecutor(8) as pool:
            good = list(pool.map(is_good, items))
        missing = [i for i, ok in zip(items, good) if not ok]
        if not missing:
            print("@parte 1", flush=True)
            return
        if attempt < 2:
            fetch(missing, total - sum(i["size"] for i in missing), total)
    for i in missing[:10]:
        print("falhou: " + i["url"], file=sys.stderr)
    sys.exit("%d ficheiros nao foram descarregados ou nao sao os esperados" % len(missing))


main()
