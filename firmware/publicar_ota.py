# Publica el firmware en GitHub Releases después de cada compilación (igual que VitaLink).
# La app "Matriz LED" busca la última release de este repo y baja firmware.bin.
#
# - Usa el token de GitHub que ya tenés guardado en Git (Git Credential Manager).
# - Si el repo no existe, lo crea PÚBLICO (hace falta para que la app baje el archivo sin iniciar sesión).
# - La versión sale de VERSION_FIRMWARE en src/main.cpp: subila para que la app ofrezca actualizar.

import os
import re
import json
import subprocess
import urllib.request
import urllib.error

REPO_OWNER = "FranC-py"
REPO_NAME = "matriz-led"
API = "https://api.github.com"


def obtener_version(project_dir):
    ruta = os.path.join(project_dir, "src", "main.cpp")
    if os.path.exists(ruta):
        with open(ruta, "r", encoding="utf-8", errors="ignore") as f:
            m = re.search(r'VERSION_FIRMWARE\s*=\s*"([^"]+)"', f.read())
        if m:
            return m.group(1)
    return "1.0.0"


def obtener_token_github():
    # En GitHub Actions viene en GH_TOKEN; en la compu sale de Git Credential Manager
    if os.environ.get("GH_TOKEN"):
        return os.environ["GH_TOKEN"]
    proc = subprocess.Popen(["git", "credential", "fill"], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    out, _ = proc.communicate(input="protocol=https\nhost=github.com\n\n")
    for line in out.splitlines():
        if line.startswith("password="):
            return line.split("=", 1)[1].strip()
    return None


def github(url, token, method="GET", data=None, content_type="application/json"):
    headers = {
        "Authorization": f"Bearer {token}",
        "Accept": "application/vnd.github+json",
        "User-Agent": "MatrizLED-OTA-Publisher",
    }
    if data is not None:
        headers["Content-Type"] = content_type
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    with urllib.request.urlopen(req, timeout=60) as resp:
        cuerpo = resp.read()
        return json.loads(cuerpo.decode("utf-8")) if cuerpo else {}


def asegurar_repo(token):
    try:
        github(f"{API}/repos/{REPO_OWNER}/{REPO_NAME}", token)
    except urllib.error.HTTPError as e:
        if e.code != 404:
            raise
        print(f" -> El repo {REPO_OWNER}/{REPO_NAME} no existe: lo creo (público)")
        payload = json.dumps({
            "name": REPO_NAME,
            "description": "Firmware de la matriz LED (releases para la app)",
            "private": False,
            "auto_init": True,   # hace falta un commit para poder crear releases
        }).encode("utf-8")
        github(f"{API}/user/repos", token, method="POST", data=payload)


def publicar(bin_path, version, token):
    tag = f"v{version}"
    base = f"{API}/repos/{REPO_OWNER}/{REPO_NAME}/releases"
    release = None
    try:
        release = github(f"{base}/tags/{tag}", token)
    except urllib.error.HTTPError as e:
        if e.code != 404:
            raise
    notas = f"Firmware Matriz LED {tag}"
    ruta_notas = os.path.join(os.path.dirname(bin_path), "..", "..", "..", "NOTAS.md")
    if os.path.exists(ruta_notas):
        with open(ruta_notas, encoding="utf-8") as f:
            notas = f.read().strip()
    # En la nube (SOLO_SI_NUEVA=1) no se pisa una versión ya publicada: hay que subir VERSION_FIRMWARE
    if release is not None and os.environ.get("SOLO_SI_NUEVA") == "1" and any(a.get("name") == "firmware.bin" for a in release.get("assets", [])):
        print(f" -> {tag} ya estaba publicada: no la piso (subí VERSION_FIRMWARE para publicar)")
        return None
    if release is None:
        payload = json.dumps({"tag_name": tag, "name": tag, "body": notas}).encode("utf-8")
        release = github(base, token, method="POST", data=payload)
    else:
        github(f"{base}/{release['id']}", token, method="PATCH", data=json.dumps({"body": notas}).encode("utf-8"))

    # Si ya había un firmware.bin / firmware.z en esta versión, se reemplazan
    for asset in release.get("assets", []):
        if asset.get("name") in ("firmware.bin", "firmware.z"):
            github(f"{base}/assets/{asset['id']}", token, method="DELETE")

    with open(bin_path, "rb") as f:
        datos = f.read()
    upload_url = release["upload_url"].split("{")[0] + "?name=firmware.bin"
    info = github(upload_url, token, method="POST", data=datos, content_type="application/octet-stream")
    # Copia comprimida (deflate puro): la placa 1.10.1+ la descomprime al vuelo -> la actualización tarda ~40% menos
    import zlib
    co = zlib.compressobj(9, zlib.DEFLATED, -15)
    z = co.compress(datos) + co.flush()
    print(f" -> Comprimido: {len(datos)} -> {len(z)} bytes ({100 * len(z) // len(datos)}%)")
    github(release["upload_url"].split("{")[0] + "?name=firmware.z", token, method="POST", data=z, content_type="application/octet-stream")
    return info.get("browser_download_url")


def ejecutar(project_dir, bin_path):
    if not os.path.exists(bin_path):
        print(f"[OTA] No se encontró {bin_path}")
        return
    version = obtener_version(project_dir)
    print("\n=======================================================")
    print(f" [OTA] Publicando firmware v{version} en GitHub Releases...")
    print("=======================================================")
    try:
        token = obtener_token_github()
        if not token:
            print("[OTA] No encontré token de GitHub en Git Credential Manager. No se publicó.")
            return
        asegurar_repo(token)
        url = publicar(bin_path, version, token)
        print(f" -> Listo: {url}")
        print("=======================================================\n")
    except Exception as e:
        print(f"[OTA] Error al publicar: {e}")


try:
    Import("env")

    def despues_de_compilar(source, target, env):
        ejecutar(env.subst("$PROJECT_DIR"), str(target[0]))

    env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", despues_de_compilar)
except Exception:
    if __name__ == "__main__":
        base_dir = os.path.dirname(os.path.abspath(__file__))
        ejecutar(base_dir, os.path.join(base_dir, ".pio", "build", "seeed_xiao_esp32c6", "firmware.bin"))
