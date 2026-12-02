#!/usr/bin/env bash
# Applies db/migrations/*.sql in name order, each once, each in its own transaction.
# Connection comes from the standard PostgreSQL variables (PGHOST, PGPORT, PGDATABASE,
# PGUSER, PGPASSWORD) or from ERP_DB_* when those are set.
set -euo pipefail

export PGHOST="${ERP_DB_HOST:-${PGHOST:-127.0.0.1}}"
export PGPORT="${ERP_DB_PORT:-${PGPORT:-5432}}"
export PGDATABASE="${ERP_DB_NAME:-${PGDATABASE:-erp}}"
export PGUSER="${ERP_DB_USER:-${PGUSER:-erp}}"
export PGPASSWORD="${ERP_DB_PASSWORD:-${PGPASSWORD:-}}"
export PGOPTIONS="-c client_min_messages=warning"

dir="$(cd "$(dirname "$0")/../db/migrations" && pwd)"
psql_cmd=(psql -v ON_ERROR_STOP=1 -X -q)

"${psql_cmd[@]}" -c "CREATE TABLE IF NOT EXISTS schema_migrations (
    version TEXT PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT now())"

for file in "$dir"/*.sql; do
    version="$(basename "$file" .sql)"
    applied="$("${psql_cmd[@]}" -tA -c "SELECT 1 FROM schema_migrations WHERE version = '${version//\'/}'")"
    if [[ "$applied" == "1" ]]; then
        echo "skip   $version"
        continue
    fi
    echo "apply  $version"
    "${psql_cmd[@]}" --single-transaction \
        -f "$file" \
        -c "INSERT INTO schema_migrations (version) VALUES ('${version//\'/}')"
done
echo "migrations up to date"
