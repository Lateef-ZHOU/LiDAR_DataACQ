"""Create a new owner-only PBKDF2 verifier file; never overwrite a credential."""
import argparse
import getpass
from hashlib import pbkdf2_hmac
import os
import re
import secrets


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("username")
    parser.add_argument("new_path")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_.-]{1,64}", args.username):
        parser.error("username must be 1–64 ASCII letters, digits, or ._-")
    first = getpass.getpass("Operator password: ")
    second = getpass.getpass("Repeat password: ")
    encoded = first.encode()
    if first != second or not 16 <= len(encoded) <= 256 or any(ord(c) < 32 for c in first):
        parser.error("passwords must match and contain 16–256 UTF-8 bytes without control characters")
    salt = secrets.token_bytes(32)
    digest = pbkdf2_hmac("sha256", encoded, salt, 600000)
    fd = os.open(args.new_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "w", encoding="ascii", newline="\n") as file:
        file.write(f"lidar-basic-v1\nusername={args.username}\niterations=600000\n"
                   f"salt={salt.hex()}\nverifier={digest.hex()}\n")


if __name__ == "__main__":
    main()
