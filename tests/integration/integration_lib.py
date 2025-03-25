"""Small shared helpers for Zug process integration tests."""

import os
import select
import subprocess
import sys
import time


def fail(*args):
    if len(args) == 2 and isinstance(args[0], str):
        prefix, message, result = args[0], args[1], None
    elif len(args) == 3:
        prefix, message, result = args
    else:
        prefix, message, result = "integration", args[0], None
    detail = ""
    if result is not None:
        detail = (
            f" (exit={result.returncode},"
            f" stdout={result.stdout!r}, stderr={result.stderr!r})"
        )
    print(f"{prefix}: {message}{detail}", file=sys.stderr)
    sys.exit(1)


def run(*args, input_text=None):
    if len(args) >= 2 and isinstance(args[1], str):
        prefix, binary = args[0], args[1]
        command_args = args[2] if len(args) > 2 else []
    else:
        prefix, binary = "integration", args[0]
        command_args = args[1] if len(args) > 1 else []
    try:
        return subprocess.run(
            [binary, *command_args],
            capture_output=True,
            text=True,
            input=input_text,
            timeout=30,
            check=False,
        )
    except OSError as error:
        fail(prefix, f"cannot run {binary!r}: {error}")


class LiveProcess:
    def __init__(self, binary):
        self.process = subprocess.Popen(
            [binary],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            bufsize=0,
        )
        self.buffer = b""

    def send(self, line):
        self.process.stdin.write((line + "\n").encode())
        self.process.stdin.flush()

    def read_until(self, predicate, timeout=10):
        lines = []
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            ready, _, _ = select.select([self.process.stdout.fileno()], [], [], 0.1)
            if not ready:
                continue
            data = os.read(self.process.stdout.fileno(), 4096)
            if not data:
                break
            self.buffer += data
            while b"\n" in self.buffer:
                raw, self.buffer = self.buffer.split(b"\n", 1)
                line = raw.decode()
                lines.append(line)
                if predicate(line, lines):
                    return lines
        raise TimeoutError(lines)

    def close(self):
        if self.process.poll() is None:
            self.send("quit")
        try:
            self.process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        stdout, stderr = self.process.communicate()
        return self.process.returncode, stdout.decode(), stderr.decode()


def check(*args):
    if isinstance(args[0], str):
        prefix, condition, message = args[0], args[1], args[2]
        result = args[3] if len(args) > 3 else None
    else:
        prefix, condition, message = "integration", args[0], args[1]
        result = args[2] if len(args) > 2 else None
    if not condition:
        fail(prefix, message, result)
