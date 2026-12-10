# Local session broker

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

The five HTTP operations are JSON POSTs to `/sessions`, `/pair`, `/send`,
`/receive` and `/ack`. The example client opens a new loopback connection per
operation. Default limits are two minutes to pair, one hour per session, 32
sessions, 256 distinct message IDs per session and 64 KiB per payload.
Acknowledgement releases queued payload data. The broker retains the message ID
and digest until session expiry so a retry can still be recognised.

Run `python3 test_broker.py` for the transport contract. For a worked example
with source revision checks, a deliberately dropped acknowledgement and a
640 px redraw, see the [four-box Checkout trial](../rexx-diagram/README.md#local-two-client-checkout-trial).
