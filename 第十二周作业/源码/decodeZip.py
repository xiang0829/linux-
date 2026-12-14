#!/usr/bin/env python3
"""Zip brute-force demo: try passwords from a dictionary."""
import argparse
import sys
import zipfile
import zlib
from pathlib import Path

CHUNK = 65536


def try_password(zip_path, password):
    try:
        with zipfile.ZipFile(str(zip_path)) as zf:
            for name in zf.namelist():
                with zf.open(name, pwd=password.encode()) as fp:
                    while fp.read(CHUNK):
                        pass
    except RuntimeError:
        return "bad"
    except (zipfile.BadZipFile, zlib.error, OSError):
        return "false_positive"
    return "ok"


def main():
    p = argparse.ArgumentParser(description="zip brute force")
    p.add_argument("-f", "--file", required=True)
    p.add_argument("-p", "--password-file", required=True)
    args = p.parse_args()
    zip_path = Path(args.file)
    dict_path = Path(args.password_file)
    if not zip_path.is_file() or not dict_path.is_file():
        print("[-] file not found")
        return 2
    with open(str(dict_path)) as f:
        candidates = [line.strip() for line in f if line.strip()]
    for password in candidates:
        status = try_password(zip_path, password)
        if status == "ok":
            print("[+] Zip File decompression success,password: %s" % password)
            return 0
        if status == "false_positive":
            print("[!] check byte hit but CRC failed,password: %s" % password)
        else:
            print("[-] Zip File decompression failed,password: %s" % password)
    print("[-] dictionary exhausted")
    return 1


if __name__ == "__main__":
    sys.exit(main())
