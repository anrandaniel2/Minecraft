#!/usr/bin/env python3
"""Build and sign the Obsidian Android APK with the real apksigner.

Assembles the APK from the aapt2-produced base (AndroidManifest.xml,
resources.arsc, res/*) plus the arm64-v8a native library, then signs it
with Google's apksigner (build-tools 33.0.2) using v1 (JAR) + v2 + v3
signature schemes. v2/v3 are required for the APK to install on Android
9+ (API 28+), which rejects v1-only apps targeting API 28+.

apksigner is a Java tool; the jar is vendored at android-build/tools/
apksigner.jar. Java is located via $JAVA_BIN, jdk4py, or PATH.
"""
import os, sys, zipfile, subprocess, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, ".cache", "android")
AB = os.path.join(ROOT, "android-build")
BASE_APK = os.path.join(CACHE, "obsidian-unsigned.apk")
SO = os.path.join(CACHE, "libobsidian.so")
KEY_PEM = os.path.join(AB, "obsidian.key.pem")
CERT = os.path.join(AB, "obsidian.cert.pem")
PK8 = os.path.join(CACHE, "obsidian.pk8")
APKSIGNER_JAR = os.path.join(AB, "tools", "apksigner.jar")
OUT_APK = os.path.join(ROOT, "obsidian-release.apk")


def find_java():
    """Locate a Java runtime for apksigner."""
    env = os.environ.get("JAVA_BIN")
    if env and os.path.exists(env):
        return env
    try:
        import jdk4py
        j = os.path.join(jdk4py.JAVA_HOME, "bin", "java")
        if os.path.exists(j):
            return j
    except ImportError:
        pass
    found = shutil.which("java")
    if found:
        return found
    print("ERROR: no Java runtime found (set JAVA_BIN or install a JRE)")
    sys.exit(1)


def build_unsigned():
    """Create the unsigned APK: all aapt2 base entries + the native lib."""
    if not os.path.exists(BASE_APK):
        print("Missing base APK from aapt2:", BASE_APK)
        sys.exit(1)
    if not os.path.exists(SO):
        print("Missing native library:", SO)
        sys.exit(1)
    tmp = os.path.join(CACHE, "obsidian-unsigned-full.apk")
    with zipfile.ZipFile(BASE_APK) as base, \
         zipfile.ZipFile(tmp, "w", zipfile.ZIP_STORED) as z:
        # Copy every entry from the aapt2 base (manifest, resources.arsc,
        # res/ icons, etc.), skipping any stale META-INF signatures.
        for info in base.infolist():
            if info.filename.startswith("META-INF/"):
                continue
            z.writestr(info, base.read(info.filename))
        z.write(SO, "lib/arm64-v8a/libobsidian.so")
    print("Unsigned APK built:", tmp, os.path.getsize(tmp), "bytes")
    return tmp


def make_pk8():
    """Convert the PEM private key to PKCS#8 DER (apksigner --key format)."""
    if os.path.exists(PK8):
        return
    r = subprocess.run(
        ["openssl", "pkcs8", "-topk8", "-nocrypt",
         "-in", KEY_PEM, "-outform", "DER", "-out", PK8],
        capture_output=True, text=True)
    if r.returncode != 0:
        print("openssl pkcs8 failed:", r.stderr)
        sys.exit(1)


def sign(unsigned_path):
    java = find_java()
    if not os.path.exists(APKSIGNER_JAR):
        print("Missing apksigner jar:", APKSIGNER_JAR)
        sys.exit(1)
    make_pk8()
    cmd = [java, "-jar", APKSIGNER_JAR, "sign",
           "--key", PK8,
           "--cert", CERT,
           "--v1-signing-enabled", "true",
           "--v2-signing-enabled", "true",
           "--v3-signing-enabled", "true",
           "--out", OUT_APK,
           unsigned_path]
    print(">> signing with apksigner (v1+v2+v3)...")
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print("apksigner sign failed:", r.stderr)
        sys.exit(1)
    if r.stdout:
        print(r.stdout.strip())
    print("Signed APK:", OUT_APK, os.path.getsize(OUT_APK), "bytes")


def verify():
    """Verify the signed APK with apksigner (exits non-zero on failure)."""
    java = find_java()
    cmd = [java, "-jar", APKSIGNER_JAR, "verify", "--verbose", OUT_APK]
    r = subprocess.run(cmd, capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    if r.returncode != 0:
        print("apksigner verify FAILED:", r.stderr)
        sys.exit(1)
    print("apksigner verify: OK")


if __name__ == "__main__":
    u = build_unsigned()
    sign(u)
    verify()
