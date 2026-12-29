#!/usr/bin/env bash
# Start a disposable SQL Server container for CI live tests.
#
# Generates a random sa password, writes it to a 0600 file, masks it in the
# GitHub Actions log, starts the container with the password in an env file
# (never on a command line), and waits until the engine accepts logins.
#
# Usage: bash scripts/ci/start-sqlserver-container.sh PASSWORD_FILE [IMAGE [PORT]]
# The Podman container is named sqlsimtools-sql and binds to loopback only.
set -euo pipefail

password_file="${1:?usage: start-sqlserver-container.sh PASSWORD_FILE [IMAGE [PORT]]}"
image="${2:-mcr.microsoft.com/mssql/server:2025-latest}"
port="${3:-1433}"

if ! command -v podman >/dev/null; then
  echo 'Podman is required to start the SQL Server fixture.' >&2
  exit 1
fi

podman_cmd=(podman)
publish_args=(-p "127.0.0.1:$port:1433")
if [ "${GITHUB_ACTIONS:-}" = true ]; then
  # Rootful Podman avoids rootless port-forwarding issues on hosted runners.
  podman_cmd=(sudo podman)
  publish_args+=(-p "[::1]:$port:1433")
fi

password="$(openssl rand -base64 30 | tr -d '/+=\n' | cut -c1-28)Aa1!"
if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::add-mask::$password"; fi

umask 077
printf '%s\n' "$password" > "$password_file"
env_file="$(mktemp)"
trap 'rm -f "$env_file"' EXIT
printf 'ACCEPT_EULA=Y\nMSSQL_SA_PASSWORD=%s\nMSSQL_PID=Developer\n' "$password" > "$env_file"

"${podman_cmd[@]}" run -d --name sqlsimtools-sql --env-file "$env_file" \
  "${publish_args[@]}" "$image" >/dev/null
trap 'rm -f "$env_file"; "${podman_cmd[@]}" rm --force --ignore sqlsimtools-sql' EXIT
echo "Started $image; waiting for SQL Server..."

for _ in $(seq 1 90); do
  if "${podman_cmd[@]}" logs sqlsimtools-sql 2>&1 | grep 'SQL Server is now ready for client connections' >/dev/null; then
    break
  fi
  sleep 2
done

# Recovery of system databases can lag the ready message; confirm a login.
ready=false
for _ in $(seq 1 30); do
  if "${podman_cmd[@]}" exec sqlsimtools-sql bash -c '
       SQLCMDPASSWORD="$MSSQL_SA_PASSWORD" exec /opt/mssql-tools18/bin/sqlcmd \
         -S localhost -U sa -C -b -h -1 -Q "SET NOCOUNT ON; SELECT 1"
     ' >/dev/null 2>&1; then
    ready=true
    break
  fi
  sleep 2
done

if [ "$ready" != true ]; then
  echo "SQL Server did not accept a login inside the container." >&2
  "${podman_cmd[@]}" logs sqlsimtools-sql 2>&1 | tail -n 50 >&2
  exit 1
fi

host_ready=false
for _ in $(seq 1 30); do
  if timeout 1 bash -c 'exec 3<>/dev/tcp/localhost/$1' _ "$port" 2>/dev/null; then
    host_ready=true
    break
  fi
  sleep 1
done
if [ "$host_ready" = true ]; then
  trap 'rm -f "$env_file"' EXIT
  echo "SQL Server is accepting host connections on localhost:$port."
  exit 0
fi

echo "SQL Server did not become ready." >&2
"${podman_cmd[@]}" logs sqlsimtools-sql 2>&1 | tail -n 50 >&2
exit 1
