#!/usr/bin/env python3
"""Socket-level integration tests for zugd."""

import os
import signal
import socket
import subprocess
import sys
import tempfile
import time

from pathlib import Path


def fail(message):
    print(f"integration_zugd: {message}", file=sys.stderr)
    raise SystemExit(1)


def wait_socket(path):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if path.exists():
            return
        time.sleep(0.01)
    fail("daemon did not create socket")


def recv_until(sock, marker):
    data = b""
    marker_bytes = marker.encode()
    sock.settimeout(10)
    while marker_bytes not in data:
        chunk = sock.recv(4096)
        if not chunk:
            break
        data += chunk
    return data.decode()


def main():
    if len(sys.argv) != 2:
        fail(f"usage: {sys.argv[0]} <path-to-zugd>")
    binary = sys.argv[1]

    result = subprocess.run([binary, "--help"], capture_output=True, text=True)
    if result.returncode != 0 or "--socket" not in result.stdout:
        fail("help contract failed")
    result = subprocess.run([binary, "--version"], capture_output=True, text=True)
    if result.returncode != 0 or not result.stdout.startswith("zugd "):
        fail("version contract failed")

    socket_path = Path(tempfile.gettempdir()) / f"zugd-integration-{os.getpid()}.sock"
    process = subprocess.Popen([binary, "--socket", str(socket_path), "--max-clients", "1"],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    clients = []
    try:
        wait_socket(socket_path)
        first = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        first.connect(str(socket_path))
        clients.append(first)
        first.sendall(b"uci\nisready\n")
        handshake = recv_until(first, "readyok")
        if "uciok" not in handshake or "readyok" not in handshake:
            fail("handshake failed")

        first.sendall(b"position startpos\ngo depth 1\n")
        output = recv_until(first, "bestmove ")
        if "info depth 1" not in output or "bestmove " not in output:
            fail("search output failed")

        first.sendall(b"position startpos\ngo infinite\n")
        recv_until(first, "info depth 1")
        first.sendall(b"stop\n")
        if "bestmove " not in recv_until(first, "bestmove "):
            fail("stop output failed")

        first.sendall(b"go depth nope\n")
        if "info string error" not in recv_until(first, "\n"):
            fail("malformed input did not report an error")
        second = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        second.settimeout(5)
        try:
            second.connect(str(socket_path))
            rejected = recv_until(second, "\n")
            if "max clients" not in rejected:
                fail("client limit was not enforced")
        finally:
            second.close()

        first.sendall(b"quit\n")
        first.close()
        clients.clear()
        time.sleep(0.1)

        second = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        second.connect(str(socket_path))
        clients.append(second)
        second.sendall(b"position fen 7k/5K2/6Q1/8/8/8/8/8 b - - 0 1\ngo depth 1\n")
        if "bestmove 0000" not in recv_until(second, "bestmove "):
            fail("terminal client search failed")
        second.close()
        clients.clear()

        process.send_signal(signal.SIGTERM)
        process.wait(timeout=20)
        if socket_path.exists():
            fail("socket was not cleaned up")
    finally:
        for client in clients:
            client.close()
        if process.poll() is None:
            process.kill()
            process.wait()
        if socket_path.exists():
            socket_path.unlink()

    print("integration_zugd: all checks passed")


if __name__ == "__main__":
    main()
