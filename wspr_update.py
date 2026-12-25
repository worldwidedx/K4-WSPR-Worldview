"""Verify a signed K4-WSPR installer in memory before reading its app files."""
import ctypes as ct
import io
import os
import re
import zipfile
import zlib
import hashlib

VERSION = 'v0.1.19'
PUBLIC_KEY = bytes.fromhex('f5ec16e670d889fd44a1143b1c370f7d035336b47b272ecd1fa462548cf51976')
MAX_ZIP = 32 * 1024 * 1024
MAX_PROGRAM = 64 * 1024 * 1024

# The ordinary ZIP ends with an EOCD record and a fixed 192-byte comment.
# Sign DOMAIN + every byte through the padded version, including the final
# comment length field. Only the last 128 lowercase hex characters are omitted.
DOMAIN = b"K4-WSPR front USB update v1\0"
PREFIX = b"K4-WSPR Ed25519 v1 "
HEADER = 64
HEX = 128
COMMENT = HEADER + HEX
EOCD = b"PK\x05\x06"
BAD = "Unsigned or damaged update. Use the original K4-WSPR installer ZIP."
INCOMPATIBLE = "Incompatible K4-WSPR update. Use the local installer."
UNAVAILABLE = "This K4 cannot verify updates. Use the local installer."


def _order(version):
    match = re.fullmatch(r"v([0-9]{1,6})\.([0-9]{1,6})\.([0-9]{1,6})(-beta)?", version)
    if not match or any(str(int(n)) != n for n in match.groups()[:3]):
        raise RuntimeError(INCOMPATIBLE)
    return tuple(map(int, match.groups()[:3])) + (match[4] is None,)


def _header(version):
    _order(version)
    return (PREFIX + version.encode("ascii")).ljust(HEADER, b" ")


def prepare(archive, version=VERSION):
    """Convert a comment-free installer to the exact bytes awaiting signature."""
    if (len(archive) + COMMENT > MAX_ZIP or archive[-22:-18] != EOCD
            or archive[-2:] != b"\0\0"):
        raise RuntimeError(BAD)
    return archive[:-2] + COMMENT.to_bytes(2, "little") + _header(version)


def _crypto():
    # Use the OpenSSL already loaded by the system Python. The K4 does not
    # need the openssl command-line tools, pip or an internet connection.
    for module in ("_hashlib", "_ssl"):
        try:
            path = __import__(module).__file__
            if os.name == "nt":  # Local developer builds with CPython 3.
                path = os.path.join(os.path.dirname(path), "libcrypto-3.dll")
            lib = ct.CDLL(path)
            lib.EVP_PKEY_new_raw_public_key
            return lib
        except (ImportError, AttributeError, OSError):
            continue
    raise RuntimeError(UNAVAILABLE)


def _authenticate(message, signature):
    if len(PUBLIC_KEY) != 32 or not any(PUBLIC_KEY):
        raise RuntimeError(UNAVAILABLE)
    lib = _crypto()
    ptr, buf, size, integer = ct.c_void_p, ct.c_char_p, ct.c_size_t, ct.c_int

    def bind(name, result, *args):
        func = getattr(lib, name)
        func.argtypes = args
        func.restype = result
        return func

    try:
        nid = bind("OBJ_sn2nid", integer, buf)(b"ED25519")
        new_key = bind("EVP_PKEY_new_raw_public_key", ptr, integer, ptr, buf, size)
        free_key = bind("EVP_PKEY_free", None, ptr)
        new_ctx = bind("EVP_MD_CTX_new", ptr)
        free_ctx = bind("EVP_MD_CTX_free", None, ptr)
        init = bind("EVP_DigestVerifyInit", integer, ptr, ptr, ptr, ptr, ptr)
        verify = bind("EVP_DigestVerify", integer, ptr, buf, size, buf, size)
    except AttributeError as error:
        raise RuntimeError(UNAVAILABLE) from error
    key = new_key(nid, None, PUBLIC_KEY, len(PUBLIC_KEY)) if nid else None
    if not key:
        raise RuntimeError(UNAVAILABLE)
    ctx = new_ctx()
    try:
        if not ctx or init(ctx, None, None, None, key) != 1:
            raise RuntimeError(UNAVAILABLE)
        if verify(ctx, signature, len(signature), message, len(message)) != 1:
            raise RuntimeError(BAD)
    finally:
        free_ctx(ctx)
        free_key(key)


def verify(data, current=VERSION):
    """Return the authenticated new version and payload, or an operator-facing error."""
    if not isinstance(data, bytes) or not 22 + COMMENT <= len(data) <= MAX_ZIP:
        raise RuntimeError(BAD)
    end = data[-22 - COMMENT:]
    if (end[:4] != EOCD or int.from_bytes(end[20:22], "little") != COMMENT
            or not re.fullmatch(rb"[0-9a-f]{128}", end[-HEX:])):
        raise RuntimeError(BAD)
    _authenticate(DOMAIN + data[:-HEX], bytes.fromhex(end[-HEX:].decode("ascii")))
    try:
        header = end[22:-HEX]
        version = header[len(PREFIX):].rstrip(b" ").decode("ascii")
        if header != _header(version):
            raise RuntimeError(INCOMPATIBLE)
        if version == current:
            raise RuntimeError("K4-WSPR " + version + " is already installed.")
        if _order(version) < _order(current):
            raise RuntimeError("K4-WSPR " + version + " is older than the installed version.")
        prefix="K4-WSPR/payload/"
        import json
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            entries=archive.infolist()
            if len({z.filename for z in entries})!=len(entries) or sum(z.file_size for z in entries)>MAX_PROGRAM:
                raise RuntimeError(BAD)
            files={z.filename[len(prefix):]:archive.read(z) for z in entries if z.filename.startswith(prefix)}
            hashes=json.loads(archive.read("K4-WSPR/manifest.json"))
            if hashes!={k:hashlib.sha256(v).hexdigest() for k,v in files.items()}:
                raise RuntimeError(BAD)
            return version,files
    except (ValueError,KeyError,zipfile.BadZipFile,zlib.error,OSError) as exc:
        raise RuntimeError(BAD) from exc
