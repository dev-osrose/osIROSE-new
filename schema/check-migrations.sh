#!/bin/sh
# CI: the old schema (baseline.sql) plus every update must equal a fresh
# migrations/01-osirose.sql, tables, routines and schema_version alike.
#
# Usage: DB_HOST=... DB_ROOT_PASS=... [DB_PORT=3306] schema/check-migrations.sh
set -eu
schema="$(dirname "$0")"
root() { mariadb -h"$DB_HOST" -P"${DB_PORT:-3306}" -uroot -p"$DB_ROOT_PASS" "$@"; }
dump() {
  mariadb-dump -h"$DB_HOST" -P"${DB_PORT:-3306}" -uroot -p"$DB_ROOT_PASS" --no-data --routines --skip-comments \
    --skip-dump-date "$1" | sed 's/ AUTO_INCREMENT=[0-9]*//'
  root -N "$1" -e "SELECT version FROM schema_version ORDER BY version;"
}

for db in migrated fresh; do root -e "DROP DATABASE IF EXISTS check_$db; CREATE DATABASE check_$db;"; done
root check_migrated < "$schema/baseline.sql"
DB_USER=root DB_PASS="$DB_ROOT_PASS" DB_NAME=check_migrated "$schema/migrate.sh"
root check_fresh < "$schema/migrations/01-osirose.sql"

out=$(mktemp -d)
dump check_migrated > "$out/migrated.sql"
dump check_fresh > "$out/fresh.sql"
for db in migrated fresh; do root -e "DROP DATABASE check_$db;"; done
if ! diff -u "$out/migrated.sql" "$out/fresh.sql"; then
  echo "baseline.sql + updates/ differ from migrations/01-osirose.sql (above: - migrated, + fresh)"
  exit 1
fi
echo "migrations match the fresh schema"
