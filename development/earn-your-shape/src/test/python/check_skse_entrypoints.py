"""Check the Windows DLL's two SKSE discovery paths without initializing Skyrim."""

import ctypes as c
import sys


class VersionData(c.Structure):
    # Binary SKSEPluginVersionData v1, shared with CommonLib's PluginDeclaration.
    _fields_ = [
        ("format", c.c_uint32), ("version", c.c_uint32), ("name", c.c_char * 256),
        ("author", c.c_char * 256), ("email", c.c_char * 252),
        ("extended", c.c_uint32), ("independence", c.c_uint32),
        ("runtimes", c.c_uint32 * 16), ("minimum_skse", c.c_uint32),
    ]


class Host(c.Structure):
    _fields_ = [
        ("skse", c.c_uint32), ("runtime", c.c_uint32),
        ("editor_version", c.c_uint32), ("is_editor", c.c_uint32),
        ("callbacks", c.c_void_p * 4),
    ]


class PluginInfo(c.Structure):
    _fields_ = [("format", c.c_uint32), ("name", c.c_char_p), ("version", c.c_uint32)]


def pack(major, minor, patch, subtype=0):
    return major << 24 | minor << 16 | patch << 4 | subtype


def main(path):
    dll = c.WinDLL(path)
    meta = VersionData.in_dll(dll, "SKSEPlugin_Version")
    if meta.format != 1 or meta.name != b"LivingPhysique" or not meta.version:
        raise RuntimeError("Missing SKSE identity or version")
    # Address Library, both structure layouts and Address Library v5 support.
    if meta.independence != 1 or meta.extended & 3 != 3 or any(meta.runtimes) or meta.minimum_skse:
        raise RuntimeError(f"Unexpected compatibility data: flags={meta.independence}, "
                           f"extended={meta.extended}, versions={list(meta.runtimes)}, "
                           f"minimum={meta.minimum_skse}")

    query = dll.SKSEPlugin_Query
    query.argtypes = (c.POINTER(Host), c.POINTER(PluginInfo))
    query.restype = c.c_bool
    load = dll.SKSEPlugin_Load
    load.argtypes = (c.POINTER(Host),)
    load.restype = c.c_bool
    # Exercise discovery only. No game interfaces are present in these synthetic hosts.
    for runtime, skse in [
        # SKSEVR encodes subtype 1 in Query, unlike the executable's file version.
        ((1, 4, 15, 1), (2, 0, 12)), ((1, 4, 15), (2, 0, 12)),
        ((1, 5, 97), (2, 0, 20)),
        ((1, 6, 353), (2, 1, 5)), ((1, 6, 1130), (2, 2, 5)),
        ((1, 6, 1170), (2, 2, 6)), ((1, 7, 104), (2, 3, 1)),
        # SKSE64 also uses subtype 1 for GOG, and 2 for Epic. These are
        # discovery inputs, not claims about which SKSE builds ship there.
        ((1, 6, 659, 1), (2, 2, 6)), ((1, 6, 1170, 1), (2, 2, 6)),
        ((1, 6, 1179, 1), (2, 2, 6)), ((1, 6, 678, 2), (2, 2, 6)),
        # An unfamiliar executable and an older host must not hit a private gate.
        ((1, 8, 1), (2, 3, 1)), ((1, 7, 104), (2, 0, 20)),
    ]:
        host = Host(pack(*skse), pack(*runtime))
        info = PluginInfo()
        if not query(host, info) or (info.format, info.name, info.version) != (1, meta.name, meta.version):
            raise RuntimeError(f"SKSEPlugin_Query failed for {runtime} / {skse}")
    editor = Host(pack(2, 3, 1), pack(1, 7, 104), 1, 1)
    if query(None, info) or query(host, None) or query(editor, info) or load(None) or load(editor):
        raise RuntimeError("Creation Kit or missing SKSE arguments were accepted")


if __name__ == "__main__":
    main(sys.argv[1])
