"""Create one private LAN relay configuration and a public verification certificate."""

import argparse
import ipaddress
from pathlib import Path
import os
import re
import secrets
import subprocess
from tempfile import TemporaryDirectory


def subject_alt_name(host):
    try:
        return f"IP:{ipaddress.ip_address(host)}"
    except ValueError:
        labels = host.split(".")
        pattern = re.compile(r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?")
        if len(host) > 253 or not all(pattern.fullmatch(label) for label in labels):
            raise ValueError(
                "Expected an IP address or DNS hostname without a port"
            ) from None
        return f"DNS:{host}"


def generate(folder, host):
    alt_name = subject_alt_name(host)
    folder.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=folder.parent, prefix=".quota-cert-") as tmp:
        staging = Path(tmp)
        key_dir = staging / "signing"
        key_dir.mkdir()
        bundle = staging / "config"
        bundle.mkdir(mode=0o700)
        common = ["openssl", "req", "-new", "-newkey", "rsa:2048", "-nodes"]
        subprocess.run(
            common
            + [
                "-x509",
                "-days",
                "3650",
                "-subj",
                "/CN=Codex Quotas LAN CA",
                "-keyout",
                str(key_dir / "ca.key"),
                "-out",
                str(bundle / "ca.crt"),
                "-addext",
                "basicConstraints=critical,CA:TRUE",
                "-addext",
                "keyUsage=critical,keyCertSign,cRLSign",
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        subprocess.run(
            common
            + [
                "-subj",
                "/CN=Codex Quotas Relay",
                "-keyout",
                str(bundle / "server.key"),
                "-out",
                str(key_dir / "server.csr"),
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        extensions = key_dir / "server.ext"
        extensions.write_text(
            f"subjectAltName={alt_name}\nbasicConstraints=critical,CA:FALSE\n"
            "keyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n"
        )
        subprocess.run(
            [
                "openssl",
                "x509",
                "-req",
                "-in",
                str(key_dir / "server.csr"),
                "-CA",
                str(bundle / "ca.crt"),
                "-CAkey",
                str(key_dir / "ca.key"),
                "-CAcreateserial",
                "-CAserial",
                str(key_dir / "ca.srl"),
                "-days",
                "825",
                "-extfile",
                str(extensions),
                "-out",
                str(bundle / "server.crt"),
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
        )
        (bundle / "token").write_text(secrets.token_hex(32) + "\n")
        for path in bundle.iterdir():
            path.chmod(0o600)
        bundle.rename(folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--host", required=True, help="Host used in the board HTTPS URL"
    )
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        os.umask(0o077)
        if args.output.exists():
            raise FileExistsError(
                "Configuration already exists. Keep it or choose another folder."
            )
        generate(args.output, args.host)
        print(f"Relay configuration generated in {args.output}")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
