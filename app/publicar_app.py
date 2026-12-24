# Publica el APK de la app en GitHub Releases (tag app-vX.Y.Z) para que la app se actualice sola.
#   python publicar_app.py sync       -> copia la versión de src/version.js a app.json (antes de compilar)
#   python publicar_app.py publicar   -> sube ../MatrizLED.apk a la release app-v<versión>
import json, os, re, subprocess, sys, urllib.request, urllib.error

REPO_OWNER, REPO_NAME = "FranC-py", "matriz-led"
API = "https://api.github.com"
AQUI = os.path.dirname(os.path.abspath(__file__))


def version():
    with open(os.path.join(AQUI, "src", "version.js"), encoding="utf-8") as f:
        return re.search(r"VERSION_APP\s*=\s*'([^']+)'", f.read()).group(1)


def sync():
    v = version()
    p = os.path.join(AQUI, "app.json")
    with open(p, encoding="utf-8") as f:
        cfg = json.load(f)
    a, b, c = (list(map(int, v.split("."))) + [0, 0, 0])[:3]
    cfg["expo"]["version"] = v
    cfg["expo"]["android"]["versionCode"] = a * 10000 + b * 100 + c
    with open(p, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2, ensure_ascii=False)
    print(f"[App] version {v} (versionCode {cfg['expo']['android']['versionCode']})")
    # Si ya existe la carpeta android (sin volver a generarla), se actualiza a mano
    g = os.path.join(AQUI, "android", "app", "build.gradle")
    if os.path.exists(g):
        with open(g, encoding="utf-8") as f:
            t = f.read()
        t = re.sub(r"versionCode \d+", f"versionCode {cfg['expo']['android']['versionCode']}", t)
        t = re.sub(r'versionName "[^"]*"', f'versionName "{v}"', t)
        with open(g, "w", encoding="utf-8") as f:
            f.write(t)
        m = os.path.join(AQUI, "android", "app", "src", "main", "AndroidManifest.xml")
        with open(m, encoding="utf-8") as f:
            t = f.read()
        for perm in cfg["expo"]["android"].get("permissions", []):
            if perm not in t:
                t = t.replace("<application", f'<uses-permission android:name="{perm}"/>\n  <application', 1)
        with open(m, "w", encoding="utf-8") as f:
            f.write(t)
        # Solo procesadores ARM de 64 bits (todos los celulares actuales): el APK pesa un tercio
        gp = os.path.join(AQUI, "android", "gradle.properties")
        with open(gp, encoding="utf-8") as f:
            t = f.read()
        t = re.sub(r"reactNativeArchitectures=.*", "reactNativeArchitectures=arm64-v8a", t)
        with open(gp, "w", encoding="utf-8") as f:
            f.write(t)
        print("[App] android/ actualizado (versionCode, versionName, permisos y solo arm64)")


def token():
    # En GitHub Actions viene en GH_TOKEN; en la compu sale de Git Credential Manager
    if os.environ.get("GH_TOKEN"):
        return os.environ["GH_TOKEN"]
    p = subprocess.Popen(["git", "credential", "fill"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True)
    out, _ = p.communicate("protocol=https\nhost=github.com\n\n")
    for l in out.splitlines():
        if l.startswith("password="):
            return l.split("=", 1)[1].strip()


def gh(url, tok, method="GET", data=None, ctype="application/json"):
    h = {"Authorization": f"Bearer {tok}", "Accept": "application/vnd.github+json", "User-Agent": "MatrizLED"}
    if data is not None:
        h["Content-Type"] = ctype
    with urllib.request.urlopen(urllib.request.Request(url, data=data, headers=h, method=method), timeout=300) as r:
        b = r.read()
        return json.loads(b) if b else {}


def publicar():
    v = version()
    apk = os.path.join(AQUI, "..", "MatrizLED.apk")
    if not os.path.exists(apk):
        sys.exit("[App] No encontré MatrizLED.apk")
    tok = token()
    if not tok:
        sys.exit("[App] No hay token de GitHub en Git Credential Manager")
    tag = f"app-v{v}"
    base = f"{API}/repos/{REPO_OWNER}/{REPO_NAME}/releases"
    try:
        rel = gh(f"{base}/tags/{tag}", tok)
    except urllib.error.HTTPError as e:
        if e.code != 404:
            raise
        rel = None
    if rel is not None and os.environ.get("SOLO_SI_NUEVA") == "1" and any(a["name"] == "MatrizLED.apk" for a in rel.get("assets", [])):
        print(f"[App] {tag} ya estaba publicada: no la piso (subí VERSION_APP en src/version.js para publicar)")
        return
    notas = f"App Matriz LED {v}"
    if os.path.exists(os.path.join(AQUI, "NOTAS.md")):
        with open(os.path.join(AQUI, "NOTAS.md"), encoding="utf-8") as f:
            notas = f.read().strip()
    if rel is None:
        rel = gh(base, tok, "POST", json.dumps({"tag_name": tag, "name": f"App {tag}",
                                                "body": notas, "make_latest": "false"}).encode())
    else:
        gh(f"{base}/{rel['id']}", tok, "PATCH", json.dumps({"body": notas}).encode())
    for a in rel.get("assets", []):
        if a["name"] == "MatrizLED.apk":
            gh(f"{base}/assets/{a['id']}", tok, "DELETE")
    up = rel["upload_url"].split("{")[0] + "?name=MatrizLED.apk"
    with open(apk, "rb") as f:
        info = gh(up, tok, "POST", f.read(), "application/vnd.android.package-archive")
    print(f"[App] Publicada v{v}: {info.get('browser_download_url')}")


if __name__ == "__main__":
    {"sync": sync, "publicar": publicar}[sys.argv[1] if len(sys.argv) > 1 else "publicar"]()
