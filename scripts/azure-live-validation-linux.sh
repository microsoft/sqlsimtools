#!/usr/bin/env bash
# Invoked as root by azure-live-validation.ps1 on its dedicated Ubuntu VM.
set -euo pipefail
umask 077

source_ref="${1:?source ref required}"
tool="${2:?tool required}"
suite="${3:?suite required}"
run_id="${4:?run ID required}"
[[ "$source_ref" =~ ^[a-zA-Z0-9][a-zA-Z0-9._/-]*$ ]] || exit 2
[[ "$tool" == all || "$tool" == sqlsim || "$tool" == sqlpysim ]] || exit 2
[[ "$suite" == smoke || "$suite" == full ]] || exit 2
[[ "$run_id" =~ ^sqlsim-[a-f0-9]{32}$ ]] || exit 2
[[ "$EUID" == 0 && -n "${SUDO_UID:-}" && -n "${SUDO_GID:-}" && -n "${SUDO_USER:-}" ]] || {
    echo 'ERROR: invoke this payload through sudo on the dedicated VM.' >&2
    exit 2
}

work="/var/lib/sqlsimtools-live-validation/$run_id"
logs="$work/logs"
container="$run_id"
password_file="$work/sqlserver.password"
environment_file="$work/sqlserver.env"
archive="/home/$SUDO_USER/$run_id.tar.gz"
docker_started=false
monitor_pids=()
result=0
mkdir -p "$logs"

finish() {
    local status=$?
    trap - EXIT
    set +e
    for pid in "${monitor_pids[@]}"; do
        kill -KILL "$pid" || status=1
        wait "$pid"
        monitor_status=$?
        if [[ "$monitor_status" != 137 && "$monitor_status" != 0 ]]; then
            echo "ERROR: monitor $pid exited unexpectedly ($monitor_status)." >&2
            status=1
        fi
    done
    if [[ "$docker_started" == true ]]; then
        docker logs "$container" > "$logs/sqlserver-container.log" 2>&1 || status=1
        docker stats --no-stream "$container" > "$logs/sqlserver-resources.log" 2>&1 || status=1
        docker rm --force "$container" || status=1
    fi
    rm -f -- "$password_file" "$environment_file"
    python3 - "$status" "$logs" <<'PY'
import csv
import json
import pathlib
import sys

logs = pathlib.Path(sys.argv[2])
statuses = logs / "suite-status.tsv"
rows = list(csv.reader(statuses.open(), delimiter="\t")) if statuses.exists() else []
(logs / "result.json").write_text(json.dumps({
    "success": int(sys.argv[1]) == 0,
    "exitCode": int(sys.argv[1]),
    "suites": [{"name": name, "exitCode": int(code)} for name, code in rows],
}, indent=2))
PY
    [[ $? == 0 ]] || status=1
    tar -czf "$archive" -C "$work" logs || status=1
    chown "$SUDO_UID:$SUDO_GID" "$archive" || status=1
    if [[ -n "${SQLSIM_ARTIFACT_BASE:-}" ]]; then
        python3 - "$archive" "$logs/result.json" <<'PY'
import email.utils
import json
import os
import pathlib
import sys
import time
import urllib.error
import urllib.request

opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
token_url = ("http://169.254.169.254/metadata/identity/oauth2/token"
             "?api-version=2018-02-01&resource=https%3A%2F%2Fstorage.azure.com%2F")
for local_path, blob_name in ((sys.argv[1], "results.tar.gz"), (sys.argv[2], "result.json")):
    data = pathlib.Path(local_path).read_bytes()
    for attempt in range(18):
        try:
            token_request = urllib.request.Request(token_url, headers={"Metadata": "true"})
            with opener.open(token_request, timeout=30) as response:
                token = json.load(response)["access_token"]
            request = urllib.request.Request(
                os.environ["SQLSIM_ARTIFACT_BASE"] + "/" + blob_name,
                data=data, method="PUT", headers={
                    "Authorization": "Bearer " + token,
                    "x-ms-version": "2021-12-02",
                    "x-ms-date": email.utils.formatdate(usegmt=True),
                    "x-ms-blob-type": "BlockBlob",
                })
            with opener.open(request, timeout=60) as response:
                if response.status != 201:
                    raise RuntimeError("Unexpected Blob upload status: " + str(response.status))
            break
        except (urllib.error.HTTPError, urllib.error.URLError) as error:
            if isinstance(error, urllib.error.HTTPError) and error.code not in (401, 403, 408, 429, 500, 502, 503, 504):
                raise
            if attempt == 17:
                raise
            print("Artifact upload waiting for identity/network readiness (attempt "
                  + str(attempt + 1) + "/18)", file=sys.stderr)
            time.sleep(10)
PY
        [[ $? == 0 ]] || status=1
    fi
    echo "Validation exit: $status; artifact: $archive"
    exit "$status"
}
trap finish EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
exec > >(tee -a "$logs/provision.log") 2>&1

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y ca-certificates curl git docker.io python3-venv build-essential cmake unixodbc-dev jq time
ubuntu_version="$(. /etc/os-release && printf '%s' "$VERSION_ID")"
curl -fsSLo "$work/packages-microsoft-prod.deb" \
    "https://packages.microsoft.com/config/ubuntu/$ubuntu_version/packages-microsoft-prod.deb"
