"""Boot a disposable fault image and check its serial panic report."""
import subprocess
import sys

cases = {
    "de": (0, 0, "#DE Divide error"),
    "ud": (6, 0, "#UD Invalid opcode"),
    "gp": (13, 0x18, "#GP General protection fault", "GDT index 0x0000000000000003"),
    "pf": (14, 2, "#PF Page fault", "Page fault address (CR2) 0xffffc00000000000",
           "Supervisor mode", "Write access", "Page not present"),
}
name = sys.argv[1]
vector, error, *details = cases[name]
expected = details + [f"Vector {vector:#018x}", f"Error code {error:#018x}",
                      "RIP 0x", "System halted."]
report = ""
with subprocess.Popen(["timeout", "20", *sys.argv[2:]], stdout=subprocess.PIPE) as vm:
    try:
        for line in vm.stdout:
            report += line.decode(errors="replace")
            if "[PANIC] System halted." in report:
                break
    finally:
        vm.terminate()

for item in expected:
    if "[PANIC] " + item not in report:
        sys.exit(f"{name}: missing {item!r}\n{report}")
print(f"#{name.upper()} passed")
