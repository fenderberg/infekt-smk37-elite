"""Build the Elite loader, validate the package and simulate its admission by SY1."""
import subprocess
import sys
from pathlib import Path

work_dir, output_dir, version = sys.argv[1:]
work, output = Path(work_dir), Path(output_dir)
base = work / "loader-base"
policy = base / "bsp/chip/fm1_flash_policy.h"
source = policy.read_text()
old = "FL_READ_OK(off, n) && !SMK_FL_PROTECTED"
if source.count(old) != 1:
    raise ValueError("unexpected low-level loader write policy")
policy.write_text(source.replace(old, "FL_IN(off, n, SMK_APP_LO, SMK_BTIF) && !SMK_FL_PROTECTED"))
sys.path.insert(0, str(base / "tools"))
import build as builder
import fm1_install as installer
import fm1pkg_make as package

builder.ROOT = work
builder.LDR = work / "loader"
builder.BOARD = "smk37"
builder.BOARD_FLAGS[:] = ["-DFM1_BOARD_SMK37=1", '-DFM1_SMK_MODEL="SMK-37 Elite"']
loader = builder.build_loader()
package.set_board("smk37")
app = (output / "cleaner-usb-smk37-elite.bin").read_bytes()
major, minor, patch = (int(field) for field in version.split("."))
identity = f"SMK-37 Elite_49{major:02d}{minor:02d}{patch:02d}"
if identity.encode() + b"\0" not in app:
    raise ValueError("application identity mismatch")
flash = package.flash_image(app, package.KEY)
raw = package.ufw(flash, loader, identity)
product, image, blocks = installer.split_package(raw)
if (product != identity or blocks != 36 or not installer.ufw_checked(image)
        or installer.loader_board(image) != "smk37"
        or set(installer.ufw_parts(image)) != {0, 100} or len(flash) != 0x9D000):
    raise ValueError("invalid Elite package")
logical = work / "check.ufw"
logical.write_bytes(image)
checker = work / "check-ota"
subprocess.run(["cc", "-std=c11", "-O1", "-Ichip", "tests/smk_ota_test.c", "-o", checker],
               cwd=base / "bsp", check=True)
subprocess.run([checker, logical, "-8"], check=True)
(output / f"InfeKt-SMK37-Elite-{version}-usb.fwsc").write_bytes(raw)
