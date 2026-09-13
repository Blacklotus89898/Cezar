#!/usr/bin/env bash
# tinyrouter lab topology (Milestone M0). Run as root inside WSL/Linux.
#
#   ns h1                ns r1                          ns r2                 ns h2
#   10.1.0.2/24 ──veth── eth0 [10.1.0.1]  eth1 [10.12.0.1] ──veth── eth0 [10.12.0.2]  eth1 [10.2.0.1] ──veth── 10.2.0.2/24
#   gw 10.1.0.1                                                                                              gw 10.2.0.1
#
# Router interfaces get NO kernel IP address and forwarding is disabled, so the kernel
# ignores routed traffic: the router IPs in [brackets] belong to YOUR daemon (see lab/*.conf).
# MAC addresses are fixed so tests and config files can refer to them.
#
#   lab/topo.sh up       create everything (idempotent: tears down first)
#   lab/topo.sh down     delete everything
#   lab/topo.sh status   show namespaces, links, addresses
set -euo pipefail

NS=(h1 r1 r2 h2)

need_root() {
    if [[ $EUID -ne 0 ]]; then
        echo "run as root (in WSL you are root by default; elsewhere: sudo $0 $*)" >&2
        exit 1
    fi
}

down() {
    for ns in "${NS[@]}"; do
        ip netns del "$ns" 2>/dev/null || true
    done
}

# link <nsA> <ifA> <macA> <nsB> <ifB> <macB>
link() {
    local tmpa="tr-$1-$2" tmpb="tr-$4-$5"
    ip link add "$tmpa" type veth peer name "$tmpb"
    ip link set "$tmpa" netns "$1"
    ip link set "$tmpb" netns "$4"
    ip -n "$1" link set "$tmpa" name "$2"
    ip -n "$4" link set "$tmpb" name "$5"
    ip -n "$1" link set "$2" address "$3"
    ip -n "$4" link set "$5" address "$6"
}

up() {
    down
    for ns in "${NS[@]}"; do
        ip netns add "$ns"
        ip -n "$ns" link set lo up
    done

    link h1 eth0 02:00:00:00:01:02   r1 eth0 02:00:00:00:01:01
    link r1 eth1 02:00:00:00:12:01   r2 eth0 02:00:00:00:12:02
    link r2 eth1 02:00:00:00:02:01   h2 eth0 02:00:00:00:02:02

    # Hosts: normal kernel networking.
    ip -n h1 addr add 10.1.0.2/24 dev eth0
    ip -n h2 addr add 10.2.0.2/24 dev eth0
    for h in h1 h2; do
        ip -n "$h" link set eth0 up
        ip netns exec "$h" sysctl -qw net.ipv6.conf.all.disable_ipv6=1
    done
    ip -n h1 route add default via 10.1.0.1
    ip -n h2 route add default via 10.2.0.1

    # Routers: interfaces up, no IPv4 address, kernel forwarding off, IPv6 off (no stray ND/MLD noise).
    for r in r1 r2; do
        ip netns exec "$r" sysctl -qw net.ipv4.ip_forward=0
        ip netns exec "$r" sysctl -qw net.ipv6.conf.all.disable_ipv6=1
        ip netns exec "$r" sysctl -qw net.ipv6.conf.default.disable_ipv6=1
        ip -n "$r" link set eth0 up
        ip -n "$r" link set eth1 up
    done
    echo "topology up: h1 — r1 — r2 — h2"
}

status() {
    for ns in "${NS[@]}"; do
        echo "== $ns =="
        ip -n "$ns" -br link 2>/dev/null || echo "(missing)"
        ip -n "$ns" -br -4 addr 2>/dev/null | grep -v '^lo' || true
    done
}

need_root "$@"
case "${1:-}" in
    up) up ;;
    down) down; echo "topology down" ;;
    status) status ;;
    *) echo "usage: $0 up|down|status" >&2; exit 2 ;;
esac
