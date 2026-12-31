#!/usr/bin/env bash
set -euo pipefail
umask 077

password='__SQLSIM_PASSWORD__'
apt-get update
apt-get install -y podman
systemctl enable --now podman-restart.service
printf 'ACCEPT_EULA=Y\nMSSQL_PID=Developer\nMSSQL_SA_PASSWORD=%s\n' "$password" > /root/sqlsim.env
podman run --name sqlsim-validation --restart unless-stopped \
    --env-file /root/sqlsim.env --publish 1433:1433 \
    --ulimit nofile=65536:65536 --detach \
    mcr.microsoft.com/mssql/server:2025-CU11-ubuntu-24.04

ready=false
for attempt in $(seq 1 60); do
    if printf '%s\n' "$password" | podman exec -i sqlsim-validation bash -c \
        'read -r SQLCMDPASSWORD; export SQLCMDPASSWORD; /opt/mssql-tools18/bin/sqlcmd -S localhost -U sa -C -l 5 -b -Q "SELECT @@VERSION; IF DB_ID(N'\''validation'\'') IS NULL CREATE DATABASE validation"' \
        > /root/sqlsim-version.txt; then
        ready=true
        break
    fi
    sleep 5
done
if [[ "$ready" != true ]]; then
    echo 'SQL Server fixture readiness failed.' >&2
    exit 1
fi
unset password
touch /root/sqlsim-ready
