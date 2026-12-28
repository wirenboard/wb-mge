# WB-MGE
Wiren Board Multiprotocol Gateway

## Project Description

WB-MGE is designed to connect devices with RS-485 interface and WBIO I/O side modules to an automation server via Ethernet or Wi-Fi.

All functions described below are configured and monitored through the built-in web interface:

![WB-MGE web interface — Dashboard](docs/images/dashboard.png)

Two modes are available for each port:

 - **Modbus TCP** — for Modbus devices only: a full **Modbus TCP ↔ Modbus RTU** converter.
   Toward the network the gateway acts as a Modbus TCP server, and on the RS-485 bus as a Modbus
   RTU master: it strips the MBAP header from the TCP request, builds an RTU frame (appends the
   CRC), polls the device and wraps the RTU reply back into Modbus TCP.
 - **Transparent gateway** — suitable for any protocols running over RS-485; bytes are forwarded
   as-is, without frame parsing. It can run as a TCP **server** (waits for incoming connections)
   or a TCP **client** (connects out to a remote `ip:port`).

   ![Per-port mode — Modbus TCP and Transparent bridge](docs/images/tcp-gateway.png)

   *Each port is switched independently between **Modbus TCP** and **Transparent bridge**
   (server/client) on the TCP gateway page.*

On top of either mode, each port can additionally enable:

 - **Cache (Cache TCP)** — passively tracks the Modbus traffic on the bus, stores the latest
   register and coil values and serves them over a dedicated Modbus TCP server without
   re-polling the devices (a "from cache" reply). Also exposed via `GET /cache/json` and `/cache/csv`.

   ![Cache — Register map page](docs/images/register-map.png)

   *The **Register map** page shows the cache auto-built from observed bus traffic, the value
   timeout and reset controls, CSV/JSON export, and the Modbus TCP server (port 504) that replies
   straight from cache.*

 - **Sniffer** — captures RS-485 traffic in both directions, decodes Modbus frames and streams
   them to the web UI over WebSocket for diagnostics.

   ![Sniffer — packet capture and Send packet tool](docs/images/sendpacket-read.png)

   *Press **Start** to stream live decoded frames (filter by Slave ID / function code, click a
   row to decode it); the **Send packet** tool builds and injects read (FC01–FC04) and write
   (FC05/06/15/16) requests with an automatically computed CRC and a live frame preview.*

Separately, both ports together can run as a:

 - **Repeater** — a transparent serial-to-serial passthrough that links the two RS-485 ports
   directly to each other instead of to the network: bytes received on Port 1 are forwarded to
   Port 2 and vice versa, as-is, without frame parsing. It is used to extend the RS-485 line and
   restore signal integrity. The mode activates only when **both** ports are switched to repeater
   mode; the *Repeater* page of the web UI shows live forwarding statistics — bytes forwarded in
   each direction, dropped bytes per port, uptime and average throughput (the raw counters are
   also exposed under the `repeater` object of `GET /info`). **Warning:** while the repeater is
   active, the two segments behave as if they were electrically connected — if a master is present
   on both sides, the buses collide and communication fails.

   ![Repeater — Port 1 ↔ Port 2 bridge](docs/images/repeater.png)

   *The Repeater page shows the enable toggle and live forwarding statistics; the mode activates
   only when both ports are switched to repeater mode.*

## Device Register Map (Unit ID 255)

The gateway itself answers Modbus polls on its own address **Unit ID 255 (0xFF)** — per the
Modbus Messaging Implementation Guide this address is reserved for the TCP gateway itself.
It works in both **Modbus TCP** and **Cache TCP** modes, regardless of cache state (in Modbus
TCP mode such a request is NOT forwarded to RS-485). Read functions **FC03** and **FC04** are
supported.

### Registers (FC03/FC04, read-only)

