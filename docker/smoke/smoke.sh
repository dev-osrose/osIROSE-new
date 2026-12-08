#!/bin/sh
# Smoke test: builds the server images, starts docker-compose.yml's stack with
# test settings (compose.smoke.yml, smoke.env, srv_data from the test
# fixture), then SmokeBot logs in through the node with a one-time token,
# enters a map and sends an emote. Exits non-zero, with the servers' logs, when any of that fails.
# Removes the stack and its volumes afterwards.
#
# Run from anywhere with docker, Compose 2.24.4+ and jq; the Docker daemon
# must see this checkout at the same path (true for a local daemon and for
# GitLab's dind service, which shares the build directory).
set -eu
cd "$(dirname "$0")/../.."
export COMPOSE_PROJECT_NAME=osirose-smoke
export COMPOSE_FILE=docker-compose.yml:docker/smoke/compose.smoke.yml
compose() { docker compose --env-file docker/smoke/smoke.env "$@"; }
sql() { compose exec -T mariadb mariadb -uroot -psmoke-root osirose -e "$1"; }
# Until the named containers report healthy (up --wait would also fail on the
# migrate service, which exits when done), at most five minutes.
wait_healthy() {
  for _ in $(seq 150); do
    [ "$(docker inspect -f '{{.State.Health.Status}}' "$@" | sort -u)" = healthy ] && return 0
    sleep 2
  done
  echo "smoke: not healthy in time: $(docker inspect -f '{{.Name}} {{.State.Health.Status}}' "$@" | tr '\n' ' ')" >&2
  return 1
}

if ! docker run --rm -v "$PWD:/checkout:ro" alpine:3.22 test -f /checkout/docker/smoke/smoke.sh; then
  echo "smoke: the Docker daemon cannot see $PWD, so the stack's bind mounts would be empty" >&2
  exit 1
fi

# server.example.json, with the certificate checked by the smoke name.
mkdir -p docker/smoke/work
jq '.ssl.sniHostname = "osirose-smoke" | .ssl.caFile = "/certs/fullchain.pem"' \
  config/server.example.json > docker/smoke/work/server.json

finish() {
  status=$?
  if [ "$status" -ne 0 ]; then compose logs --no-color --tail 80 login character map node migrate || true; fi
  compose down -v --remove-orphans > /dev/null 2>&1 || true
  exit "$status"
}
trap finish EXIT

# One compile per CPU ran out of memory on the CI runner.
compose build --build-arg BUILD_JOBS="${SMOKE_BUILD_JOBS:-4}" login character map node
compose up -d --wait mariadb
# The accounts the servers link up with (README "Database setup"), and the player.
sql "CALL create_account('login', SHA2('test', 256)); CALL create_account('char', SHA2('test', 256));
     UPDATE accounts SET account_type = 'system' WHERE username IN ('login', 'char');
     CALL create_account('smoke', SHA2('unused', 256));"
compose up -d login character map node
wait_healthy osirose-login osirose-character osirose-map osirose-node

token=$(compose exec -T login /app/bin/LoginServer --make_token smoke | tail -n 1)
# The node tells clients 127.0.0.1 (externalIp), where its ports are published.
docker run --rm --network host osirose-smoke-login /app/bin/SmokeBot 127.0.0.1 "$token"
