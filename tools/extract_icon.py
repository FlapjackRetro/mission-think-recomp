"""Build the host's multi-size Windows icon from the retail application's resources."""
import ctypes as ct
from ctypes import wintypes as win
from pathlib import Path
import struct
import sys


def kernel_function(name, result, *args):
    func = getattr(kernel, name)
    func.argtypes = args
    func.restype = result
    return func


kernel = ct.WinDLL("kernel32", use_last_error=True)
load_module = kernel_function("LoadLibraryExW", win.HMODULE, win.LPCWSTR, win.HANDLE, win.DWORD)
find_resource = kernel_function("FindResourceW", win.HANDLE, win.HMODULE, ct.c_void_p, ct.c_void_p)
load_resource = kernel_function("LoadResource", win.HANDLE, win.HMODULE, win.HANDLE)
lock_resource = kernel_function("LockResource", ct.c_void_p, win.HANDLE)
resource_size = kernel_function("SizeofResource", win.DWORD, win.HMODULE, win.HANDLE)
free_module = kernel_function("FreeLibrary", win.BOOL, win.HMODULE)


def read_resource(module, name, kind):
    key = ct.c_wchar_p(name) if isinstance(name, str) else name
    resource = find_resource(module, key, kind)
    if not resource:
        raise ct.WinError(ct.get_last_error())
    size = resource_size(module, resource)
    data = lock_resource(load_resource(module, resource))
    if not size or not data:
        raise ValueError(f"Empty icon resource {name!r}")
    return ct.string_at(data, size)


def extract(exe, directory):
    # LOAD_LIBRARY_AS_DATAFILE maps resources without running the game.
    module = load_module(str(exe.resolve()), None, 2)
    if not module:
        raise ct.WinError(ct.get_last_error())
    images = []
    try:
        for name in ("OM_APP_ICON", "OM_APP_ICON_SMALL"):
            group = read_resource(module, name, 14)  # RT_GROUP_ICON
            if struct.unpack_from("<HHH", group) != (0, 1, 1):
                raise ValueError(f"Unexpected retail icon group {name}")
            image_id, = struct.unpack_from("<H", group, 18)
            images.append((group[6:18], read_resource(module, image_id, 3)))  # RT_ICON
    finally:
        free_module(module)

    # ICO entries have the same first 12 bytes as group entries, followed by
    # a file offset in place of the Windows resource ID.
    offset = 6 + 16 * len(images)
    header = bytearray(struct.pack("<HHH", 0, 1, len(images)))
    for entry, data in images:
        header.extend(entry + struct.pack("<I", offset))
        offset += len(data)
    directory.mkdir(parents=True, exist_ok=True)
    icon = directory / "mission.ico"
    icon.write_bytes(header + b"".join(data for _, data in images))
    (directory / "mission_icon.rc").write_text(f'1 ICON "{icon.resolve().as_posix()}"\n',
                                               encoding="utf-16")


if __name__ == "__main__":
    extract(Path(sys.argv[1]), Path(sys.argv[2]))
