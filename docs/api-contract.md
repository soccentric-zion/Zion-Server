# Login and live results

What a REST client (the Dashboard) needs. Base path: `/api/v1`. All bodies are
JSON; errors are `{"error": "<text>"}`.

## Login

The first start creates the user `admin` with the password in
`ZION_ADMIN_PASSWORD` (at least 8 characters). The server does not start on a
database without users when that variable is missing.

`POST /auth/login`

```json
{"username": "admin", "password": "..."}
```

200:

```json
{"token": "<64 hex characters>", "expires_at": "2026-12-26 09:00:00+00",
 "user_id": "<uuid>", "username": "admin"}
```

401: wrong user name or password.

### Sending the token

- Every request: header `Authorization: Bearer <token>`.
- `EventSource` and plain links cannot set headers, so these GET paths also
  take `?access_token=<token>`: `/runs/{id}/stream`, `/runs/{id}/logs/tail`,
  `/runs/{id}/export`, `/runs/{id}/report`.
- No cookies are used; `credentials: "include"` is not needed.

Without a valid token every path answers 401, except `/health`,
`/openapi.json`, `/auth/login` and CORS preflight (`OPTIONS`). A login token
lasts 12 hours. After a 401, show the login page.

| Request | Body | Answer |
|---|---|---|
| `GET /auth/me` | | `{"user_id", "username"}` |
| `POST /auth/logout` | | `{"ok": true}`; the token stops working |
| `PATCH /auth/password` | `{"current_password", "new_password"}` | `{"ok": true}`; other logins are ended. 403: wrong current password, 422: new one under 8 characters |
| `POST /auth/tokens` | `{"label"}` | `{"token", "id", "label"}`; does not expire |
| `GET /auth/tokens` | | `{"tokens": [{"id", "label"}]}` |
| `DELETE /auth/tokens/{id}` | | `{"ok": true}` |

## Live results

`GET /runs/{id}/stream?access_token=<token>` is a Server-Sent Events stream.
It replaces `/runs/{id}/events`. Every message is unnamed (use
`EventSource.onmessage`) and its data is one JSON object with a `type`.

| `type` | Fields | When |
|---|---|---|
| `run.start` | `run`, `modules` (module ids) | first message; again whenever the run's status changes before it ends (paused, running) |
| `result` | the fields of one result, as in `GET /runs/{id}/results` | once for each result |
| `run.complete` | `run`, `total` (number of results) | the run ended: `run.status` is `completed`, `failed` or `cancelled` |

`run` is the same object as `GET /runs/{id}`.

```
data: {"type":"run.start","run":{"id":"...","status":"running",...},"modules":["cpu","gpio"]}

data: {"type":"result","id":"...","module_id":"gpio","test_id":"...","status":"PASS",...}

data: {"type":"run.complete","run":{"id":"...","status":"completed",...},"total":22}
```

On every connect the stream first sends `run.start`, then the results stored so
far (oldest first), then `run.complete` if the run has ended. A result may
arrive twice, so keep one per `id`. The stream stays open (comment lines every
15 s): close it after `run.complete`. An unknown run answers 404.

## Live logs

`GET /runs/{id}/logs/tail?access_token=<token>` sends named events
`connected` and `log` (data: one log entry, as in `GET /logs`).

## Server version

`GET /health` → `{"status": "ok", "version": "0.1.0"}`, without login.

## Schedules

`POST /schedules` takes `template_id` and either `run_at` (one time, ISO 8601)
or `cron_expression` (five fields, UTC). A bad request answers 422. A due
schedule runs its template once; if no board is connected a failed run says so.

## Alert rules

`GET /alerts` → `{"rules": [rule], "total"}`; `POST /alerts`, and
`GET`, `PUT`, `DELETE /alerts/{id}`. A rule:

```json
{"id": "...", "module_id": "cpu", "field_path": "metrics.temp_c",
 "operator": ">", "threshold": 80, "severity": "warning", "enabled": true}
```

`field_path` names a number in a result's `metrics` or `monitoring`; `operator`
is `>` `<` `>=` `<=` `==`; `severity` is `info`, `warning` or `critical`. A
result that meets a rule raises one notification of kind `alert.raised` per
rule and run, shown by `GET /notifications`.

## Result order

`GET /runs/{id}/results` lists the oldest first; with `order=desc`, the newest
first. `limit` and `offset` count in that order.

## Retention

`GET`/`PUT /settings/retention`: `retention_days` and `max_run_results`, 0 meaning
no limit. A daily clean-up deletes runs that ended before that many days ago and
the oldest results of runs that hold more than the limit. Baselines and
unfinished runs are kept.
