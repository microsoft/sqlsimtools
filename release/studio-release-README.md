# sqlsim Studio for Ubuntu x64 and Windows ARM64

Starting with 1.1.0, these standalone Studio packages are Public Preview:

- `sqlsimstudio-<version>-linux-x64.tar.gz`: Ubuntu 24.04/26.04 LTS x64.
- `sqlsimstudio-<version>-win-arm64.zip`: native Windows ARM64.

Extract the entire archive into a new directory you control. Keep `sqlsim/`,
`sqlpysim/`, and the other packaged files beside the Studio executable.
Studio is self-contained; no .NET installation is needed.

Install Microsoft ODBC Driver 18 separately, matching the native architecture.
On Windows ARM64, use the ARM64 driver, not the x64 driver. Python is optional:
use native Python 3.11+ on Windows ARM64 or Python 3.10+ on Ubuntu, create a
`.venv` beside Studio, and install `sqlpysim/requirements.txt` into it. These
archives contain the Python source, not a preconfigured Python runtime.

Launch `./sqlsimstudio` on Ubuntu or `.\sqlsimstudio.exe` on Windows ARM64.
Studio opens your default browser. Use Edge/Chrome/Firefox on Ubuntu and
Edge/Chrome on Windows. The embedded manual is `sqlsimstudio.html`.
See the repository's [installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md)
for prerequisites, Python setup, upgrades, Windows unsigned-download warnings,
and troubleshooting.

`BUILD-INFO.json` records the release version, runtime, exact source commit,
and build URL. Native build, package extraction, engine help/version, Studio
startup, and offline API checks are release gates. These do not establish live
SQL/authentication correctness, actual browser interaction, or clean-desktop
acceptance on these platforms; those coverage gaps remain explicit.

Windows executables are unsigned; Public Preview does not establish publisher
reputation or remove SmartScreen/Defender warnings. Follow organizational
security policy and do not disable protection to force a blocked launch.

Run workloads only against databases you are authorized to test. Start with
one connection. Report sanitized problems through
[GitHub Issues](https://github.com/microsoft/sqlsimtools/issues/new/choose);
never include passwords, tokens, private bootstrap URLs, or customer data.
