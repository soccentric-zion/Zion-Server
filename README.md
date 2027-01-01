# Zion-Server

Test orchestration and result server for AMD Kria KV260 and KR260 boards.

Zion-Server is a C++20 service for a Linux PC. It sends test runs to boards running `Zion-Client`, collects their results and logs over gRPC, stores them in PostgreSQL, and serves `Zion-Dashboard` through a REST API. It is for engineers who validate Zion boards.

## Features

- Start, pause, resume and cancel runs on a connected board
- Live results, run events and log tail as server-sent events (SSE)
- Schedules in cron format (UTC), test configurations and templates
- Thresholds, baselines, run comparison, reports and export
- Alert rules, notifications, data retention and database backup
- Sign-in for users, and API tokens for scripts
- Optional TLS and client certificates for board connections
- Compose file that starts the server, dashboard and database together

## Status

[docs/deploy.md](docs/deploy.md) records that the steps on the PC were run with a real Zion-Client on the same PC. They **have not been tried with a physical KV260 or KR260**.

Known gaps:

- Email notifications are written to the log, not sent.
- There is no metrics endpoint; `ZION_METRICS_LISTEN` has no effect.
- There is no board update (OTA) function. Use Zion-HQ or Zion-OS for that.
- `scripts/generate_protos.sh` and `scripts/run_dev.sh` have syntax errors. The build does not need them.

## Quick start

You need:

- A Linux PC (x86-64) with Docker usable without `sudo`, GNU Make and Git
- Docker Compose 2.17 or later
- `Zion-HAL` and `Zion-Dashboard` next to this repository

```bash
git clone https://github.com/soccentric-zion/Zion-HAL.git
git clone https://github.com/soccentric-zion/Zion-Dashboard.git
git clone https://github.com/soccentric-zion/Zion-Server.git
cd Zion-Server/deploy
cp .env.example .env
```

Edit `.env` and set:

- `ZION_DB_PASSWORD`: your own database password
- `ZION_ADMIN_PASSWORD`: password of the first account, at least 8 characters
- `ZION_PUBLIC_HOST`: name or IP address of this PC, as other PCs reach it

```bash
docker compose up -d --build
```

Open `http://<host>:3010` and sign in as `admin`. `ZION_ADMIN_PASSWORD` is used on the first start only; change the password later in the dashboard.

Then point `Zion-Client` on the board at port 50051 of this PC. [docs/deploy.md](docs/deploy.md) has the full steps.

## Interfaces

| Port | Protocol | Used by |
|---|---|---|
| 3010 | HTTP | Browser (Zion-Dashboard container) |
| 8080 | HTTP (REST and SSE) | Dashboard, scripts |
| 50051 | gRPC, TLS optional | Zion-Client |

REST paths start with `/api/v1`. All need a bearer token except `health`, `openapi.json` and `auth/login`. A sign-in lasts 12 hours; API tokens do not expire, so delete those you no longer use.

```bash
curl http://localhost:8080/api/v1/health
```

[docs/api-contract.md](docs/api-contract.md) describes every request. The gRPC service is `ClientService.Connect`, a two-way stream; its messages are in `Zion-HAL/protos`.

## Configuration

The Compose file sets the values below from `deploy/.env` or uses its own. To run the server another way, see [.env.example](.env.example).

| Variable | Meaning |
|---|---|
| `ZION_DB_*` | Database host, port, name, user and password |
| `ZION_ADMIN_PASSWORD` | Creates the `admin` account on the first start |
| `ZION_GRPC_LISTEN`, `ZION_HTTP_LISTEN` | Listen addresses (`0.0.0.0:50051`, `0.0.0.0:8080`) |
| `ZION_CORS_ORIGINS` | Web addresses that may call the API (default `http://localhost:3010`) |
| `ZION_REGISTRY_PATH` | Test module list from Zion-HAL. The server does not start without it |
| `ZION_GRPC_TLS_CERT`, `ZION_GRPC_TLS_KEY` | Server certificate and key for gRPC |
| `ZION_GRPC_TLS_CA` | CA for board certificates. When set, a board must present one |
| `ZION_LOG_LEVEL` | Log detail (`info`) |

**Security:** by default REST and gRPC are not encrypted, and without client certificates any machine that reaches port 50051 can connect as a board. Use a trusted network, or set up certificates as described in [docs/deploy.md](docs/deploy.md). The server refuses to start if only part of the TLS settings is given.

### Database

The schema is in `migrations/`, 15 SQL files applied in name order at start and recorded in `schema_migrations`. Add a new numbered file for a change; do not edit an applied one.

## Commands

| Command | What it does |
|---|---|
| `make setup` | Check Docker, add missing plugins, clone `Zion-HAL` if it is absent |
| `make build` | Build the server and its tests (same as `make`) |
| `make test` | Build, then run the tests against a temporary PostgreSQL |
| `make docker-image-server` | Build the container image only |
| `make docker-shell-server` | Open a shell in the build container |
| `make docker-clean-server` | Remove the server build from inside the container |
| `make clean` | Remove `build/` |
| `make help` | List all targets |

The Makefile also holds targets that work on the sibling `../Zion-Client` checkout, not on this repository: `docker-build`, `docker-test`, `docker-configure`, `docker-clean`, `docker-shell`, `format`, `cppcheck`, `lint`, `doc`, `list`, `deploy*` and `run-*`. `make ci` runs the setup, `docker-build`, `docker-test` and `lint` stages, so it does not build or test the server. Use `make build` and `make test` for that.

## Testing

`make test` starts a temporary PostgreSQL container and runs the unit and integration suites. Integration tests are skipped when no test database is given, which happens only if you run the test programs by hand.

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Server: gRPC, REST, orchestration, repositories, database |
| `migrations/` | PostgreSQL schema |
| `deploy/` | Compose file and settings for a PC |
| `tests/`, `test/` | Unit and integration tests, configuration test |
| `docker/` | Container files; `Dockerfile.server` is used for build and deployment |
| `cmake/`, `scripts/` | Build and development helpers |
| `etc/`, `cmd/`, `internal/` | Older code and configuration, not part of the server binary |
| `docs/` | Deployment, API and overview |

## How it fits

![How Zion-Server fits in](docs/diagrams/system.drawio.svg)

Boards running Zion-Client connect to it over gRPC, and Zion-Dashboard uses its REST API. It generates code from `protos/` in Zion-HAL.

## Documentation

- [Deployment on a PC](docs/deploy.md)
- [REST API](docs/api-contract.md)
- [Overview](docs/overview.md)
- [Getting started](docs/getting-started.md)
- [Changelog](CHANGELOG.md)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Report security problems as described in [SECURITY.md](SECURITY.md), not in a public issue.

## License

Dual licensed: AGPL-3.0-only ([LICENSE](LICENSE)) or a [proprietary license](LICENSE-PROPRIETARY.md). Third-party code keeps its own license.
