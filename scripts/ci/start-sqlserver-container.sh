#!/usr/bin/env bash
# Start a disposable SQL Server container for CI live tests.
#
# Generates a random sa password, writes it to a 0600 file, masks it in the
# GitHub Actions log, starts the container with the password in an env file
# (never on a command line), and waits until the engine accepts logins.
#
# Usage: bash scripts/ci/start-sqlserver-container.sh PASSWORD_FILE [IMAGE]
# The container is named sqlsimtools-sql and listens on localhost:1433.
set -euo pipefail

password_file="${1:?usage: start-sqlserver-container.sh PASSWORD_FILE [IMAGE]}"
image="${2:-mcr.microsoft.com/mssql/server:2025-latest}"

password="$(openssl rand -base64 30 | tr -d '/+=\n' | cut -c1-28)Aa1!"
if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::add-mask::$password"; fi

umask 077
printf '%s\n' "$password" > "$password_file"
env_file="$(mktemp)"
trap 'rm -f "$env_file"' EXIT
printf 'ACCEPT_EULA=Y\nMSSQL_SA_PASSWORD=%s\nMSSQL_PID=Developer\n' "$password" > "$env_file"

docker run -d --name sqlsimtools-sql --env-file "$env_file" -p 1433:1433 "$image" >/dev/null
echo "Started $image; waiting for SQL Server..."

for _ in $(seq 1 90); do
  if docker logs sqlsimtools-sql 2>&1 | grep -q 'SQL Server is now ready for client connections'; then
    break
  fi
  sleep 2
done

# Recovery of system databases can lag the ready message; confirm a login.
# docker exec -e NAME (no value) forwards the variable without putting the
# password on the docker command line.
export SQLCMDPASSWORD="$password"
for _ in $(seq 1 30); do
  if docker exec -e SQLCMDPASSWORD sqlsimtools-sql \
       /opt/mssql-tools18/bin/sqlcmd -S localhost -U sa -C -b -h -1 -Q "SET NOCOUNT ON; SELECT @@VERSION" 2>/dev/null | head -n 1; then
    echo "SQL Server is accepting logins."
    exit 0
  fi
  sleep 2
done

echo "SQL Server did not become ready." >&2
docker logs sqlsimtools-sql 2>&1 | tail -n 50 >&2
exit 1
