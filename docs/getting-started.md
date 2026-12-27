# Getting started with Zion-Server

## Prerequisites

- Docker with the Compose plugin (2.17 or newer) and Make.
- Zion-HAL and Zion-Dashboard checked out next to this repository.

## Build

```bash
make build   # x86 server in Docker
```

## Run

Follow [Setting up validation](deploy.md).

## Test

```bash
make test   # unit tests in Docker
```

## Troubleshooting

- The dashboard and REST API are plain HTTP; do not expose them to the internet (see [deploy.md](deploy.md)).
