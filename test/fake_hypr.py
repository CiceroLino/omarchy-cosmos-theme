#!/usr/bin/env python3
"""Fake Hyprland: answers IPC with the state in STATE/{monitors,clients,anim}.json
and forwards each line written to STATE/events (fifo) as an event."""
import os, socket, sys, threading
d, state = sys.argv[1], sys.argv[2]
os.makedirs(d, exist_ok=True)
subs = []


def serve(name, fn):
    p = f"{d}/{name}"
    if os.path.exists(p):
        os.unlink(p)
    s = socket.socket(socket.AF_UNIX)
    s.bind(p)
    s.listen(8)

    def loop():
        while True:
            fn(s.accept()[0])
    threading.Thread(target=loop, daemon=True).start()


def answer(c):
    q = c.recv(256).decode()
    f = "monitors" if "monitors" in q else "clients" if "clients" in q else "anim"
    c.sendall(open(f"{state}/{f}.json", "rb").read())
    c.close()


serve(".socket.sock", answer)
serve(".socket2.sock", subs.append)
while True:
    with open(f"{state}/events") as f:
        for line in f:
            for c in subs[:]:
                try:
                    c.sendall(line.encode())
                except OSError:
                    subs.remove(c)
