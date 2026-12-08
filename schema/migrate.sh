#!/bin/sh
# Brings a database up to the current schema: applies each schema/updates/NNNN-*.sql
# newer than its schema_version, in order, then records it. A fresh database
# made from migrations/01-osirose.sql is already current and gets nothing.
#
# Usage: DB_HOST=... DB_USER=... DB_PASS=... DB_NAME=osirose [DB_PORT=3306] schema/migrate.sh
set -eu
updates="$(dirname "$0")/updates"

db() { mariadb -h"$DB_HOST" -P"${DB_PORT:-3306}" -u"$DB_USER" -p"$DB_PASS" "$DB_NAME" "$@"; }

# Databases from before the migrations (schema version 0) lack the table.
db -e "CREATE TABLE IF NOT EXISTS schema_version (version int(10) unsigned NOT NULL, PRIMARY KEY (version)) ENGINE=InnoDB DEFAULT CHARSET=utf8;"
current=$(db -N -e "SELECT COALESCE(MAX(version), 0) FROM schema_version;")
echo "schema version $current"

for file in "$updates"/[0-9][0-9][0-9][0-9]-*.sql; do
  [ -e "$file" ] || continue
  version=$(basename "$file" | cut -c1-4 | sed 's/^0*//')
  [ "$version" -le "$current" ] && continue
  echo "applying $(basename "$file")"
  { cat "$file"; echo; echo "INSERT INTO schema_version VALUES ($version);"; } | db
done
