"""Linux-only demand-started watch experiment on a disposable build tree."""
import ctypes
import os
from pathlib import Path
import struct
import tempfile
import time

libc = ctypes.CDLL(None, use_errno=True)
event = struct.Struct("iIII")


def scan(root):
    return {path for path in root.rglob("*") if path.is_file()}


def read_changes(fd, watched, files):
    changed = 0
    while True:
        try:
            events = os.read(fd, 65536)
        except BlockingIOError:
            return changed
        offset = 0
        while offset < len(events):
            wd, mask, _, length = event.unpack_from(events, offset)
            offset += event.size
            name = os.fsdecode(events[offset:offset + length].rstrip(b"\0"))
            offset += length
            if mask & 0x4000 or wd not in watched:
                return None
            path = watched[wd] / name
            if mask & (0x200 | 0x40):
                files.discard(path)
            else:
                files.add(path)
            changed += 1


def run(root, limit):
    started = time.monotonic()
    fd = libc.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
    if fd < 0:
        raise OSError(ctypes.get_errno(), "inotify_init1")
    try:
        watched = {}
        for folder in sorted(root.iterdir())[:limit]:
            wd = libc.inotify_add_watch(fd, os.fsencode(folder), 0x100 | 0x200 | 0x40 | 0x80)
            if wd < 0:
                break
            watched[wd] = folder
        files = scan(root)
        startup = time.monotonic() - started
        before = Path("/proc/self/io").read_text()
        cpu = time.process_time()
        time.sleep(1)
        idle_cpu = time.process_time() - cpu
        after = Path("/proc/self/io").read_text()
        def disk(data):
            return [line for line in data.splitlines() if line.startswith(("read_bytes:", "write_bytes:"))]

        assert disk(before) == disk(after)
        started = time.monotonic()
        for folder in root.iterdir():
            (folder / "new.o").touch()
            (folder / "old.o").unlink()
        changed = read_changes(fd, watched, files)
        elapsed = time.monotonic() - started
        expected = scan(root)
        missed = len(expected ^ files)
        started = time.monotonic()
        if missed or changed is None:
            files = scan(root)
        recovery = time.monotonic() - started
        assert files == expected
        print(f"watches={len(watched)} startup_ms={startup * 1000:.2f} idle_cpu_us={idle_cpu * 1e6:.0f} "
              f"build_ms={elapsed * 1000:.2f} events={changed} missed={missed} recovery_ms={recovery * 1000:.2f}")
    finally:
        os.close(fd)


if __name__ == "__main__":
    for limit in (100, 20):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for i in range(100):
                folder = root / str(i)
                folder.mkdir()
                (folder / "old.o").touch()
                for n in range(100):
                    (folder / f"{n}.cpp").touch()
            started = time.monotonic()
            scan(root)
            print(f"scan_ms={(time.monotonic() - started) * 1000:.2f}")
            run(root, limit)
