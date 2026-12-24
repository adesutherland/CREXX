# Session broker

Two clients can pair, send each other JSON messages and reconnect to collect
unacknowledged deliveries. Each application chooses its own message kinds and
payloads. The broker runs on IPv4 loopback with Python's standard library.
Session and message state live in the broker process for the life of the session.

## Try it

From this directory, start the broker in a terminal. Choose a fresh ready-file
path in a private directory. The file contains the loopback URL and the
credential that authorises session creation.

```sh
work=$(mktemp -d)
python3 broker.py --port 0 --ready-file "$work/ready.json"
```

In the source client, read that file and create a session. Give the other
participant only the URL and the single-use pairing code.

```python
import json
from pathlib import Path
from broker_client import BrokerClient

ready = json.loads(Path(ready_file).read_text())
owner = BrokerClient(ready["url"], ready["creator"]).create()
source = BrokerClient(ready["url"], owner["token"])
session = owner["session"]
source.send(session, "greeting-1", "example.text.v1", {"text": "Hello"})
```

In the second client, exchange the code for its own session credential.
The recipient can resume with the same URL, session and token in a new process.

```python
from broker_client import BrokerClient

joined = BrokerClient(url).pair(code)
peer = BrokerClient(url, joined["token"])
session = joined["session"]
message = peer.receive(session)["message"]
print(message["payload"]["text"])
peer.ack(session, message["id"])
```

## Delivery contract

- A recipient sees the oldest outstanding message from its peer. An empty inbox
  returns `{"message": null}`. A disconnect before acknowledgement makes that
  same delivery available on reconnect.
- A sender chooses a stable message ID for each operation. Repeating an
  identical send is safe before or after acknowledgement. Reusing the ID with
  a different kind or payload fails. An acknowledgement can also be repeated.
- Receipt of a message and acceptance of an application change are separate.
  A recipient that changes external state must record its result and recognise
  redelivery. It can return the application result as a message with its own
  stable ID. The checkout, editor credentials and acceptance rules belong to
  the clients.
- Pairing codes expire after a short interval. The two member credentials
  apply only to their session. Stopping the broker discards the sessions.
  Local clients must protect their credential files and remove them after use.

The participant operations are JSON POSTs to `/pair`, `/send`, `/receive` and
`/ack`. Issuers create sessions through the private `/sessions` endpoint and
close them with the owner token through private `/close`. The example client
opens a new connection per operation. The loopback defaults are two minutes to
pair, one hour per session, 32
sessions, 256 distinct message IDs per session and 64 KiB per payload.
Acknowledgement releases queued payload data. The broker retains the message ID
and digest until session expiry so a retry can still be recognised.

