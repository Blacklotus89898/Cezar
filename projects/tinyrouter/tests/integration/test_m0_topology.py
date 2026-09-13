"""M0: the lab topology is built correctly."""
import subprocess

from conftest import run_ns


def test_namespaces_exist(topo):
    out = subprocess.run(["ip", "netns", "list"], capture_output=True, text=True).stdout
    for ns in ("h1", "r1", "r2", "h2"):
        assert ns in out


def test_hosts_have_addresses_and_gateways(topo):
    assert "10.1.0.2/24" in run_ns("h1", "ip", "-4", "addr", "show", "eth0").stdout
    assert "default via 10.1.0.1" in run_ns("h1", "ip", "route").stdout
    assert "10.2.0.2/24" in run_ns("h2", "ip", "-4", "addr", "show", "eth0").stdout
    assert "default via 10.2.0.1" in run_ns("h2", "ip", "route").stdout


def test_routers_are_unaddressed_and_not_forwarding(topo):
    for r in ("r1", "r2"):
        addrs = run_ns(r, "ip", "-4", "-o", "addr").stdout
        assert "eth0" not in addrs and "eth1" not in addrs, f"{r} interfaces must have no kernel IPv4 address"
        assert run_ns(r, "sysctl", "-n", "net.ipv4.ip_forward").stdout.strip() == "0"


def test_nobody_answers_for_the_router_yet(topo):
    # Until tinyrouter answers ARP (M2) and ICMP (M3), pinging the gateway must fail.
    assert run_ns("h1", "ping", "-c", "1", "-W", "1", "10.1.0.1").returncode != 0
