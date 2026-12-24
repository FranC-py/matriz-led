# Publica la página de invitados (carpeta web/) en GitHub Pages:
#   https://franc-py.github.io/matriz-led/   (el QR apunta ahí, siempre la misma dirección)
import base64, json, os, subprocess, sys, time, urllib.request, urllib.error

OWNER, REPO = "FranC-py", "matriz-led"
API = f"https://api.github.com/repos/{OWNER}/{REPO}"
AQUI = os.path.dirname(os.path.abspath(__file__))
ARCHIVOS = ["index.html", "sw.js", "manifest.json", ".nojekyll"]   # .nojekyll: que GitHub publique tal cual


def token():
    if os.environ.get("GH_TOKEN"):
        return os.environ["GH_TOKEN"]
    p = subprocess.Popen(["git", "credential", "fill"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, text=True)
    out, _ = p.communicate("protocol=https\nhost=github.com\n\n")
    for l in out.splitlines():
        if l.startswith("password="):
            return l.split("=", 1)[1].strip()


def gh(url, tok, method="GET", body=None):
    h = {"Authorization": f"Bearer {tok}", "Accept": "application/vnd.github+json", "User-Agent": "MatrizLED"}
    data = json.dumps(body).encode() if body is not None else None
    if data: h["Content-Type"] = "application/json"
    try:
        with urllib.request.urlopen(urllib.request.Request(url, data=data, headers=h, method=method), timeout=60) as r:
            b = r.read()
            return r.status, (json.loads(b) if b else {})
    except urllib.error.HTTPError as e:
        b = e.read()
        try: return e.code, json.loads(b)
        except Exception: return e.code, {"message": b.decode(errors="ignore")}


def main():
    tok = token()
    if not tok: sys.exit("[Web] No hay token de GitHub en Git Credential Manager")
    st, repo = gh(API, tok)
    if st != 200: sys.exit(f"[Web] No pude leer el repo: {st} {repo.get('message')}")
    rama = repo.get("default_branch") or "main"
    print(f"[Web] Repo {OWNER}/{REPO}, rama {rama}")
    for nombre in ARCHIVOS:
        with open(os.path.join(AQUI, nombre), "rb") as f:
            contenido = f.read()
        ruta = f"{API}/contents/docs/{nombre}"
        st, actual = gh(f"{ruta}?ref={rama}", tok)
        cuerpo = {"message": f"Página de invitados: {nombre}", "content": base64.b64encode(contenido).decode(), "branch": rama}
        if st == 200:
            if base64.b64decode(actual.get("content", "") or "") == contenido:
                print(f"[Web] {nombre}: sin cambios"); continue
            cuerpo["sha"] = actual["sha"]
        st, r = gh(ruta, tok, "PUT", cuerpo)
        if st not in (200, 201): sys.exit(f"[Web] Error subiendo {nombre}: {st} {r.get('message')}")
        print(f"[Web] {nombre}: subido")
    # Activar GitHub Pages desde /docs
    st, p = gh(f"{API}/pages", tok)
    fuente = {"source": {"branch": rama, "path": "/docs"}}
    if st == 404:
        st, p = gh(f"{API}/pages", tok, "POST", fuente)
        if st not in (200, 201): sys.exit(f"[Web] No pude activar GitHub Pages: {st} {p.get('message')}")
        print("[Web] GitHub Pages activado")
    elif st == 200 and (p.get("source") or {}).get("path") != "/docs":
        gh(f"{API}/pages", tok, "PUT", fuente)
    st, p = gh(f"{API}/pages", tok)
    url = p.get("html_url") or f"https://{OWNER.lower()}.github.io/{REPO}/"
    print("[Web] Esperando que GitHub publique (1-2 minutos)...")
    for _ in range(36):
        st, b = gh(f"{API}/pages/builds/latest", tok)
        estado = b.get("status") if st == 200 else "?"
        if estado == "built": break
        if estado == "errored": sys.exit(f"[Web] GitHub no pudo publicar: {b.get('error')}")
        time.sleep(5)
    print(f"[Web] Listo: {url}")


main()
