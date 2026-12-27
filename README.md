# Zion-Server

## Overview

Zion-Server is the local orchestration and data collection backend of the Zion validation system, a C++ service with PostgreSQL storage. It offers a gRPC endpoint for devices and an HTTP API under `/api/v1`, and runs in Docker on a Linux PC.

## How it fits

![How Zion-Server fits in](docs/diagrams/system.drawio.svg)

Boards running Zion-Client connect to it over gRPC, and Zion-Dashboard uses its REST API. It generates code from `protos/` in Zion-HAL.

## Getting started

See [Getting started](docs/getting-started.md).

Background and reference: [docs/overview.md](docs/overview.md).

## License

Dual licensed: AGPL-3.0-only (see [LICENSE](LICENSE)), or a production license for closed-source products (contact info@soccentric.com). Third-party code keeps its own license.
