# Setting up validation

One Linux PC runs the server and the dashboard. Each board runs Zion-Client,
which connects to the PC. Developers may also call a board directly with the
Python SDK.

```
browser ──3010──> dashboard          SDK ──50052──> board (Zion-Client)
browser ──8080──> server <──50051── board (Zion-Client)
```

> The PC steps were run with a real Zion-Client on the same PC. The board steps
> have not been tried on a physical KV260 or KR260; note anything that differs.

## 1. The PC

Needs Docker with the Compose plugin (2.17 or newer) and, for the first build,
an internet connection.

Clone the three repositories next to each other:

```bash
git clone <url>/Zion-Server
git clone <url>/Zion-HAL
git clone <url>/Zion-Dashboard
cd Zion-Server/deploy
cp .env.example .env
```

Fill in `.env`:

| Variable | Value |
|---|---|
| `ZION_DB_PASSWORD` | any long random text; keep it, the database is made with it |
| `ZION_ADMIN_PASSWORD` | at least 8 characters; used on the first start only |
| `ZION_PUBLIC_HOST` | the name or IP address by which other PCs and the boards reach this PC |

```bash
docker compose up -d --build
docker compose logs server
```

The log ends with the server listening; a missing setting stops it with a line
saying which. Open `http://<ZION_PUBLIC_HOST>:3010` and log in as `admin`.

Open these ports of the PC to your lab network only: 3010, 8080 and 50051. The
dashboard and the REST API are plain HTTP, so passwords cross the network
unencrypted. Do not expose them to the internet.

## 2. TLS between the boards and the PC

**Without client certificates, any machine that reaches port 50051 can connect
as a board** and send results. There is no other check of who a board is. Use
certificates for both sides unless every machine on the network is trusted.

In `Zion-Server/deploy/certs`, with the address the boards will use in place of
`10.0.0.5` (for a name, write `DNS:name` instead of `IP:...`):

```bash
# Your own certificate authority. Keep ca.key somewhere safe.
openssl req -x509 -newkey rsa:2048 -nodes -days 3650 -subj "/CN=zion-ca" \
    -keyout ca.key -out ca.crt

# The server.
openssl req -newkey rsa:2048 -nodes -subj "/CN=zion-server" \
    -keyout server.key -out server.csr
echo "subjectAltName=IP:10.0.0.5" > server.ext
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
    -days 825 -extfile server.ext -out server.crt

# One per board.
openssl req -newkey rsa:2048 -nodes -subj "/CN=board-1" \
    -keyout board-1.key -out board-1.csr
openssl x509 -req -in board-1.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
    -days 825 -out board-1.crt

# The server runs as user 10001 and must read its key.
sudo chown 10001 server.key
```

In `.env`, then `docker compose up -d`:

```
ZION_GRPC_TLS_CERT=/etc/zion/certs/server.crt
ZION_GRPC_TLS_KEY=/etc/zion/certs/server.key
ZION_GRPC_TLS_CA=/etc/zion/certs/ca.crt
```

Move `ca.key` out of this folder to a safe place. The log then says `ClientService, TLS`. A certificate that is taken away from a
board stays valid until it expires: there is no revocation list.

## 3. The board

Zion-Client is in the IV&V image only, `zion-image-ivv`. That is a developer
image (login `zion`, password `zion`, SSH on): keep such boards on the lab
network.

Build and flash, in Zion-OS (use `kr260` for a KR260, and check the card's name
with `lsblk` first: it is erased):

```bash
make image kv260 IMAGE_TARGET=zion-image-ivv
sudo make flash kv260 FLASH_IMAGE=zion-image-ivv DEVICE=/dev/sdX
```

Start the board on the network, log in over SSH as `zion`, change the password
with `passwd`, and write `/pst/zion/client.conf`:

```toml
server_address = "10.0.0.5"
```

With TLS, copy `ca.crt`, `board-1.crt` and `board-1.key` to `/pst/zion` and add:

```toml
tls_ca   = "/pst/zion/ca.crt"
tls_cert = "/pst/zion/board-1.crt"
tls_key  = "/pst/zion/board-1.key"
```

`chmod 600 /pst/zion/board-1.key`, then `sudo systemctl restart zion-client`.
These files survive image updates. The board's clock must be right, or the
certificates are refused.

`journalctl -u zion-client -f` shows `connected to 10.0.0.5:50051`, and the
dashboard shows the board as online.

## 4. A first run

In the dashboard, choose modules and tests, start the run and watch the results
arrive. A test whose hardware is not fitted or not wired reports a failure or an
error: read its message before counting it against the board.

## 5. Python SDK

The SDK talks to the board, not to the server, and its results are not stored.
Port 50052 is unencrypted and has no login.

```bash
pip install -e Zion-PySDK/zion-sdk
python Zion-PySDK/zion-sdk/examples/01_connect_and_discover.py <board address>:50052
```

## Looking after the PC

| Task | How |
|---|---|
| Update | `git pull` in the three folders, then `docker compose up -d --build` |
| Back up the database | `docker compose exec postgres pg_dump -U zion zion > zion.sql` |
| Stop | `docker compose down` (data is kept; `down -v` deletes it) |
| How long runs are kept | dashboard, Settings, Data and retention |

## When something is wrong

| What you see | What to do |
|---|---|
| The server restarts over and over | `docker compose logs server` says why |
| Login fails after changing `.env` | The admin password is read on the first start only |
| The page opens but shows the server as offline | `ZION_PUBLIC_HOST` must be the address typed in the browser; port 8080 must be open |
| The board never comes online | Check `server_address`, port 50051, and on the board `journalctl -u zion-client` |
| TLS handshake errors | The address in the server certificate must be the one in `server_address` |
