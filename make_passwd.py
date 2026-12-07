
import os
import secrets

# name, password, uid, gid, home, program
USERS = [
    ("sid", "sunflower", 1000, 1000, "/home/sid", "/bin/sh"),
    ("bob", "bluebird", 1001, 2000, "/home/bob", "/bin/sh"),
    ("service", "letmein", 2001, 2001, "/", "/sbin/nologin"),
]


# 64-bit FNV-1a
def fnv1a(text):
    h = 0xcbf29ce484222325
    for c in text.encode():
        h ^= c
        h = (h * 0x100000001b3) & 0xffffffffffffffff
    return "%016x" % h


# should match the C version
assert fnv1a("3fa9c1d2" + "sunflower") == "21de570a091e88f1"

lines = []
for name, password, uid, gid, home, program in USERS:
    salt = secrets.token_hex(4)
    lines.append(f"{name}:{salt}:{fnv1a(salt + password)}:{uid}:{gid}:{home}:{program}\n")

path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "login.dir", "etc", "passwd")
with open(path, "w") as f:
    f.writelines(lines)
print("wrote", path)
