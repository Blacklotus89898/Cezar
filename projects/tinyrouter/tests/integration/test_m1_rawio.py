"""M1: raw AF_PACKET I/O: receive, decode, send, and ignore our own transmissions."""
import signal
import time

from conftest import run_ns, spawn_ns

H1_ARP_REQUEST = "eth0: 02:00:00:00:01:02 > ff:ff:ff:ff:ff:ff ARP request who-has 10.1.0.1 tell 10.1.0.2"


def test_dump_sees_arp_requests_from_h1(topo, tr_bin):
    dump = spawn_ns("r1", tr_bin, "--dump", "-i", "eth0", "--count", "2")
    time.sleep(0.5)  # let the socket open
    run_ns("h1", "ping", "-c", "3", "-i", "0.5", "-W", "1", "10.1.0.1")  # unanswered → kernel keeps ARPing
    out, err = dump.communicate(timeout=10)
    assert dump.returncode == 0, err
    assert H1_ARP_REQUEST in out, f"stdout:\n{out}\nstderr:\n{err}"


def test_dump_listens_on_multiple_interfaces(topo, tr_bin):
    dump = spawn_ns("r2", tr_bin, "--dump", "-i", "eth0", "-i", "eth1", "--count", "1")
    time.sleep(0.5)
    run_ns("h2", "ping", "-c", "2", "-i", "0.5", "-W", "1", "10.2.0.1")
    out, err = dump.communicate(timeout=10)
    assert dump.returncode == 0, err
    assert "eth1: 02:00:00:00:02:02 > ff:ff:ff:ff:ff:ff ARP request who-has 10.2.0.1 tell 10.2.0.2" in out, out


def test_arping_gets_reply_from_host(topo, tr_bin):
    res = run_ns("r1", tr_bin, "--arping", "-i", "eth0", "--src", "10.1.0.1", "--target", "10.1.0.2")
    assert res.returncode == 0, res.stderr
    assert "reply from 10.1.0.2 is-at 02:00:00:00:01:02" in res.stdout


def test_arping_times_out_for_missing_host(topo, tr_bin):
    t0 = time.time()
    res = run_ns("r1", tr_bin, "--arping", "-i", "eth0", "--src", "10.1.0.1", "--target", "10.1.0.99",
                 "--timeout-ms", "500")
    assert res.returncode == 1
    assert "no reply within 500 ms" in res.stderr, res.stderr  # really waited, didn't just fail to open
    assert 0.4 < time.time() - t0 < 5


def test_dump_ignores_outgoing_frames_and_stops_on_sigterm(topo, tr_bin):
    dump = spawn_ns("r1", tr_bin, "--dump", "-i", "eth0")
    time.sleep(0.5)
    res = run_ns("r1", tr_bin, "--arping", "-i", "eth0", "--src", "10.1.0.1", "--target", "10.1.0.2")
    assert res.returncode == 0, res.stderr
    time.sleep(0.3)
    dump.send_signal(signal.SIGTERM)  # the `ip netns exec` wrapper execs, so this reaches tinyrouter
    out, err = dump.communicate(timeout=5)
    assert dump.returncode == 0, "SIGTERM should end the dump loop cleanly"
    assert "ARP reply 10.1.0.2 is-at 02:00:00:00:01:02" in out, out
    # r1's own request is PACKET_OUTGOING on that interface: it must be skipped.
    assert "who-has 10.1.0.2 tell 10.1.0.1" not in out, out
