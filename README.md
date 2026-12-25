# Zion-Server

To run the server and dashboard and connect boards, follow [Setting up validation](docs/deploy.md).

## Project Summary

Migration behavior and API authentication should be checked together because a passing compile does not establish a usable database-backed service.

The source organization shows the intended service boundaries, while the test preset and CI configuration provide the executable checks. Runtime claims still depend on PostgreSQL, secrets, generated protobuf code, and a compatible Client or Dashboard.

Zion-Server is the central local orchestration and data-collection backend for the Zion IV&V system. It is a C++ service built with CMake and vcpkg-oriented dependencies, with Docker/dev-container support, configuration and logging internals, PostgreSQL migrations, gRPC service implementations, REST controllers, repositories, orchestration services, and module registry code. The architecture has two ingress paths: a HalService gRPC endpoint for embedded Zion-Client devices and a `/api/v1` HTTP API for the dashboard and external tooling. The source tree names services for clients, HAL, runs, schedules, logs, authentication, OTA, alerts, notifications, settings, backup, and health, while migrations cover users/targets, runs/results/logs, OTA, audit, notifications, alerts, settings, and result fields. Configuration uses environment variables and/or `etc/zion/server.toml`, with listen addresses, PostgreSQL settings, admin password, registry path, OTA storage, and log level. Docker Compose is the recommended development path; native CMake presets cover debug, release, test, and ASan builds. The repository also contains CI workflows and scripts for protobuf generation, and development startup. Existing status notes distinguish an initial skeleton from later database, ingestion, gRPC, and orchestration steps, so this README does not infer production readiness from header breadth. The table records implementation surfaces and named commands while keeping live database, authentication, device streaming, REST, OTA, and SSE checks manual.

## Feature Status

| # | Name / Description | Implemented? | Test Coverage? | Manual Test |
|---:|---|---|---|---|
| 1 | CMake presets and native build | Implemented | CI/build commands documented; not run | [ ] Manual verification required |
| 2 | Docker Compose development environment | Implemented | Docker workflow not verified | [ ] Manual verification required |
| 3 | TOML/environment configuration | Implemented | `config-test` documented | [ ] Manual verification required |
| 4 | Structured logging | Implemented | Dedicated coverage unknown | [ ] Manual verification required |
| 5 | PostgreSQL client and startup migrations | Implemented | Migration/test breadth unknown | [ ] Manual verification required |
| 6 | gRPC client and HAL services | Implemented | Integration status unknown | [ ] Manual verification required |
| 7 | REST API controllers and auth | Implemented | Test target exists; endpoint breadth unknown | [ ] Manual verification required |
| 8 | Run/result/log repositories | Implemented | Repository tests not confirmed | [ ] Manual verification required |
| 9 | Scheduling and run orchestration | Partial | Coverage unknown | [ ] Manual verification required |
| 11 | SSE live log tails and notifications | Partial | Coverage unknown | [ ] Manual verification required |
| 12 | Module registry and target heartbeat | Implemented | Integration status unknown | [ ] Manual verification required |
| 13 | CI, Docker, and protobuf scripts | Implemented | CI not executed in this scan | [ ] Manual verification required |

## Tests and Commands

```bash
# The build is Docker-based — the default and only build path:
make build          # docker-build-server (x86 production)
make test           # ctest (unit label) inside the Docker build container
```

For a full local stack, use `docker/setup.sh` and the documented Compose files. Protect secrets in `.env`.

## Limitations

No PostgreSQL stack, authenticated API, dashboard client, embedded stream, OTA artifact, SSE tail, or production deployment was manually verified. Status notes in `req.md`, `AUDIT.md`, and related documents may identify additional gaps.

## Detailed Reference