Run `python3 test_broker.py` for the transport contract. For a worked example
with source revision checks, a deliberately dropped acknowledgement and a
640 px redraw, see the [four-box Checkout trial](../rexx-diagram/README.md#local-two-client-checkout-trial).

## Starting a channel from the Mac

From this package directory, start a source session and keep its state in a
dedicated private directory. The installed `board-broker-issuer` uses the
operator's Google Cloud identity over IAP to reach the Hub. The CLI also accepts
an explicit issuer executable or a loopback broker's ready file for local use.

```sh
python3 session.py start --state "$HOME/.crexx-demo-channel"
python3 session.py code --state "$HOME/.crexx-demo-channel" | pbcopy
python3 session.py info --state "$HOME/.crexx-demo-channel"
```

Use `connection.json` in that directory with `BrokerClient`. A session has
two participants. A sender assigns a stable ID and a versioned message kind,
for example `annotation.add.v1`, and supplies any JSON payload. The receiver
dispatches on the kind and acknowledges the message after recording its
effect. A response can carry the request ID so the sender can distinguish
delivery from application acceptance. The Checkout adapter uses
`diagram.scene.v1`, `diagram.edit.v1` and `diagram.result.v1` in this way.
Clients can introduce another kind without deploying a broker change. Both
ends must understand the meaning of a new kind.

Finish with `python3 session.py close --state "$HOME/.crexx-demo-channel"`.
Closing releases the slot and expires the member tokens. The service stays up.
Use the [Checkout launcher](../rexx-diagram/README.md#hosted-miro-round-trip)
to start a diagram demo with its scene already queued.

## Hosted HTTPS service

From the broker directory, stage the hosted panel with its shared board module.
The London Hub runs the broker as a boot-enabled systemd service with a
64 MiB memory limit. Its existing tunnel forwards the app and participant
requests. The service uses these broker settings:

```sh
miro=../rexx-diagram/examples/miro
mkdir -p "$release/app"
cp "$miro/hosted/index.html" "$miro/hosted/panel.html" \
   "$miro/hosted/session.mjs" "$miro/board.mjs" "$release/app/"
python3 broker.py --port 8766 --ready-file "$runtime/ready.json" \
  --public-origin https://board-pilot.sutherlandonline.org \
  --app-dir "$release/app" --pair-ttl 3600 --session-ttl 28800 \
  --max-sessions 2 --max-messages 48 --max-payload 16384
```

The private ready file keeps `url` and `creator` and adds `public_url`
(the public origin plus `/api`) and `app_url` (the public origin plus `/app/`).
Create the session privately through the loopback `url`. Give the local source
client its member token, session and `public_url`, and give the Miro participant
only the single-use pairing code. Keep the ready file and creator credential
off the public route. The open invitation can be consumed once in the first
hour. Paired sessions expire eight hours from issuance, or earlier if closed.
The private creation response reports both deadlines in UTC. An unpaired
session is reclaimed when the invitation expires. A remote source uses the
ordinary client API.

```python
source = BrokerClient("https://board-pilot.sutherlandonline.org/api", source_token)
source.send(session, "scene-1", "example.scene.v1", scene)
```

HTTPS connections verify the certificate chain and hostname using Python's
default trust configuration. The client connects directly, sends the matching
`Origin`, and follows no redirects, including redirects to HTTP. `/api/sessions`
is unavailable; remote clients cannot create sessions even with a creator token.

Configure the owning tunnel or reverse proxy to forward only the paths in this
table. The broker enforces the listed HTTP methods:

| Public request | Loopback upstream |
| --- | --- |
| `GET`/`HEAD /app/` or `/app/index.html`, `/app/panel.html`, `/app/board.mjs`, `/app/session.mjs` | Same method and path to the ready file's `url` |
| `POST /api/pair`, `/api/send`, `/api/receive`, `/api/ack` | Same method and path to the ready file's `url` |
| Every other path | Reject at the public edge |

Cloudflared's path filters can own this routing; the broker rejects unsupported
methods, so the pilot needs no additional gateway for method filtering.

Terminate TLS for the configured authority. **The proxy MUST preserve the public
Host, setting the upstream `Host` to that configured public authority** (for this
example, `board-pilot.sutherlandonline.org`), and preserve the browser's `Origin`. Do not strip the
`/api` or `/app` prefix. Do not rewrite `Host` to `127.0.0.1:<port>`, and do not
let a caller choose a different upstream Host. The broker's private routes use
that loopback Host for provisioning: rewriting public requests to it would
destroy the private/public boundary. `Forwarded` and `X-Forwarded-*` never grant
trust. A public POST requires exactly the configured HTTPS `Origin`; foreign,
missing or duplicate origins fail. Same-origin browser calls need no CORS or
preflight support. Miro may load the static iframe through a cross-site
navigation.

Miro appends launch parameters to the iframe URL. Static GET and HEAD use
only the allowlisted path to select the bytes. The public POST routes still
require the exact participant endpoint.

The broker independently enforces the public route allowlist. It preloads only
the four named regular assets, at most 512 KiB each, and serves no directory,
scene file, source file or credential file. Static requests cannot resolve
filesystem paths; changing app assets requires restarting the service. The
existing request, connection, payload, message and session limits still apply.
Responses are not cached and request logs contain no credentials or messages.
The tunnel owns public TLS, access/rate controls and its own log configuration.
This service has no durable storage or account lifecycle.

Web Hosting and Outreach owns the service and its retained Cloudflare route.
The broker runs under a 64 MiB memory limit. Ending a demo closes only its
session. A process restart discards existing sessions; create a new session
and publish its scene again. The service keeps no drawing data on disk.

`python3 test_broker.py` includes the local/public route and origin contracts,
asset boundaries, HTTPS client settings and rejection of redirects. When
`openssl` is present it also creates an ephemeral test certificate to exercise
verified TLS, untrusted certificates and hostname mismatch; all certificate
material is removed with the test directory.
