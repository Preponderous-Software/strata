"""Finding, fetching and loading libstrata.

The binding never bundles the native library. It loads one of:

1. a path passed to load(path=...);
2. the file named by the STRATA_LIBRARY environment variable;
3. libstrata.so / strata.dll in the directory named by STRATA_NATIVE_DIR
   (the variable the C# tests use), such as a local build directory;
4. a released library fetched by fetch_release(version, sha256), which
   downloads the bare library asset of a Strata GitHub release into a per-user
   cache and checks it against a SHA-256 the caller pins (copied from that
   release's SHA256SUMS). A file whose hash does not match is deleted and never
   loaded.

Desktop Linux (x86-64) and Windows (x64) only: those are the platforms with
released libraries. The browser build is a static WebAssembly archive for
C and C++ hosts; Python in the browser (Pyodide) is out of scope.
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import platform as _platform
import sys
import tempfile
import urllib.request
from pathlib import Path
from typing import Optional

RELEASES_URL = "https://github.com/Preponderous-Software/strata/releases/download"

#: SHA-256 of the bare library assets of published releases, from each
#: release's SHA256SUMS. fetch_release uses these when no hash is passed.
KNOWN_RELEASES = {
    ("0.4.0", "linux-x64"): "6044127f21c33abbd03d4e39182b5a6082c73e92479236bbd0aea6e68594b181",
    ("0.4.0", "win-x64"): "1d34a949f74e47055d019e0fc7b646a14d81ce2645f6e0642a7d1b78110fdfe7",
    ("0.5.0", "linux-x64"): "44f8263426b546c04295b1033032fded97541060c8e804873894d43e80fcffcb",
    ("0.5.0", "win-x64"): "8a0ae3dedfb13cc5a0a66a4301cba6a625137d7f86e44b13bb8dbd587dfb0bcd",
    ("0.6.0", "linux-x64"): "3815068f90afa67b42177359a7ea918a5de321d7f7bad8706fa5275c4906af2a",
    ("0.6.0", "win-x64"): "93236e25bb38f422d2033d9d19ab9d181515078e0d6b63addbb1ec2a9d095c13",
    ("0.7.0", "linux-x64"): "d4ccb236baff278f51a3c649929bab58a503651beb5e341caabc000906919a98",
    ("0.7.0", "win-x64"): "df5399331f99ddc9bf99477e2c1cdea8522597ef261c3933d7df5e4d37f3580e",
    ("0.8.0", "linux-x64"): "292ae637b0fd6d7054844cf471df58e7f093c61bf091f20fdf3e0a1f1e97baa0",
    ("0.8.0", "win-x64"): "78a6b624338789c6102dfe0362082537edbea9b1ca99853dba56a95e2f6248a9",
    ("0.9.0", "linux-x64"): "4556160de3bbb2536efcad8e2d6ad6c548c7826c38a0c1063aa7ed0b9892f7b8",
    ("0.9.0", "win-x64"): "eaf0473b7f413eaab5e6aa3d960cfaae7a03f257cd2dd63c749567cb3aaaa461",
    ("0.9.1", "linux-x64"): "d288d021f244349829f578195b16ca1efb728259826e41259f391350d813b1b0",
    ("0.9.1", "win-x64"): "0302b5970f703867df979c64c665cd98e3c8a42727e444c5eb2b523bf7aed81a",
    ("0.10.0", "linux-x64"): "080166782c489f2a663348a5e31019ce7d665f9712d68ed1406f92b487d3f32b",
    ("0.10.0", "win-x64"): "1b9b895805bb128ee687383c8f6d813d7b5890e83e72ea38a729c508efe8b68e",
    ("0.11.0", "linux-x64"): "89aaa3b5b13b153f8c9a278eb071049cf12675662a998f7d4ce0aa5c46d910e2",
    ("0.11.0", "win-x64"): "51a63eb859737e253b9e67679d2f15bed748c4c04cc7bc4187a058d00c0a35c8",
    ("0.12.0", "linux-x64"): "c422509c8ec0a4ad1f72fbd8ab6487648055771c7a02d5f3614caa329106366d",
    ("0.12.0", "win-x64"): "7b7a39fbc87c06073511ac576b061d628c75a3b7d6ee62d64c33058b38774548",
    ("0.12.1", "linux-x64"): "eb897b30a1ed7dca68567fb532c4c8f445ea123a57e17d96171c7973a53de165",
    ("0.12.1", "win-x64"): "77fda84e9fd696012e0b4a4237319cf5bf2d49fb80da52fd2c45c5e0b643c8dc",
    ("0.13.0", "linux-x64"): "0da6c1386e92a1a8c282c6c4372b0594792bcf50239b23c61876326aa1fd91d8",
    ("0.13.0", "win-x64"): "11641710bfb61fd7f9d74e58a61016248b3f768af6bf7f0f5f93d76fab611e13",
    ("0.13.1", "linux-x64"): "4aeca361bdf56bcfe69a4dca507260ffe2b7d568199743e9f38688396248a09e",
    ("0.13.1", "win-x64"): "870f0b72b9f1cd26257e8ed5ed5d8138d34aa36f291131bc90f32072414d80ae",
    ("0.13.2", "linux-x64"): "803e325c3b723735241ea84409058e0fc096d7e29fb82bd4b7b2dc7cf0445c24",
    ("0.13.2", "win-x64"): "a972582241f05ae5d29a3b372e7628d98169eb0a3636a0ecddd6c9dd69e20bb2",
    ("0.13.3", "linux-x64"): "2a705659979092357993f1f1b8ea2353c92a0282b16c5f848759c3e2e1329311",
    ("0.13.3", "win-x64"): "19429d4578f7564688ecc74995ad6c675e1c3f2a189ba08e3248dd23a3b01433",
    ("0.14.0", "linux-x64"): "53074b01f9d7a6479d8f7941e3404b9843f76230fbd484b64ee5516a017480db",
    ("0.14.0", "win-x64"): "5b0147989f9c671be8ddfda903d08168c01473589dbfe504816bd2257e50d3fa",
    ("0.15.0", "linux-x64"): "b7b732081c30ad04920bfbcd981ce142f7d5996f529c027b1ec414b8679be418",
    ("0.15.0", "win-x64"): "d43b8795ea412b6642cdd9780fdd49209359da4bcadd9da69f561b3c421a6efb",
}


class StrataLoadError(RuntimeError):
    """No library could be found, fetched, verified or loaded."""


def platform_tag() -> str:
    """The release platform name for this machine: linux-x64 or win-x64."""
    machine = _platform.machine().lower()
    if sys.platform.startswith("linux") and machine in ("x86_64", "amd64"):
        return "linux-x64"
    if sys.platform == "win32" and machine in ("amd64", "x86_64"):
        return "win-x64"
    raise StrataLoadError(
        "Strata publishes libraries for Linux x86-64 and Windows x64 only (this is %s on %s); "
        "build libstrata from source and set STRATA_LIBRARY" % (sys.platform, machine or "unknown")
    )


def library_file_name() -> str:
    return "strata.dll" if sys.platform == "win32" else "libstrata.so"


def asset_name(version: str, platform: str) -> str:
    if platform == "win-x64":
        return "strata-%s-win-x64.dll" % version
    return "libstrata-%s-%s.so" % (version, platform)


def default_cache_dir() -> Path:
    base = os.environ.get("XDG_CACHE_HOME") or (
        os.environ.get("LOCALAPPDATA") if sys.platform == "win32" else None
    )
    return Path(base) / "strata" if base else Path.home() / ".cache" / "strata"


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def fetch_release(
    version: str,
    sha256: Optional[str] = None,
    cache_dir: Optional[os.PathLike] = None,
    platform: Optional[str] = None,
) -> Path:
    """Downloads a released library (once) and returns its verified path.

    version is a release such as "0.4.0". sha256 is the asset's hash from that
    release's SHA256SUMS; it may be left out only for releases listed in
    KNOWN_RELEASES. A cached copy is re-hashed on every call. On a mismatch
    the file is deleted and StrataLoadError is raised.
    """
    platform = platform or platform_tag()
    expected = (sha256 or KNOWN_RELEASES.get((version, platform)) or "").lower()
    if len(expected) != 64:
        raise StrataLoadError(
            "pin the SHA-256 of %s from the v%s release's SHA256SUMS" % (asset_name(version, platform), version)
        )
    directory = Path(cache_dir) if cache_dir else default_cache_dir() / version
    directory.mkdir(parents=True, exist_ok=True)
    target = directory / asset_name(version, platform)
    if target.exists():
        if _sha256(target) == expected:
            return target
        target.unlink()
    url = "%s/v%s/%s" % (RELEASES_URL, version, asset_name(version, platform))
    fd, partial = tempfile.mkstemp(dir=str(directory), suffix=".part")
    try:
        with os.fdopen(fd, "wb") as out, urllib.request.urlopen(url, timeout=120) as response:
            while True:
                block = response.read(1 << 20)
                if not block:
                    break
                out.write(block)
        actual = _sha256(Path(partial))
        if actual != expected:
            raise StrataLoadError("%s has SHA-256 %s, but %s was pinned; it was deleted" % (url, actual, expected))
        os.replace(partial, target)
    finally:
        if os.path.exists(partial):
            os.remove(partial)
    return target


def resolve_library_path(path: Optional[os.PathLike] = None) -> Path:
    """The library load() would open, without opening it."""
    if path:
        return Path(path)
    explicit = os.environ.get("STRATA_LIBRARY")
    if explicit:
        return Path(explicit)
    directory = os.environ.get("STRATA_NATIVE_DIR")
    if directory:
        return Path(directory) / library_file_name()
    raise StrataLoadError(
        "no Strata library: pass a path, set STRATA_LIBRARY (a file) or STRATA_NATIVE_DIR (a directory), "
        "or use strata.load_release(version, sha256)"
    )


def open_library(path: Path) -> ctypes.CDLL:
    if not path.is_file():
        raise StrataLoadError("%s does not exist" % path)
    try:
        return ctypes.CDLL(str(path.resolve()))
    except OSError as e:
        raise StrataLoadError("could not load %s: %s" % (path, e)) from e