The retained server guide below contains the repository's extended architecture, setup, API, configuration, and runtime notes.
# Zion Server The **Zion Server** is the central orchestration and data-collection backend for the Zion IV&V (Independent Validation & Verification) tool suite. It exposes: - A **gRPC service** (`acadia.stream.ClientService`) on which the board's Client receives runs and returns results and logs.
- A **REST/HTTP API** (`/api/v1`) for the Web UI and external tooling.
- A **PostgreSQL** backend with versioned migrations.
- **Prometheus metrics** (optional). --- ## 🚀 Quick Start (Docker — Recommended) **The easiest and most reliable way** to get started on any machine: ```bash
cd docker
./setup.sh
``` This will:
1. Check Docker prerequisites
2. Create `.env` from `.env.example`
3. Build the Docker image for your platform (auto-detected)
4. Start PostgreSQL and dev environment
5. You're ready to build! Then enter the container and build:
```bash
docker exec -it zion-dev bash
make build          # Docker x86 build
``` ### Alternative: VS Code Dev Container Open this project in VS Code and:
1. Install the "Dev Containers" extension
2. Press `F1` → "Dev Containers: Reopen in Container"
3. Wait for build (first time takes ~10 min) Everything is configured automatically! See [docker/README.md](docker/README.md) for detailed Docker documentation. --- ## Architecture Overview ```
Zion-Client (board) ──gRPC (port 50051)──► ClientServiceImpl │
Web UI/ REST clients ──HTTP (port 8080)──► Drogon REST API │ ┌──────────┴──────────┐ │ Service Layer │ │ RunService │ │ LogService │ │ AuthService │ │ OtaService ... │ └──────────┬──────────┘ │ ┌──────────┴──────────┐ │ Repository Layer │ │ (Drogon ORM/ PG) │ └──────────┬──────────┘ │ PostgreSQL 15+
``` --- ## Prerequisites (Native Build) **Note:** Using Docker (see Quick Start above) avoids all manual dependency installation. For native builds without Docker: | Tool | Version |
|------|---------|
| CMake | 3.22+ |
| vcpkg | latest |
| C++ compiler | GCC 12+ or Clang 16+ |
| PostgreSQL | 15+ |
| protoc + grpc_cpp_plugin | matching vcpkg grpc version | Set `VCPKG_ROOT` in your environment before building. --- ## Quick Start (Local Dev) ```bash
cp .env.example .env
# Edit .env — at minimum set ZION_DB_* and ZION_ADMIN_PASSWORD # Start Postgres
docker compose -f docker/docker-compose.yml up postgres -d # Build and run (loads .env automatically)
./scripts/run_dev.sh
``` Or with Docker Compose (full stack): ```bash
docker compose -f docker/docker-compose.yml up --build
``` --- ## Building ```bash
# Debug (default dev preset)
cmake --build build/debug # Release
make docker-build-server   # Docker (production profile)
cmake --build build/release # Run tests
make test           # Docker ctest
cmake --build build/test
ctest --test-dir build/test --output-on-failure # ASan
# asan preset runs inside the Docker build container
cmake --build build/asan
``` --- ## Configuration All configuration is via environment variables. See `.env.example` for the full list. | Variable | Default | Description |
|----------|---------|-------------|
| `ZION_GRPC_LISTEN` | `0.0.0.0:50051` | gRPC bind address |
| `ZION_GRPC_TLS_CERT` | *(empty: plaintext)* | PEM certificate file for TLS to the boards |
| `ZION_GRPC_TLS_KEY` | *(empty)* | PEM private key file for that certificate |
| `ZION_GRPC_TLS_CA` | *(empty)* | PEM CA file; if set, a board must show a certificate it signed |
| `ZION_HTTP_LISTEN` | `0.0.0.0:8080` | HTTP bind address |
| `ZION_DB_HOST` | `localhost` | PostgreSQL host |
| `ZION_DB_NAME` | `zion` | Database name |
| `ZION_DB_USER` | `zion` | DB username |
| `ZION_DB_PASSWORD` | *(required)* | DB password |
| `ZION_ADMIN_PASSWORD` | *(needed on the first start)* | Password of the `admin` account |
| `ZION_ADMIN_PASSWORD` | *(required on first start, ≥8 chars)* | Password of the `admin` account, created when the database has no users |
| `ZION_REGISTRY_PATH` | the `share/zion/modules.yaml` shipped with the server | Module list; the server does not start without it |
| `ZION_LOG_LEVEL` | `info` | Log level (trace/debug/info/warn/error) | --- ## Module Registry Modules are declared in a YAML file (path set by `ZION_REGISTRY_PATH`): ```yaml
modules: - id: "com.example.temperature" name: "Temperature Monitor" description: "Reads temperature from sensor A" version: "1.2.0" result_type_url: "type.googleapis.com/zion.TempResult" config_type_url: "type.googleapis.com/zion.TempConfig" modes: ["single_shot", "monitoring"]
``` --- ## Database Migrations SQL migration files live in `migrations/`. They are applied automatically at startup in alphabetical order. Migrations are idempotent (tracked in `schema_migrations`). To add a new migration, create `migrations/NNNN_description.sql`. --- ## API Every path except `/api/v1/health`, `/api/v1/openapi.json` and `/api/v1/auth/login` needs `Authorization: Bearer <token>`. See [docs/api-contract.md](docs/api-contract.md).

### Key endpoints | Method | Path | Description |
|--------|------|-------------|
| GET | `/api/v1/health` | Health check |
| POST | `/api/v1/auth/login` | Login → token |
| POST | `/api/v1/auth/tokens` | Create API token |
| GET | `/api/v1/modules` | List test modules |
| POST | `/api/v1/runs` | Start a test run |
| GET | `/api/v1/runs/{id}` | Get run details |
| GET | `/api/v1/runs/{id}/logs` | List run logs |
| GET | `/api/v1/runs/{id}/logs/tail` | SSE live log tail |
| GET | `/api/v1/target` | Get board info |
| POST | `/api/v1/target/heartbeat` | Board heartbeat |
|----------|-----------|
| gRPC sync API for unary, streaming wait-loop | Simpler than async CQ for initial impl; async CQ adds complexity without benefit at this scale |
| Drogon for REST | Built-in PG ORM, async, WebSocket, SSE, session management |
| argon2id for passwords | OWASP recommended |
| SHA-256 for API tokens | Tokens are long random strings; SHA-256 is fast and sufficient |
| 1-minute minimum cron resolution | Full cron parser adds a dependency; document the limitation |
| Single `board` row (unique partial index) | The system targets exactly one physical test board |
| Migrations at startup | Ensures schema is always up to date; no separate migration tool needed |
| vcpkg manifest mode | Reproducible dependency pinning per repo | ## Build ```sh
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j$(nproc)
``` Binary: `build/zion-server` ## Run (dev) ```sh
./build/zion-server --config etc/zion/server.toml --log-level debug
``` Without a config file the binary starts with compiled-in defaults. ## Test ```sh
cmake --build build --target config-test
ctest --test-dir build --output-on-failure
``` ## Config Default path: `/etc/zion/server.toml`. See `etc/zion/server.toml` for all keys and defaults. CLI flags override file values: | Flag | Default |
|------|---------|
| `--config PATH` | `/etc/zion/server.toml` |
| `--log-level LEVEL` | `info` | ## Implementation Status | Step | Status |
|------|--------|
| 1 · Skeleton + config + logger | ✓ done |
| 2 · DB layer + migrations | — |
| 3 · DB CRUD (runs + batches) | — |
| 4 · Ingest queue + result writer | — |
| 5 · gRPC bidi server | — |
| … | — |

## License

Dual licensed.

- **AGPL-3.0-only:** free for personal use, education, research and prototyping. You can also ship it if you publish your source as the [AGPL](LICENSE) requires.
- **Production license:** for products that keep their source closed, contact info@soccentric.com.

Third-party code in this repository keeps its own license.
