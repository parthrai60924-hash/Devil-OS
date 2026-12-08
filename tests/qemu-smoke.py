#!/usr/bin/env python3
"""Boot only an ISO in an isolated QEMU guest; no physical disks."""
import argparse
import json
import pathlib
import socket
import subprocess
import sys
import tempfile
import time

p = argparse.ArgumentParser()
p.add_argument("iso")
p.add_argument("--amd-mp", action="store_true")
p.add_argument("--usb", action="store_true")
p.add_argument("--mouse", action="store_true")
p.add_argument("--usb-multi", action="store_true")
p.add_argument("--usb-hub", action="store_true")
p.add_argument("--usb-super", action="store_true")
p.add_argument("--usb-high", action="store_true")
p.add_argument("--usb-write", action="store_true")
p.add_argument("--ehci", action="store_true")
p.add_argument("--ehci-bulk", action="store_true")
p.add_argument("--storage", choices=["ahci","nvme"])
p.add_argument("--write", action="store_true")
p.add_argument("--dvfs", action="store_true")
p.add_argument("--audio", action="store_true")
p.add_argument("--gpu", action="store_true")
p.add_argument("--gpu3d", action="store_true")
p.add_argument("--soft3d", action="store_true")
p.add_argument("--net", choices=["rtl8139", "virtio"])
a = p.parse_args()
iso = str(pathlib.Path(a.iso).resolve())
with tempfile.TemporaryDirectory() as td:
    log = pathlib.Path(td) / "serial.log"
    sock = str(pathlib.Path(td) / "qmp.sock")
    cmd = ["qemu-system-x86_64", "-machine", "pc,accel=tcg", "-m", "512",
           "-smp", "1", "-boot", "order=d", "-cdrom", iso, "-display", "none",
           "-serial", "file:" + str(log), "-monitor", "none",
           "-qmp", "unix:" + sock + ",server=on,wait=off", "-nic", "none",
           "-no-reboot", "-no-shutdown"]
    if a.amd_mp:
        cmd[cmd.index("-smp")+1]="4"
        cmd += ["-cpu", "EPYC"]
    if a.usb_multi or a.usb_hub or a.usb_super or a.usb_high or a.usb_write:
        cmd += ["-device", "qemu-xhci,id=xhci,p2=8,p3=4" if a.usb_high else "qemu-xhci,id=xhci"]
        if a.usb_hub:
            cmd += ["-device","usb-hub,bus=xhci.0,port=1","-device","usb-kbd,bus=xhci.0,port=1.1","-device","usb-mouse,bus=xhci.0,port=1.2"]
        elif a.usb_super or a.usb_high or a.usb_write:
            fixture=pathlib.Path(td)/"usb3.img"
            with fixture.open("wb") as f:
                f.write(b"DEVIL-XHCI-DISPOSABLE-WRITE-V1" if a.usb_write else b"DEVIL-XHCI-READ-TEST")
                f.seek(512)
                f.write(b"DEVIL-XHCI-SECOND-SECTOR")
                f.truncate(8*1024*1024)
            cmd += ["-drive","if=none,id=usb3fixture,format=raw,file="+str(fixture)+",snapshot=on","-device","usb-storage,bus=xhci.0,drive=usb3fixture"+(",port=5" if a.usb_high else "")]
        else:
            cmd += ["-device","usb-kbd,bus=xhci.0","-device","usb-mouse,bus=xhci.0"]
    elif a.usb or a.mouse:
        cmd += ["-device", "qemu-xhci,id=xhci", "-device", ("usb-mouse" if a.mouse else "usb-kbd")+",bus=xhci.0,id=bootusb"]
    if a.ehci or a.ehci_bulk or a.storage:
        disk=pathlib.Path(td)/"test.img"
        with disk.open("wb") as f:
            f.write(b"DEVIL-OS-DISPOSABLE-WRITE-TEST-V1" if (a.write or a.dvfs) else b"DEVILTEST")
            f.truncate(64*1024*1024)
        cmd += ["-drive", "if=none,id=fixture,format=raw,file="+str(disk)+",snapshot=on"]
        if a.ehci or a.ehci_bulk:
            cmd += ["-device","usb-ehci,id=ehci","-device","usb-storage,bus=ehci.0,drive=fixture"]
        elif a.storage=="ahci":
            cmd += ["-device","ich9-ahci,id=ahci","-device","ide-hd,bus=ahci.0,drive=fixture"]
        else:
            cmd += ["-device","nvme,drive=fixture,serial=DEVILTEST"]
    if a.audio:
        cmd += ["-audiodev","none,id=audio0","-device","intel-hda","-device","hda-duplex,audiodev=audio0"]
    if a.gpu3d:
        cmd[cmd.index("-display")+1]="gtk,gl=on"
        cmd += ["-vga", "none", "-device", "virtio-vga-gl"]
    elif a.gpu:
        cmd += ["-device", "virtio-gpu-pci"]
    if a.net:
        cmd += ["-netdev", "user,id=isolated,restrict=on", "-device", ("rtl8139" if a.net=="rtl8139" else "virtio-net-pci,disable-modern=on")+",netdev=isolated"]
    vm = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    def serial():
        return log.read_text(errors="replace") if log.exists() else ""
    def wait_for(marker, seconds, count=1):
        end = time.monotonic() + seconds
        while time.monotonic() < end and vm.poll() is None:
            if serial().count(marker) >= count:
                return
            if "DEVIL OS: CPU EXCEPTION" in serial():
                break
            time.sleep(.2)
        raise RuntimeError("Missing guest marker: " + marker)
    try:
        wait_for("Desktop displayed.", 65)
        if a.amd_mp:
            wait_for("CPU: AP power service ready: 3/3 AMD: 3", 10)
            wait_for("CPU: AP sample acknowledgments: 3/3", 10)
            wait_for("CPU: AP policy acknowledgments: 3/3", 10)
            wait_for("CPU: AP power mailbox round trip verified.", 10)
            wait_for("CPU: AP scheduled work verified: 3/3", 10)
            wait_for("CPU: SMP bounded work scheduler verified.", 10)
            wait_for("CPU: SMP AP timer preemption verified.", 15)
            wait_for("CPU: SMP cross-core thread migration verified.", 15)
            wait_for("CPU: desktop SMP background scheduler connected.", 10)
            wait_for("CPU: desktop SMP application completion verified.", 15)
            wait_for("CPU: AP periodic acknowledgments: 3/3", 15, count=2)
            print("AMD four-vCPU power mailbox and repeated sampling verified; physical CPPC not verified")
        if a.soft3d:
            wait_for("GPU3D: native CPU triangle and depth demo verified.", 5)
            print("QEMU native software 3D demo passed")
        if a.gpu3d:
            wait_for("GPU3D: VirGL render-target clear and pixel readback verified.", 10)
            wait_for("GPU3D: VirGL shader triangle pixels verified", 10)
            wait_for("GPU3D: VirGL indexed draw pixels verified", 10)
            wait_for("GPU3D: VirGL textured draw pixels verified", 10)
            print("QEMU VirGL rendered pixel readback passed (host may use software GL)")
        if a.gpu:
            wait_for("VIDEO: VirtIO GPU 2D scanout ready.", 5)
            wait_for("VIDEO: VirtIO GPU resource transfer and flush completed.", 5)
            print("QEMU VirtIO GPU 2D smoke passed")
        if a.net:
            wait_for("NETWORK: DHCP smoke passed.", 5)
            print("QEMU "+a.net+" DHCP smoke passed")
        if a.ehci or a.ehci_bulk:
            wait_for("USB: EHCI high-speed device descriptor received.", 5)
            print("QEMU EHCI descriptor smoke passed")
            if a.ehci_bulk:
                wait_for("USB: EHCI bulk storage sector verified.", 10)
                print("QEMU EHCI bulk storage read passed")
        if a.storage:
            wait_for("STORAGE: DVFS persisted file reload passed." if a.dvfs else "STORAGE: fixture write, flush and readback passed." if a.write else "STORAGE: test sector marker verified.", 5)
            print("QEMU "+a.storage+(" DVFS persistence smoke passed" if a.dvfs else " write/flush/readback smoke passed" if a.write else " read smoke passed"))
        if a.audio:
            wait_for("AUDIO: capture DMA smoke passed.", 5)
            print("QEMU HDA input DMA smoke passed (silent virtual source, not a live microphone)")
        if a.usb_write:
            wait_for("USB: xHCI disposable write, flush and readback verified.", 10)
            print("QEMU disposable USB storage write and flush passed")
        if a.usb_super:
            wait_for("USB: xHCI SuperSpeed device configured.", 5)
            wait_for("USB: xHCI SuperSpeed read-only bulk inquiry verified.", 10)
            wait_for("USB: xHCI SuperSpeed fixture sector verified.", 10)
            wait_for("USB: xHCI read-only block backend fixture verified.", 10)
            wait_for("USB: xHCI multi-sector read verified.", 10)
            print("QEMU SuperSpeed enumeration, capacity and read-only sector test passed")
        if a.usb_high:
            wait_for("USB: xHCI HighSpeed read-only bulk inquiry verified.", 10)
            wait_for("USB: xHCI HighSpeed fixture sector verified.", 10)
            wait_for("USB: xHCI read-only block backend fixture verified.", 10)
            print("QEMU USB 2.0 HighSpeed xHCI storage backend passed")
        if a.usb_multi or a.usb_hub:
            wait_for("USB: xHCI boot keyboard configured.", 5)
            wait_for("USB: xHCI boot mouse configured.", 5)
            if a.usb_hub:
                wait_for("USB: xHCI hub enumerated.", 5)
            print("QEMU multiple USB device enumeration passed")
        if a.usb or a.mouse:
            wait_for("USB: xHCI boot "+("mouse" if a.mouse else "keyboard")+" configured.", 2)
            with socket.socket(socket.AF_UNIX) as s:
                s.settimeout(5)
                s.connect(sock)
                f = s.makefile("rwb")
                json.loads(f.readline())
                def qmp(command, arguments=None):
                    req = {"execute": command}
                    if arguments is not None:
                        req["arguments"] = arguments
                    f.write(json.dumps(req).encode() + b"\n")
                    f.flush()
                    while True:
                        res = json.loads(f.readline())
                        if "error" in res:
                            raise RuntimeError(str(res["error"]))
                        if "return" in res:
                            return res["return"]
                qmp("qmp_capabilities")
                if a.mouse:
                    qmp("human-monitor-command", {"command-line": "mouse_move 24 16"})
                    wait_for("USB: xHCI boot mouse movement report received.", 10)
                    print("QEMU USB mouse smoke passed")
                else:
                    qmp("human-monitor-command", {"command-line": "sendkey a 200"})
                    wait_for("USB: xHCI boot keyboard key report received.", 10)
                    qmp("device_del", {"id": "bootusb"})
                    wait_for("USB: xHCI slot released.", 10)
                    qmp("device_add", {"driver": "usb-kbd", "bus": "xhci.0", "id": "replugusb"})
                    wait_for("USB: xHCI boot keyboard configured.", 10, count=2)
                    qmp("human-monitor-command", {"command-line": "sendkey b 200"})
                    wait_for("USB: xHCI boot keyboard key report received.", 10, count=2)
                    print("QEMU USB keyboard unplug/replug and input passed")
        print("QEMU USB keyboard smoke passed" if a.usb else "QEMU desktop boot smoke passed")
    finally:
        vm.terminate()
        try:
            vm.wait(timeout=5)
        except subprocess.TimeoutExpired:
            vm.kill()
            vm.wait()
        # Include only diagnostic output; this VM has no attached data disk.
        print(serial()[-12000:])

# The existing CI keyboard test also runs the isolated topology and SS fixtures.
if a.usb:
    for case in ("--usb-multi", "--usb-hub", "--usb-super", "--usb-high", "--usb-write"):
        subprocess.run([sys.executable, __file__, iso, case], check=True)
