#!/bin/bash
# Start a gateway restricted to the one loopback fixture owned by this test.
# The caller supplies temp, port, and the destination profile.
start_gateway() {
  local allowed_port=${2:-$port}
  local gateway_prefix=${prefix:-}
  if [[ -z $gateway_prefix && ${binary:-} == *.exe ]]; then gateway_prefix=Z:; fi
  ssh-keygen -q -t ed25519 -N '' -f "$temp/gateway" >/dev/null
  ssh-keygen -q -t ed25519 -N '' -f "$temp/gateway-client" >/dev/null
  chmod 600 "$temp/gateway-client.pub"
  cat >"$temp/gateway.conf" <<CONFIG
HostKey $temp/gateway
PidFile none
AuthorizedKeysFile $temp/gateway-client.pub
AuthenticationMethods publickey
PubkeyAuthentication yes
PasswordAuthentication no
KbdInteractiveAuthentication no
UsePAM no
PermitRootLogin no
AllowUsers $(id -un)
LogLevel DEBUG1
AllowTcpForwarding local
PermitOpen 127.0.0.1:$allowed_port
AllowAgentForwarding no
X11Forwarding no
PermitTTY no
StrictModes no
UseDNS no
ForceCommand /bin/false
CONFIG
  setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork \
    "EXEC:/usr/sbin/sshd -i -e -f $temp/gateway.conf" 2>"$temp/gateway.log" &
  gateway_pid=$!
  local gateway_port
  for _ in {1..200}; do
    gateway_port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$temp/gateway.log" | head -1)
    [[ -n $gateway_port ]] && break
    kill -0 "$gateway_pid"
    sleep .05
  done
  [[ -n $gateway_port ]]
  printf '[127.0.0.1]:%s %s\n' "$gateway_port" "$(cat "$temp/gateway.pub")" >> "$temp/known_hosts"
  cat >> "$1" <<PROFILE
[ssh_proxy]
enabled=true
address=127.0.0.1
port=$gateway_port
username=$(id -un)
identity_file=$gateway_prefix$temp/gateway-client
PROFILE
}
