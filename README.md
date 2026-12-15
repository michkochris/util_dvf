> [!IMPORTANT]
> **ACTIVE DEVELOPMENT:** `util_dvf` (Vamped Dandified Yum - `dvf`) is currently under active, rigorous development as a zero-dependency, dual-architecture low-level C89/90 package manager with extended C++ FFI features for Fedora/Red Hat RPM ecosystems.

# util_dvf: Vamped Dandified Yum (dvf)

`util_dvf` brings the lightning-fast, modular design principles of `runepkg` into the notoriously complex world of RPM and DNF ecosystems. Designed for embedded systems, high-performance environments, and power users, `dvf` cuts through traditional DNF bloat while maintaining absolute transactional integrity and deterministic execution.

---

## Architectural Vision

Because RPM package headers, CPIO payloads, and DNF repository metadata (`repomd.xml`, primary SQLite/XML databases) carry immense structural complexity, `util_dvf` is built from day one as a strict **Finite State Machine (FSM)** transaction engine. 

By piggybacking on `runepkg`'s proven cascading configuration patterns and binary autocompletion architecture, `util_dvf` delivers uncompromising speed, safety, and predictability.

---

## 🏛️ The 2-Layer Multi-Repository Architectural Hierarchy

`util_dvf` is a downstream RPM package manager engine in a unified 2-layer, 5-repository modular architecture:

```text
                  +-----------------------------------+
                  |      arch-utils (Layer 0)         |
                  | Pure C89 Bare-Metal Rescue Engine |
                  +-----------------+-----------------+
                                    |
                                    v
+-----------------------+ +--------------------+ +-----------------------+
|  THE LINUX TRIFECTA   | |                    | |  EXPORT PIPELINE &    |
| (Package Fuel Drive)  | |     OMNIVAULT      | |  OMNIVAULT APPLET     |
|                       | |      (Layer 1)     | |     CAPABILITIES      |
| [1] runepkg (Debian)  | |                    | |                       |
|     .deb Payloads     |---> Master Stateful  |---> export_>_arch-utils |
|                       | |  Package Engine &  | |  export_>_runepkg     |
| [2] util_dvf (RPM)    | | Multicall Applet   | |  export_>_util_dvf    |
|     .rpm Payloads     |--->   Dispatcher     |---> export_>_echelon    |
|                       | |                    | |                       |
| [3] pacfiend (Arch)   | |                    | |  * omniash POSIX Sh   |
|     .pkg.tar.zst      | |                    | |  * SIMD grep / vi     |
+-----------------------+ +---------+----------+ +-----------------------+
                                    |
                                    v
                  +-----------------------------------+
                  |        Echelon (Layer 4)          |
                  | Dedicated Init & Supervisor System|
                  | Solarus PID 1 & Titan Supervisor  |
                  +-----------------------------------+
```

