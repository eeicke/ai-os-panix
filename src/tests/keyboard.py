"""Exercise PS/2 IRQ1 and serial terminal input on the normal boot image."""
import os
import select
import socket
import subprocess
import sys
import tempfile
import time

deadline = time.monotonic() + 20


def expect(stream, expected):
    output = b""
    while expected not in output:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([stream], [], [], remaining)[0]:
            sys.exit(f"Timeout waiting for {expected!r}: {output!r}")
        data = os.read(stream.fileno(), 4096)
        if not data:
            sys.exit(f"QEMU exited early: {output!r}")
        output += data
    if b"[WARN]" in output or b"[PANIC]" in output:
        sys.exit(f"Boot failed: {output!r}")


with tempfile.TemporaryDirectory() as directory:
    path = directory + "/monitor"
    command = sys.argv[1:] + ["-display", "none", "-serial", "stdio",
                              "-monitor", f"unix:{path},server=on,wait=off"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as vm:
        try:
            expect(vm.stdout, b"Console ready\r\n")
            with socket.socket(socket.AF_UNIX) as monitor:
                monitor.connect(path)
                for key in ("a", "shift-b", "shift-1", "caps_lock", "c", "shift-d",
                            "backspace", "ret"):
                    monitor.sendall(f"sendkey {key} 30\n".encode())
                    time.sleep(0.09)
                expect(vm.stdout, b"aB!Cd\b \b\r\n")
            vm.stdin.write(b"serial\x7f\r")
            vm.stdin.flush()
            expect(vm.stdout, b"serial\b \b\r\n")
            print("PS/2 and serial keyboard tests passed")
        finally:
            vm.terminate()