dpkg -i "$work/packages-microsoft-prod.deb"
apt-get update
ACCEPT_EULA=Y apt-get install -y msodbcsql18
systemctl start docker
ulimit -n 65536

git init "$work/source"
git -C "$work/source" remote add origin https://github.com/microsoft/sqlsimtools.git
git -C "$work/source" fetch --depth 1 origin "$source_ref"
git -C "$work/source" checkout --detach FETCH_HEAD
git -C "$work/source" rev-parse HEAD | tee "$logs/source-commit.txt"
{
    date --iso-8601=seconds
    uname -a
    lscpu
    free -m
    ulimit -a
} > "$logs/host.log"
vmstat -w 1 > "$logs/host-samples.log" &
monitor_pids+=("$!")

cd "$work/source/sqlsim"
bash ./build-linux.sh --clean
sqlsim="$PWD/build/linux-x64/sqlsim"
python3 -m venv "$work/venv"
source "$work/venv/bin/activate"
python --version | tee "$logs/python-version.txt"
python -m pip install -r "$work/source/sqlpysim/requirements.txt" --only-binary=:all: \
    --report "$logs/pip-install.json"
python -m pip check
python -c 'import importlib.metadata as m; from mssql_python import Cursor; print("mssql-python:", m.version("mssql-python")); assert callable(Cursor.cancel)' \
    | tee "$logs/python-driver.txt"
dpkg-query -W msodbcsql18 | tee "$logs/odbc-driver.txt"

python -c 'import secrets; print(secrets.token_urlsafe(27) + "aA1!")' > "$password_file"
{
    printf 'ACCEPT_EULA=Y\nMSSQL_PID=Developer\nMSSQL_SA_PASSWORD='
    cat "$password_file"
} > "$environment_file"
image=mcr.microsoft.com/mssql/server:2025-CU11-ubuntu-24.04
printf '%s\n' "$image" > "$logs/sqlserver-image.txt"
docker run --name "$container" --env-file "$environment_file" \
    --publish 127.0.0.1:1433:1433 --ulimit nofile=65536:65536 --detach "$image"
docker_started=true
docker stats --format '{{json .}}' "$container" > "$logs/server-samples.log" &
monitor_pids+=("$!")
ready=false
for attempt in $(seq 1 60); do
    if "$sqlsim" -S 127.0.0.1,1433 -d master -U sa -P - -C -l 2 -Q "SELECT @@VERSION" \
        < "$password_file" > "$logs/sqlserver-version.log" 2> "$logs/sqlserver-startup.err"; then
        ready=true
        break
    fi
    sleep 3
done
if [[ "$ready" != true ]]; then
    echo 'ERROR: SQL Server did not become ready within five minutes.' >&2
    exit 1
fi
"$sqlsim" -S 127.0.0.1,1433 -d master -U sa -P - -C -l 10 -Q "CREATE DATABASE sqlsim_live" -q < "$password_file"

server_diagnostics="SELECT cpu_count, max_workers_count, physical_memory_kb FROM sys.dm_os_sys_info; SELECT name, value_in_use FROM sys.configurations WHERE name IN ('max worker threads', 'user connections', 'max server memory (MB)'); SELECT wait_type, waiting_tasks_count, wait_time_ms FROM sys.dm_os_wait_stats WHERE wait_type IN ('THREADPOOL', 'SOS_SCHEDULER_YIELD')"
"$sqlsim" -S 127.0.0.1,1433 -d master -U sa -P - -C -l 10 -Q "$server_diagnostics" \
    < "$password_file" > "$logs/server-settings-before.log"

run_suite() {
    local name="$1" code=0
    shift
    if "$@" 2>&1 | tee "$logs/$name.log"; then
        code=0
    else
        code=$?
        result=1
    fi
    printf '%s\t%d\n' "$name" "$code" >> "$logs/suite-status.tsv"
}
auth=(--server 127.0.0.1,1433 --database sqlsim_live --username sa --password-file "$password_file")
if [[ "$tool" == all || "$tool" == sqlsim ]]; then
    cd "$work/source/sqlsim"
    run_suite sqlsim-smoke bash ./smoke-test-linux.sh --skip-build "${auth[@]}"
    if [[ "$suite" == full ]]; then
        run_suite sqlsim-full bash ./full-test-suite-linux.sh "${auth[@]}"
    fi
fi
if [[ "$tool" == all || "$tool" == sqlpysim ]]; then
    cd "$work/source/sqlpysim"
    run_suite sqlpysim-unit python -m unittest discover -s tests -p 'test_*.py' -v
    run_suite sqlpysim-smoke bash ./smoke-test-linux.sh --skip-install "${auth[@]}"
    if [[ "$suite" == full ]]; then
        run_suite sqlpysim-full bash ./full-test-suite-linux.sh --skip-install "${auth[@]}"
    fi
fi
"$sqlsim" -S 127.0.0.1,1433 -d master -U sa -P - -C -l 10 -Q "$server_diagnostics" \
    < "$password_file" > "$logs/server-settings-after.log"
exit "$result"
