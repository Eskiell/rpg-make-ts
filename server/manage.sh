#!/bin/sh
# Manage the private Linux deployment from any working directory.
set -eu
cd "$(dirname "$0")"

compose() {
    if [ -f project/Game.rpgw ]; then
        docker compose -f compose.yaml -f compose.game.yaml "$@"
    else
        docker compose -f compose.yaml "$@"
    fi
}

case "${1:-}" in
    build)
        docker build -t rpg-make-ts-postgres:17 postgres
        docker build -f Dockerfile -t rpg-make-ts-server:local ..
        ;;
    up)
        if [ ! -e .env ]; then
            root_password=$(openssl rand -hex 32)
            game_password=$(openssl rand -hex 32)
            (umask 077; set -C; printf 'POSTGRES_PASSWORD=%s\nRPG_DB_PASSWORD=%s\n' "$root_password" "$game_password" > .env)
        fi
        if ! docker image inspect rpg-make-ts-server:local rpg-make-ts-postgres:17 >/dev/null 2>&1; then
            ./manage.sh build
        fi
        compose up -d --wait --wait-timeout 150
        ;;
    status) compose ps ;;
    logs) compose logs --tail=100 ;;
    stop) compose stop ;;
    down) compose down ;;
    key) compose exec -T server cat /data/admin.token ;;
    *) echo "Usage: server/manage.sh {build|up|status|logs|key|stop|down}" >&2; exit 2 ;;
esac
