"""Small synchronous JSON client for the loopback or HTTPS session broker.

Construct a client with the ready file's creator credential to create a session.
Construct another client with each returned session token to exchange messages.
Creating or pairing returns credentials and does not change ``client.token``.
Every call opens one direct connection; proxies, redirects and automatic retries
are deliberately absent. Receive is a nonblocking poll.
"""

import http.client
import json
import math
import ssl
from urllib.parse import urlsplit

from broker_urls import https_origin


MAX_RESPONSE_BYTES = 2 * 1024 * 1024


class BrokerError(Exception):
    """Protocol or transport failure; status is zero for a local failure."""

    def __init__(self, status, code, message):
        super().__init__(message)
        self.status = status
        self.code = code


class BrokerClient:
    def __init__(self, url, token=None, timeout=5):
        message = "Expected loopback HTTP or an HTTPS broker URL ending in /api."
        if (not isinstance(url, str) or not url.isascii()
                or any(ord(char) <= 32 or ord(char) == 127 for char in url)
                or "\\" in url or "?" in url or "#" in url):
            raise ValueError(message)
        try:
            parsed = urlsplit(url)
            port = parsed.port
        except (TypeError, ValueError):
            raise ValueError(message) from None
        self.remote = parsed.scheme == "https"
        if self.remote:
            if parsed.path not in ("/api", "/api/"):
                raise ValueError(message)
            origin = https_origin("https://" + parsed.netloc)
            port = 443 if port is None else port
            self.authority = origin[8:]
            self.prefix = "/api"
            self.origin = origin
        else:
            port = 80 if port is None else port
            if (parsed.scheme != "http" or parsed.hostname != "127.0.0.1"
                    or parsed.username is not None or parsed.password is not None
                    or parsed.path not in ("", "/") or parsed.query or parsed.fragment
                    or not 1 <= port <= 65535):
                raise ValueError(message)
            self.authority = "127.0.0.1:" + str(port)
            self.prefix = ""
            self.origin = "http://" + self.authority
        if token is not None and (not isinstance(token, str) or not token
                                  or not token.isascii()
                                  or any(ord(char) <= 32 or ord(char) == 127
                                         for char in token)):
            raise ValueError("Invalid bearer credential.")
        if not isinstance(timeout, (int, float)) or not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("Expected a positive finite timeout.")
        self.url = self.origin + self.prefix
        self.host = parsed.hostname
        self.port = port
        self.token = token
        self.timeout = timeout

    def _request(self, path, body):
        try:
            encoded = json.dumps(body, ensure_ascii=False, allow_nan=False,
                                 separators=(",", ":")).encode("utf-8")
        except (ValueError, TypeError, UnicodeError, RecursionError):
            raise BrokerError(0, "invalid_request", "Request is not valid JSON.") from None
        headers = {"Host": self.authority,
                   "Content-Type": "application/json; charset=utf-8"}
        if self.remote:
            headers["Origin"] = self.origin
        if self.token is not None:
            headers["Authorization"] = "Bearer " + self.token
        if self.remote:
            connection = http.client.HTTPSConnection(self.host, self.port, timeout=self.timeout,
                                                     context=ssl.create_default_context())
        else:
            connection = http.client.HTTPConnection(self.host, self.port, timeout=self.timeout)
        try:
            connection.request("POST", self.prefix + path, body=encoded, headers=headers)
            response = connection.getresponse()
            status = response.status
            raw = response.read(MAX_RESPONSE_BYTES + 1)
        except (OSError, http.client.HTTPException) as error:
            raise BrokerError(0, "transport_error", str(error)) from None
        finally:
            connection.close()
        if len(raw) > MAX_RESPONSE_BYTES:
            raise BrokerError(status, "invalid_response", "Response size limit exceeded.")
        if 300 <= status < 400:
            raise BrokerError(status, "redirect_rejected", "Broker redirects are not followed.")
        try:
            result = json.loads(raw.decode("utf-8"))
            if not isinstance(result, dict):
                raise ValueError("response is not an object")
        except (ValueError, UnicodeError, RecursionError):
            raise BrokerError(status, "invalid_response", "Invalid JSON response.") from None
        if not 200 <= status < 300:
            error = result.get("error")
            if isinstance(error, dict) and isinstance(error.get("code"), str):
                message = error.get("message")
                raise BrokerError(status, error["code"],
                                  message if isinstance(message, str) else "Broker rejected request.")
            raise BrokerError(status, "http_error", "Broker rejected request.")
        return result

    def create(self):
        return self._request("/sessions", {})

    def close(self, session):
        if self.remote:
            raise BrokerError(0, "private_operation", "Session close requires private access.")
        return self._request("/close", {"session": session})

    def pair(self, code):
        return self._request("/pair", {"code": code})

    def send(self, session, id, kind, payload):
        return self._request("/send", {"session": session, "id": id,
                                       "kind": kind, "payload": payload})

    def receive(self, session):
        return self._request("/receive", {"session": session})

    def ack(self, session, id):
        return self._request("/ack", {"session": session, "id": id})
