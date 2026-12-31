#!/usr/bin/env python3
"""Build and v1 (JAR)-sign the Obsidian Android APK.

Assembles the APK from the aapt2-produced base (AndroidManifest.xml,
resources.arsc) plus the arm64-v8a native library, then applies JAR (v1)
signing with a self-signed certificate produced by openssl.
"""
import os, sys, zipfile, hashlib, base64, subprocess, io, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.path.join(ROOT, ".cache", "android")
AB = os.path.join(ROOT, "android-build")
BASE_APK = os.path.join(CACHE, "obsidian-unsigned.apk")
SO = os.path.join(CACHE, "libobsidian.so")
KEY = os.path.join(AB, "obsidian.key.pem")
CERT = os.path.join(AB, "obsidian.cert.pem")
OUT_APK = os.path.join(ROOT, "obsidian-release.apk")

CRLF = b"\r\n"


def sha256_b64(data: bytes) -> str:
    return base64.b64encode(hashlib.sha256(data).digest()).decode("ascii")


def build_unsigned():
    """Create the unsigned APK (all entries stored uncompressed)."""
    if not os.path.exists(BASE_APK):
        print("Missing base APK from aapt2:", BASE_APK)
        sys.exit(1)
    if not os.path.exists(SO):
        print("Missing native library:", SO)
        sys.exit(1)
    tmp = os.path.join(CACHE, "obsidian-unsigned-full.apk")
    with zipfile.ZipFile(BASE_APK) as base:
        manifest = base.read("AndroidManifest.xml")
        arsc = base.read("resources.arsc")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_STORED) as z:
        z.writestr("AndroidManifest.xml", manifest)
        z.writestr("resources.arsc", arsc)
        z.write(SO, "lib/arm64-v8a/libobsidian.so")
    print("Unsigned APK built:", tmp, os.path.getsize(tmp), "bytes")
    return tmp


def manifest_bytes_for_entry(name, content):
    """Return the MANIFEST.MF entry section bytes for a file."""
    section = b"Name: " + name.encode("ascii") + CRLF
    section += b"SHA-256-Digest: " + sha256_b64(content).encode("ascii") + CRLF
    return section


def sign_v1(unsigned_path):
    entries = []  # (name, content_bytes)
    with zipfile.ZipFile(unsigned_path) as z:
        for info in z.infolist():
            if info.filename.startswith("META-INF/"):
                continue
            entries.append((info.filename, z.read(info.filename)))

    # ---- Build MANIFEST.MF ----
    # Main section: Manifest-Version, Created-By, and the digest of the main
    # attributes. (The whole-manifest digest lives in the SF file, not here.)
    main_attrs = b"Manifest-Version: 1.0" + CRLF + b"Created-By: 1.0 (Obsidian)" + CRLF
    main_section = main_attrs + \
        b"SHA-256-Digest-Manifest-Main-Attributes: " + sha256_b64(main_attrs).encode("ascii") + CRLF

    entry_sections = []
    manifest = io.BytesIO()
    manifest.write(main_section)
    for name, content in entries:
        sec = manifest_bytes_for_entry(name, content)
        entry_sections.append((name, sec))
        manifest.write(sec)
        manifest.write(CRLF)  # section terminator
    manifest_bytes = manifest.getvalue()

    # ---- Build CERT.SF ----
    sf = io.BytesIO()
    sf.write(b"Signature-Version: 1.0" + CRLF)
    sf.write(b"Created-By: 1.0 (Obsidian)" + CRLF)
    sf.write(b"SHA-256-Digest-Manifest: " + sha256_b64(manifest_bytes).encode("ascii") + CRLF)
    sf.write(CRLF)
    for name, sec in entry_sections:
        sf.write(b"Name: " + name.encode("ascii") + CRLF)
        sf.write(b"SHA-256-Digest: " + sha256_b64(sec).encode("ascii") + CRLF)
        sf.write(CRLF)
    sf_bytes = sf.getvalue()

    # ---- Sign CERT.SF -> CERT.RSA (PKCS#7) via openssl ----
    rsa_path = os.path.join(CACHE, "CERT.RSA")
    cmd = ["openssl", "smime", "-sign", "-in", os.path.join(CACHE, "CERT.SF"),
           "-outform", "DER", "-binary", "-nodetach",
           "-signer", CERT, "-inkey", KEY, "-out", rsa_path]
    # write SF first
    with open(os.path.join(CACHE, "CERT.SF"), "wb") as f:
        f.write(sf_bytes)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print("openssl sign failed:", r.stderr)
        sys.exit(1)

    # ---- Build final signed APK ----
    with zipfile.ZipFile(unsigned_path) as zin, \
         zipfile.ZipFile(OUT_APK, "w", zipfile.ZIP_STORED) as zout:
        for info in zin.infolist():
            data = zin.read(info.filename)
            zout.writestr(info, data)
        zout.writestr("META-INF/MANIFEST.MF", manifest_bytes)
        zout.writestr("META-INF/CERT.SF", sf_bytes)
        with open(rsa_path, "rb") as f:
            zout.writestr("META-INF/CERT.RSA", f.read())
    print("Signed APK:", OUT_APK, os.path.getsize(OUT_APK), "bytes")


if __name__ == "__main__":
    u = build_unsigned()
    sign_v1(u)