| Global Layer | Repository / Component | Primary Role & Modules | Precise Architecture & Design Purpose |
| :--- | :--- | :--- | :--- |
| **Layer 0: Bare-Metal Rescue Bedrock** | **`arch-utils`** | Pure ANSI C89 Rescue Suite (`utility_psychic`, `utility_*matter`, `utility_pack`, `utility_hash`, `utility_defensive`, `utility_util`). | **The Bare-Metal Foundation:** Zero external library dependencies, zero state/DB requirements, strict C89 purity (`make check-purity`). Holds all low-level filesystem primitives, archive unpacking, `usrmerge` alignment, and memory safety. Runs in standalone emergency recovery mode or initramfs. |
| **Layer 1: Multicall Applet Engine & Stateful Floor** | **`omnivault`** | **1. C89 Applet Floor:** `init`, `mount`, `cp`, `mv`, `rm`, `mkdir`, `tar`, `ar`, `gzip`, `xz`, `zstd`, `grep`, `vi`, `omni_solaris`.<br>**2. Stateful Engine:** `omni_state`, `omni_storage`, `omni_config`, `omni_completion`.<br>**3. Export Pipeline:** `export_>_arch-utils.sh`, `export_>_runepkg.sh`, `export_>_util_dvf.sh`, `export_>_echelon.sh`. | **Master Multicall Engine & Directional Sync Source:** Powers 50+ full-featured desktop applets, zero-heap PID 1 init floor, 8-state transactional FSM engine, and multi-format package database. Houses the automated `export_>_*` directional pipeline that syncs updated code downstream. |
| **Layer 2: Downstream Package Managers & Source Forges** | **`runepkg`**, **`util_dvf`**, **`pacfiend`** | **1. Debian:** `runepkg` (binary CLI) + **`runas`** (Debian Source Mana Fiend for CLFS builds).<br>**2. RPM:** `dvf` (manager) + **`util_dvf`** (RPM/CPIO builder).<br>**3. Arch:** `pacfiend` (ALPM manager) + **`crackpkg`** (Arch `makepkg` source builder). | **Indefinitely Separated Distro Package Managers & Toolchain Forges:** Independent distribution-specific package managers and source package build engines. Consumes Layer 0 (`arch-utils`) and Layer 1 (`omnivault`) via compatibility shims without dragging in unused distribution tools, fueling `omnivault`'s engine growth. |
| **Layer 3: Extended C++20 FFI Performance Engines** | **`omnivault`** / **`runepkg`** | `omniash` POSIX shell, `omni_nebula.cc` (multi-threaded streaming), SIMD `grep`, `omni_index.cc` (Patricia Trie), `omni_titan.cc` (supervisor), `omni_tui.cc`, parallel HTTP downloader (`libcurl` on host builds). | **High-Level Performance Weaved via C ABI:** High-level C++20 engines weaved back into Layer 1 (`omnivault`) and Layer 2 (`runepkg` / `runas`) across the flat `extern "C"` ABI bridge (`omni_bridge.h`). Provides multi-threading, SIMD pattern matching, parallel downloads, and Patricia Trie lookup while preserving pure C89 minimal mode (`WITH_CPP=0`). |
| **Layer 4: Dedicated Init System & Supervisor** | **`Echelon`** | Solarus zero-heap ANSI C89 PID 1 floor (`omni_solaris.c`) + Titan C++20 DAG supervisor (`omni_titan.cc`). | **The Apex Dedicated Init System:** Fully isolated, self-healing init system and daemon supervisor (`_install/sbin/init`), completely decoupled from package managers (`-DECHELON_STANDALONE_INIT`), growing independently into the ultimate system boot architecture. |

---

## Core Components (`util_dvf/`)

- **`util_dvf_config.c` / `.h`**: Cascading configuration parser strictly bound to `/etc/dvf/dvfconfig` and environment overrides (`DVF_CONFIG_PATH`), laying the groundwork for persistent reboot-resilient state registries.
- **`util_dvf_fsm.c` / `.h`**: Strict FSM transaction engine managing atomic lifecycle stages:
  - `STATE_IDLE`
  - `STATE_RESOLVING` (dependency graphing & RPM header acquisition)
  - `STATE_VERIFYING` (GPG signature & SHA256/MD5 checksum validation)
  - `STATE_TRANSACTION_PREP` (RPM database locking & payload staging)
  - `STATE_EXECUTING` (CPIO unpacking & atomic database updates)
  - `STATE_COMMITTED` / `STATE_ROLLED_BACK` / `STATE_CLEANUP`
- **`util_dvf_cli.c` / `.h`**: Interleaved command dispatcher with early `--verbose` / `-d` debug tracing parsed before any state transition occurs, supporting commands like `install`, `remove`, `update`, `search`, `--print-config`, and `--print-config-file`.
- **`util_dvf_auto.c` / `.h`**: Memory-mapped (`mmap`) binary autocompletion index (`dvf_autocomplete.bin`) delivering instant shell autocompletion.

---

## Build Instructions

Built with strict C89 security hardening (`-std=c89 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wformat=2 -Wundef -D_FORTIFY_SOURCE=2 -fstack-protector-strong -fPIE`):

```bash
make clean
make util_dvf
```

### Diagnostic Commands

- `util_dvf --print-config` — Display active path, RPM database, and repository settings.
- `util_dvf --print-config-file` — Show the absolute path to the configuration file in use.