| Address (dec) | Address (hex) | Regs | Type   | Description                                                         |
|---------------|---------------|------|--------|---------------------------------------------------------------------|
| 104–105       | 0x0068–0x0069 | 2    | u32    | Uptime since boot, seconds                                          |
| 121           | 0x0079        | 1    | u16    | Current supply voltage, mV                                          |
| 200–219       | 0x00C8–0x00DB | 20   | string | Device model                                                        |
| 220–244       | 0x00DC–0x00F4 | 25   | string | Commit hash and branch the firmware was built from                  |
| 250–265       | 0x00FA–0x0109 | 16   | string | Firmware version (string)                                           |
| 266–267       | 0x010A–0x010B | 2    | u32    | Serial number generation scheme (4 = derived from the 48-bit MAC)   |
| 268–271       | 0x010C–0x010F | 4    | u64    | Serial number, MSW-first (the 48-bit MAC in the low bits)           |
| 290–301       | 0x0122–0x012D | 12   | string | Firmware signature                                                  |
| 320           | 0x0140        | 1    | u16    | Firmware version: MAJOR                                             |
| 321           | 0x0141        | 1    | u16    | Firmware version: MINOR                                             |
| 322           | 0x0142        | 1    | u16    | Firmware version: PATCH                                             |
| 323           | 0x0143        | 1    | s16    | Firmware version: SUFFIX (+N for `+wbN`, −N for `-rcN`, 0 if none)  |
| 324–325       | 0x0144–0x0145 | 2    | u32    | Numeric firmware version (little-endian word order: 324 = low word) |
| 326–327       | 0x0146–0x0147 | 2    | u32    | Numeric firmware version (big-endian word order: 326 = high word)   |
| 528–529       | 0x0210–0x0211 | 2    | u32    | Packets processed (since last cache reset)                          |
| 530–531       | 0x0212–0x0213 | 2    | u32    | Seconds since the last packet on the bus                            |
| 532           | 0x0214        | 1    | u16    | Devices currently on the bus (unique slave_ids in cache)            |
| 533           | 0x0215        | 1    | u16    | Average bus poll rate, polls/min                                    |
| 534           | 0x0216        | 1    | u16    | Cache value timeout, seconds                                        |
| 65505         | 0xFFE1        | 1    | u16    | Total RAM, KB                                                       |
| 65506         | 0xFFE2        | 1    | u16    | Used RAM, KB                                                        |
| 65507         | 0xFFE3        | 1    | u16    | Free RAM, KB                                                        |
| 65508         | 0xFFE4        | 1    | u16    | Last MCU reboot reason                                              |

### Register map notes

- **FC03 and FC04 share one address space**: every address in the table answers on both function
  codes with the same value, which is why one table covers both. For cross-referencing the Wiren
  Board common register map: that map files the firmware signature (290–301) as holding registers
  and every other field listed here as an input register.
- **Strings (model, firmware version, signature)**: MEM_8 packing — 1 character per register in
  the low byte, high byte = 0x00; the tail is zero-padded.
- **Git info**: 2 characters per register, first character in the low byte; the tail is zero-padded.
- **Multi-register integers** (except 324–325) use big-endian word order — the most significant
  word is at the lower register address.
