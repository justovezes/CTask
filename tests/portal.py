"""Run the embedded selection logic against a simulated portal."""
import os
import sys
from pathlib import Path
from gi.repository import Gio, GLib

source = Path("helper.py").read_text()
compile(source, "helper.py", "exec")
selection = source[source.index("options={'types'"):source.index("res,fds=")]
V = GLib.Variant
name = path = iface = session = "mock"
cache_file = Path(os.environ["XDG_STATE_HOME"]) / "ctask/monitor.token"


class Portal:
    def call_sync(self, *args):
        return V("(v)", (V("u", version),))


bus = Portal()


def request(method, *args, **opts):
    if method == "SelectSources":
        assert opts == expected, opts
        return
    assert method == "Start"
    return dict(streams=[(42, {})], restore_token=replacement)


def select(old, new, kind=1, revision=4):
    global expected, replacement, version
    version = revision
    replacement = new
    sys.argv = ["helper", str(kind)]
    expected = {"types": V("u", kind)}
    if kind == 1 and version >= 4:
        expected["persist_mode"] = V("u", 2)
    if old:
        expected["restore_token"] = V("s", old)
    exec(selection, globals().copy())


select(None, "first")
assert cache_file.stat().st_mode & 0o077 == 0
select("first", "second")
select(None, None, kind=2)
select(None, None, revision=3)
select("second", None)
assert not cache_file.exists()
print("Portal token rotation OK")
