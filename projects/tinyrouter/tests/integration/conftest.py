"""Shared fixtures for tinyrouter network tests.

Each test gets a fresh lab topology (lab/topo.sh up ... down). Tests need root
(network namespaces), which is the default user in WSL.
"""
import os
import subprocess
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
TOPO = ROOT / "lab" / "topo.sh"


def pytest_collection_modifyitems(config, items):
    if os.geteuid() != 0:
        skip = pytest.mark.skip(reason="network namespace tests need root")
        for item in items:
            item.add_marker(skip)


def ns_cmd(ns, *cmd):
    return ["ip", "netns", "exec", ns, *map(str, cmd)]


def run_ns(ns, *cmd, timeout=15, check=False):
    """Run a command inside a namespace and return CompletedProcess (text mode)."""
    return subprocess.run(ns_cmd(ns, *cmd), capture_output=True, text=True, timeout=timeout, check=check)


def spawn_ns(ns, *cmd):
    """Start a long-running command inside a namespace."""
    return subprocess.Popen(ns_cmd(ns, *cmd), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


@pytest.fixture(scope="session")
def tr_bin():
    path = Path(os.environ.get("TR_BIN", ROOT / "build" / "debug" / "tinyrouter"))
    if not path.exists():
        subprocess.run(["make", "-C", str(ROOT)], check=True)
    return str(path)


@pytest.fixture
def topo():
    subprocess.run(["bash", str(TOPO), "up"], check=True, capture_output=True)
    time.sleep(0.2)  # let links settle
    yield
    subprocess.run(["bash", str(TOPO), "down"], check=False, capture_output=True)