- **Numeric version** is computed per the Wiren Board rule
  ([wiki](https://wiki.wirenboard.com/wiki/Modbus-hardware-version)):
  `if (SUFFIX >= 0) enc = SUFFIX + 128; else enc = -1 - SUFFIX;`
  `VERSION = (MAJOR << 24) | (MINOR << 16) | (PATCH << 8) | enc`.
- **RAM block** (65505–65507) follows the Wiren Board common register map (total / used / free),
  but is reported in **kilobytes**, not the bytes that map specifies: an ESP32 heap is hundreds of
  KB and a byte count would sit saturated at 0xFFFF in a u16. "Total RAM" is the total size of the
  internal **heap**, not the full SRAM of the chip, so it reads well below the datasheet figure.
  Of the WB diagnostics block (65504–65508), register **65504** — the "maximum used stack" slot —
  is the only one deliberately not implemented: this firmware is multi-tasking and has no single
  stack to report.
- **Reboot reason** (65508): 1 — LPWR (brownout / wake from sleep), 2 — WWDG (interrupt
  watchdog), 3 — IWDG (task / generic watchdog), 4 — SFT (software reset / panic), 5 — POR
  (power-on), 6 — PIN (external reset), 0 — unknown. Mapped from `esp_reset_reason()`.
- **Bus statistics** (528–534) come from the multimaster cache; with the cache inactive these
  fields read as 0. The block sits at 528 to stay clear of the Wiren Board common register map —
  in particular of the bootloader-version field, which is **8 holding registers from 330**
  (330–337, `modbus_client -t0x03 -r330 -c8`) and is left undefined here.
- Reading a range where at least one address is undefined returns exception **0x02** (illegal
  data address); a function other than FC03/FC04 returns exception **0x01** (illegal function).

## Manual UI Test Procedures

Manual UI verification scenarios. Each document contains step-by-step procedures with
expected outcomes.

- [docs/ui_smoke_test.md](docs/ui_smoke_test.md) — high-level visual smoke test of the
  whole web UI: every menu page opens, buttons react, forms accept input, mobile
  viewport works. Russian.

## Manual Build Instructions

### Prerequisites

1. **Node.js 20.x** (version 20.x is required)
2. **Python 3.8+** (version 3.8 or higher is required)
3. **Git**

**Note:** These instructions are for Debian/Ubuntu systems

### 1. Install Node.js 20.x

```bash
curl -fsSL https://deb.nodesource.com/setup_20.x | sudo -E bash -
sudo apt-get install -y nodejs
```

### 2. Install EIM (ESP-IDF Installation Manager)

Debian:
```bash
echo "deb [trusted=yes] https://dl.espressif.com/dl/eim/apt/ stable main" | sudo tee /etc/apt/sources.list.d/espressif.list
sudo apt update
sudo apt install eim-cli
```

RPM-Based Linux:
```bash
sudo tee /etc/yum.repos.d/espressif-eim.repo << 'EOF'
[eim]
name=ESP-IDF Installation Manager
baseurl=https://dl.espressif.com/dl/eim/rpm/$basearch
enabled=1
gpgcheck=0
EOF

sudo dnf install eim-cli
```

MacOS:
```bash
brew tap espressif/eim
brew install eim
```


### 3. Install ESP-IDF


```bash
eim install -i v5.4.4
```

**Note:** the ESP-IDF version is pinned in four places, and they must all agree — plus the IDF actually installed must match them:

| Where | What it pins |
| ----- | ------------ |
| `EIM_IDF_VERSION` in `Makefile` | the version local/EIM builds activate and expect (`v5.4.4`) |
| `FROM espressif/idf:<tag>` in `Dockerfile` | the version CI and container builds use |
| `idf` version range in `main/idf_component.yml` | the versions the component manager accepts (`>=5.4.4,<5.5.0`) |
| `idf` version in `dependencies.lock` | the version the checked-in lock was resolved against (`5.4.4`) |

Two mechanical checks enforce this, and each one has its own escape hatch that disables only itself:

- `make check-idf-pins` compares `EIM_IDF_VERSION` with every `FROM espressif/idf:` tag in `Dockerfile` and with the `idf` version in `dependencies.lock`. It runs automatically before every firmware build (hardware, QEMU, Renode, and `make flash`). `IDF_PINS_CHECK=0` skips it, printing a warning.
- `scripts/idf_env.sh` compares the IDF actually in use with `EIM_IDF_VERSION` on every recipe that touches the IDF. `IDF_VERSION_CHECK=0` skips that comparison only — `IDF_PATH` must still point at a real IDF checkout.

The range in `main/idf_component.yml` is not a third check: it is a constraint the component manager evaluates only when it actually re-resolves the dependencies. With `dependencies.lock` committed and the manifest untouched it is never re-evaluated, so it does **not** catch a build on an off-pin IDF. It bites when a re-resolve does happen — no lock, an edited manifest, a changed set of direct dependencies — and then rejects an IDF outside the range with `no versions of idf match`. There is no environment override for it; the range is widened in the file.

**Building against a different ESP-IDF** (e.g. on v5.4.2, to reproduce the `uart_set_pin` regression that v5.4.2/v5.4.3 and v5.5/v5.5.1 carry) therefore takes three steps:

```bash
# 1. Install the version you want to build against
eim install -i v5.4.2

# 2. Widen the range in main/idf_component.yml by hand, e.g.
#      idf:
#        version: '>=5.4.2,<5.5.0'
#    Editing the manifest is itself what forces a dependency re-resolve (its hash
#    changes), and that re-resolve is the only moment the range is checked — so
#    the range must already cover the IDF you are moving to, or the re-resolve
#    you just triggered stops with "no versions of idf match".

# 3. Build with the pin override; IDF_PINS_CHECK=0 waives the cross-check
#    against Dockerfile/dependencies.lock, which still name the pinned version.
make IDF_PINS_CHECK=0 EIM_IDF_VERSION=v5.4.2 build-idf-project
```

Such a build re-resolves the dependencies and rewrites `dependencies.lock`; revert it together with `main/idf_component.yml` when done. Moving the project to a new IDF for good is the same thing done properly: update all four pins (and this README), and no override is needed.

### 4. Clone the Repository

```bash
git clone git@github.com:wirenboard/wb-mge.git
cd wb-mge
```

### 5. Build the Project

For a complete build (frontend + firmware):

```bash
make
```

To run all tests (C unit tests + frontend tests):

```bash
make test
```

If building components separately, first build the frontend:

```bash
make build-frontend
```

Then build the firmware:

```bash
make build-idf-project
```

## Make Dependency Graph

```mermaid
graph TD
    B["🔨 Full build"] --> all
    T["🧪 Run all tests"] --> test
    F["⚡ Flash firmware"] --> flash
    FA["⚡ Flash all partitions"] --> flash-all
    M["🔍 Device console"] --> monitor
    O["🌐 OTA update"] --> ota-flash
    C["🧹 Clean artifacts"] --> clean

    all --> build-frontend
    all --> build-idf-project
    build-idf-project --> prepare_release
    test --> unittests
    test --> test-frontend
```

```mermaid
graph TD
    BQ["🔨 Build for QEMU"] --> qemu-build
    W["🌐 QEMU web UI at localhost:21000"] --> qemu-web
    T["🧪 Run API tests in QEMU"] --> qemu-test
    R["⚡ Run QEMU basic mode"] --> qemu-run
    MC["🔍 QEMU console"] --> qemu-monitor
    CQ["🧹 Clean QEMU artifacts"] --> qemu-clean

    qemu-build --> build-frontend
    qemu-build --> build-idf-project-qemu

    qemu-web --> qemu-create-flash-image
    qemu-web --> qemu-create-efuse-image
    qemu-run --> qemu-create-flash-image
    qemu-run --> qemu-create-efuse-image
    qemu-test --> qemu-create-flash-image
    qemu-test --> qemu-create-efuse-image
    qemu-create-flash-image --> build-idf-project-qemu
    build-idf-project-qemu --> qemu-apply-idf-patches
    build-idf-project --> apply-idf-patches
    qemu-apply-idf-patches --> check-idf-pins
    apply-idf-patches --> check-idf-pins
```

## Building with Docker

Docker allows you to build the project without installing ESP-IDF and Node.js on your host system.

### 0. Install Docker

Install Docker according to the official documentation for your OS:
https://docs.docker.com/desktop/setup/install/linux/

### 1. Build Docker Image

```bash
# From the project root directory
docker build -t wb-mge-builder .
```

This will create a Docker image with:
- ESP-IDF v5.4.4
- Node.js 20.x
- All necessary build tools

### 2. Run Container

```bash
docker run --rm -it -v $(pwd):/root/esp/project wb-mge-builder
```

### 3. Build Inside Container

Building inside the container is the same as manual building (see "Manual Build Instructions" section, step 3).

### Alternative: One-Command Build

You can build the project without entering the container:

```bash
docker run --rm -v $(pwd):/root/esp/project wb-mge-builder make
```

> **Note:** After running `docker run … make`, artifacts in `build/` and `release/` are owned by root.
> Use `sudo make clean` or `sudo rm -rf build release` before any subsequent host build.

## Flashing the Device

Three routes out of this repository; they differ mainly in what they require on the host:

| Route | Command | Local ESP-IDF | What is written |
| ----- | ------- | ------------- | --------------- |
| OTA over HTTP | `make ota-flash` | not needed | application only, into the inactive OTA slot |
| Serial, via `idf.py` | `make flash` | required | bootloader, partition table, OTA data, application |
| Serial, via `esptool` | `make flash-all` | required | the same four images, straight from `build/` |

The two serial routes write the same set at the same offsets; they differ in how they get there, not
in what lands on the device. Neither of them touches `nvs` (all device settings) or `phy_init`, and
neither erases the flash — settings survive every route in this table.

All three take the model from `TARGET` — `mge_v3` by default, `mgu_v1` the other value.

The device flashes without this repository at all: the System page of its own web interface installs
a `.bin` by hand, and — when the browser can reach `fw-releases.wirenboard.com` — offers the
published `stable` / `testing` build for this board. Both paths end in the same `POST /update` as
`make ota-flash` below, which is usually the shortest way to put a CI artifact on a device.

### OTA over HTTP — `make ota-flash`

The only route that does not need the ESP-IDF toolchain on the host: it is plain `curl` against the
web interface of the firmware already running on the device — `POST /auth` for a session cookie,
then `POST /update` with the image. `python3` reads both answers, so it has to be on the host too;
without it the target stops at `ERROR: Authentication failed`, which names the wrong culprit. A
firmware built in Docker or downloaded from CI can be flashed from a machine where ESP-IDF was never
installed.

```bash
make ota-flash OTA_HOST=192.168.1.1 OTA_USER=admin OTA_PASS=admin
```

| Variable | Default | Meaning |
| -------- | ------- | ------- |
| `OTA_HOST` | `192.168.1.1` | address of the device's web interface |
| `OTA_USER` | `admin` | web-interface login |
| `OTA_PASS` | `admin` | web-interface password; a device without one takes any |

The target uploads `release/<RELEASE_FILE_NAME>` and builds nothing itself — run `make` first; its
`prepare_release` step is what puts the image into `release/`. The directory is hard-coded in the
recipe, so an image downloaded from CI has to be moved into `release/` before it can be sent.

**The expected file name is recomputed from the current checkout**, not discovered in `release/`:

```
<TARGET>__<VERSION>_<GIT_BRANCH>_<GIT_HASH>.bin      # e.g. mge_v3__1.3.2_main_d8efef1.bin
```

`VERSION` comes from the first `version:` line of `ChangeLog`, `GIT_BRANCH` and `GIT_HASH` from
git — with `/` in the branch name replaced by `_`, so `docs/flashing` gives `docs_flashing`.
Switching branches or committing after the build changes the name `make ota-flash` looks for, and it
then fails on an image that is sitting right there in `release/`. Either rebuild, or take the real
name from `ls release/` and pass it explicitly:

```bash
make ota-flash RELEASE_FILE_NAME=mge_v3__1.3.2_main_d8efef1.bin OTA_HOST=192.168.1.1
```

`release/` holds the application image alone. OTA writes it into whichever of `ota_0` / `ota_1` is
not currently running and, once the upload is verified, points `otadata` at it; the device then
reboots into the new image. The bootloader, the partition table and `nvs` (all device settings) stay
untouched, so settings survive the update. A changed partition layout cannot be delivered this way —
that needs a serial flash, either target, both of which rewrite the partition table.

The upload runs under a fixed `curl --max-time 60` with no variable to raise it. On a weak link a
~1.2 MB image does not fit into that, and the failure reads `ERROR: Firmware upload failed` without
mentioning the timeout.

### Serial — `make flash` and `make flash-all`

```bash
make flash
```

To drive `esptool` directly instead — the same four images at the same offsets, useful when
`idf.py flash` cannot detect the port automatically:

```bash
make flash-all
```

Both run the ESP-IDF toolchain from the host — `idf.py flash` and `python -m esptool` respectively,
both under `scripts/idf_env.sh` — so both need ESP-IDF of the pinned version installed locally (see
"Manual Build Instructions" above). What separates them is the preparation, not the result:
`make flash` first verifies the pin set and rebuilds the ESP-IDF project when it is out of date,
`make flash-all` writes what is already lying in `build/`. Neither rebuilds the frontend — that is a
separate `make build-frontend`, so an edited web interface reaches the device only after a full
`make`.

Having built in Docker does not lift that requirement: the serial adapter would have to be handed to
the container (`--device /dev/ttyUSB0`), which Docker Desktop does not support on macOS and offers
on Windows only through the WSL2 + `usbipd` detour.

## Connecting to Device Console

```bash
make monitor
```

To disconnect from the monitor, press `Ctrl+]`.

## Cleanup

```bash
make clean
```

Or inside container:

```bash
docker run --rm -v $(pwd):/root/esp/project wb-mge-builder make clean
```

Remove Docker image:
```bash
docker rmi wb-mge-builder
```

## Test infrastructure setup from scratch (Debian 13)

Steps to provision a clean Debian 13 (trixie) host to build the QEMU firmware and run the `api_tests/` suite end-to-end. Performed as `root`.

### 1. OS packages

```bash
apt-get update
apt-get install -y --no-install-recommends \
    ca-certificates curl gnupg lsb-release \
    git make cmake ninja-build \
    python3 python3-pip python3-venv \
    libusb-1.0-0 libssl-dev libffi-dev \
    libsdl2-2.0-0 libpixman-1-0 libslirp0 libglib2.0-0 \
    file flex bison gperf wget xz-utils dfu-util
```

### 2. Node.js 20.x

```bash
curl -fsSL https://deb.nodesource.com/setup_20.x | bash -
apt-get install -y nodejs
```

### 3. ESP-IDF v5.4.4 via EIM (Espressif Installation Manager)

Add the official EIM apt repository and install `eim-cli`:

```bash
echo "deb [trusted=yes] https://dl.espressif.com/dl/eim/apt/ stable main" \
    > /etc/apt/sources.list.d/espressif.list
apt-get update
apt-get install -y eim-cli
```

Install ESP-IDF (uses `/var/tmp/eim-work` as scratch space to avoid filling `/tmp`):

```bash
mkdir -p /var/tmp/eim-work
TMPDIR=/var/tmp/eim-work eim install --idf-versions v5.4.4 --target esp32 --non-interactive true -v
```

After install, ESP-IDF lives in `/root/.espressif/v5.4.4/esp-idf` and is activated with:

```bash
source /root/.espressif/tools/activate_idf_v5.4.4.sh
```

### 4. QEMU xtensa

EIM does not install QEMU. Use `idf_tools.py` from the activated environment:

```bash
source /root/.espressif/tools/activate_idf_v5.4.4.sh
python "$IDF_PATH/tools/idf_tools.py" install qemu-xtensa
```

This places the binary at `/root/.espressif/tools/tools/qemu-xtensa/esp_develop_*/qemu/bin/qemu-system-xtensa`, which the `make qemu-*` targets discover automatically.

### 5. Clone the repository

```bash
cd /root
git clone https://github.com/wirenboard/wb-mge.git
cd wb-mge
```

### 6. Python virtualenv for `api_tests/`

```bash
python3 -m venv api_tests/.venv
api_tests/.venv/bin/pip install -r api_tests/requirements.txt
```

The `make qemu-test` target selects the Python interpreter via `PYTEST_PYTHON`: it prefers
`api_tests/.venv/bin/python` (developer workflow) and falls back to `/opt/api_tests_venv/bin/python`
(CI/Docker image, where the venv is pre-baked). Override with `make qemu-test PYTEST_PYTHON=/path/to/python` if needed.

### 7. Build firmware + frontend and run tests

Build everything for QEMU (frontend + firmware with QEMU config):

```bash
cd /root/wb-mge
make qemu-build
```

Generate flash and eFuse images:

```bash
make qemu-create-flash-image
make qemu-create-efuse-image
```

Run the API test suite (boots QEMU, runs pytest, kills QEMU):

```bash
make qemu-test
```

Filter tests by name:

```bash
make qemu-test PYTEST_ARGS="-k test_auth"
```

Run the same suite in Renode (Linux x86_64; builds the Renode firmware, downloads the ROM, Renode and gvproxy into
`.renode/`, boots the machine, runs pytest with `--renode`, stops the machine; `PYTEST_ARGS` works the same way).
The downloaded Renode lacks the ESP32's floating-point instructions, so its Xtensa translation library is built from
the sources Renode pins, with `simulation/tlib-esp32-fpu.patch`, once, into `.renode/` (needs git, cmake, make and a
host gcc). A Renode of your own, passed as `RENODE_BIN`, is used as it is and needs the ESP32's FPU translators
(antmicro/tlib#49). To run the suite:

```bash
make renode-test
```

Run QEMU with web UI at http://localhost:21000 (port slot 0; `make qemu-ports` prints the ports
of the current slot, see `README_QEMU.md`):

```bash
make qemu-web
```

If a previous QEMU run left a stale process, kill it before retrying:

```bash
pkill -9 -f qemu-system-xtensa
```

### Notes

- Initial run downloads ~2 GB of toolchains/components (EIM + xtensa toolchain + IDF managed components); expect ~10 minutes on a fresh host.
- ESP-IDF tools occupy ~5 GB under `/root/.espressif`. Allocate at least 15 GB of free disk before starting.
- `make qemu-create-flash-image` depends on `build-idf-project-qemu` and compiles QEMU firmware (incremental) before merging images. If `build/` contains a hardware build, it automatically runs `fullclean` and rebuilds for QEMU.

## Names the Web Interface Answers To

The web server, the HTTP API and the sniffer WebSocket answer only when the device is opened by one
of its own names:

- any IP address of the device, including one it is reached through over NAT or an SSH tunnel;
- its hostname and `<hostname>.local`;
- `localhost`;
- the names in **Allowed names** on the System page (`allowed_hosts` in `POST /settings`),
  separated by commas, up to 63 characters in all.

Opened by any other name - a name from the company DNS, a dynamic DNS name of a forwarded port -
the device answers `421 Misdirected Request` with a short explanation. Open
it by its IP address and add that name to **Allowed names**.

A request that changes something - any method but `GET`, `HEAD` and `OPTIONS` - and the sniffer
WebSocket are taken from a browser only from the device's own pages. A page of another site that
sends one gets `403 Forbidden` (the WebSocket is closed), because the browser names that site in
the `Origin` header and it is not the host the request is addressed to. The scheme and the ports are
not compared, so a proxy in front of the device may serve it over HTTPS. Such a proxy has to pass
the original `Host` on (in nginx `proxy_set_header Host $host;`), and that name has to be in
**Allowed names**: a proxy that sends the device's address as `Host` gets `403` for every change,
because the browser's `Origin` names the proxy. Scripts and other clients send no `Origin` and are
served as before. The frontend dev server drops `Origin` in its proxy.

Every reply forbids showing the web interface in a frame of another page
(`Content-Security-Policy: frame-ancestors 'none'`, `X-Frame-Options: DENY`), so a page of another
site cannot overlay it to steal clicks. The policy also lets the page load only the device's own
files and the firmware image from `fw-releases.wirenboard.com`; the browser must not guess another
type than a reply names (`X-Content-Type-Options: nosniff`) and sends no `Referer` to other sites.
The errors the web server answers by itself (an unknown address, a method an address does not
take, a request it cannot parse) carry the same headers.

## Logging In to the Web Interface

From the factory the device has no password: the web interface and the API are open to anyone on
the network. On the first visit the web interface offers to set a username and a password; "Not
now" skips it, and the browser remembers that, so the offer comes once per browser. They can also
be set on the System page at any time. `GET /session` answers `password_set: false` without a
session, and `POST /auth` lets any login and password in without one, so scripts written for the
`admin`/`admin` of earlier versions keep working. The request that sets the first password gets a
session cookie in its answer.

A device updated from an earlier version keeps its password, `admin` included.

A password is 8 to 31 printable ASCII characters and differs from the login, so `admin` cannot be
set again. A password cannot be removed; only a factory reset of the settings (the Config button
or the `set_default_settings` command) brings the no-password state back.

Changing the login or the password needs the current password: the System page asks for it, and
the API takes it in `current_pass` of `POST /settings`. It is not needed while no password is set.
A wrong or missing current password counts as a failed login, and while the client has to wait, a
request that carries the login or the password is refused even if it only resends the stored ones.

`GET /settings` returns no passwords: neither that of the web interface nor those of the Wi-Fi
access point and of the Wi-Fi network the device joins. `wifi.ap_pass_set` and `wifi.sta_pass_set`
say whether the Wi-Fi ones are set, and `wifi.ap_pass_source` where the access point one comes
from: `efuse` for the factory password from eFuse, the one on the device label; `mac` for the one
derived from the MAC address on early devices without it; `user` for any other. A `POST /settings`
without a password keeps the stored one, so the password fields of the web interface stay empty
unless the password is to be changed. A settings file downloaded from the web interface carries no
passwords, and uploading one keeps the passwords set on the device. JSON answers carry
`Cache-Control: no-store`, so browsers do not keep them.

Password guessing is slowed down for every client address separately: after 5 failed logins in a
row the next attempt is possible after 1 s, and every further failure doubles the wait, up to 60 s.
During the wait `POST /auth` refuses even the right password and says in `retry_after` how many
seconds are left. A successful login clears the count.

A login opens a session: the `session_id` cookie with a random 128-bit id. Up to 10 sessions live at
once. A session ends a day after the login, on logout, when the login or the password is changed
(every session except the one that changed them) and on a factory reset of the settings (every
session). Sessions survive a reboot command and a firmware update, and their day is then counted
from the restart; they do not survive a power loss. The sniffer
WebSocket is closed when the session it was opened with ends: at once on a logout or when sessions
are dropped, within 30 s once its day is over.

## Connection Limits

The web server holds up to 12 connections. When they are all taken, it closes the one used least
recently to take a new client, so clients that went away without closing, or ones that only hold
their connection, cannot lock everybody out of the web interface; the sniffer page reconnects its
WebSocket by itself. A reply that a client does not read is given up after 5 s.

The Modbus TCP gateway takes at most 8 clients on each of its ports (502, 503), and so does the
cache server (504), but all of them together take at most 10: every client holds a socket and a task with
about 4.5 KB of RAM, and the device has about 77 KB free. A transparent bridge takes one client.
A client beyond a limit is disconnected at once; the place is free again once a client leaves.
With every place taken, a transparent bridge on the other port and 12 idle web connections, the
web interface still answers and the device keeps about 40 KB free (measured on a device; at 14
clients it ran out of memory). The sockets cover all of it at once; `main/main.c` checks that
budget at compile time against `CONFIG_LWIP_MAX_SOCKETS` and `CONFIG_LWIP_MAX_ACTIVE_TCP`.

## Wi-Fi Access Point Password

The factory access point password is 12 characters written into eFuse at production and printed on
the device label; `GET /settings` reports it as `"ap_pass_source": "efuse"`.

Early devices left the factory with no password in eFuse and use a 10-digit one derived from the MAC
address instead (`"ap_pass_source": "mac"`). Anyone within Wi-Fi range can work it out from the
network name, so the Network page warns about it. On such a device set a password of your own on the
Network page, or turn the access point off.

The factory password can be written into eFuse afterwards only by the production test stand: it
writes a random password into the empty eFuse block, protects the block from writing and prints a
new label. eFuse cannot be rewritten, so the stand checks that the block is empty and does it once.
Do not write the block by hand: a mistake there cannot be undone.

At its start the firmware replaces a password derived from the MAC with the one in eFuse and writes a
warning to the log; a password set by the user stays. This concerns the devices whose eFuse got the
password after their first start: their access point now takes the password from the new label.

## Permanently Disabling Wi-Fi

WB-MGE supports a one-way permanent Wi-Fi disable mode. When activated, the Wi-Fi hardware driver
is never initialised — the radio stays off across all boots. The Wi-Fi settings section is hidden
in the web UI. This mode cannot be reversed via the API.

**Activate via API (requires reboot to take effect):**

```bash
# Authenticate first (a device without a password needs no login)
curl -s -c cookies.txt -X POST http://192.168.0.7/auth \
  -H 'Content-Type: application/json' \
  -d '{"login":"<login>","pass":"<password>"}'

# Permanently disable Wi-Fi
curl -s -b cookies.txt -X POST http://192.168.0.7/settings \
  -H 'Content-Type: application/json' \
  -d '{"wifi_perm_disable": true}'

# Reboot to apply
curl -s -b cookies.txt -X POST http://192.168.0.7/cmd \
  -H 'Content-Type: application/json' \
  -d '{"cmd": "reboot"}'
```

After reboot, `GET /settings` no longer includes a `wifi` group and returns `"wifi_perm_disable": true`.
Sending `{"wifi_perm_disable": false}` is silently ignored.

> **Warning:** This operation is irreversible via the API. To restore Wi-Fi, perform a factory reset
> via the Config button (hold 5 seconds) or flash the device firmware again.
