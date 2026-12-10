"""Strict URL handling shared by the broker and its direct HTTPS client."""

import ipaddress
import re
from urllib.parse import urlsplit


DNS_NAME = re.compile(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\Z")


def https_origin(value):
    """Return a canonical HTTPS origin, rejecting credentials and URL paths."""
    message = "Expected an HTTPS origin such as https://broker.example."
    if (not isinstance(value, str) or not value.isascii()
            or any(ord(char) <= 32 or ord(char) == 127 for char in value)
            or "\\" in value):
        raise ValueError(message)
    try:
        parsed = urlsplit(value)
        host = parsed.hostname
        port = parsed.port
    except ValueError:
        raise ValueError(message) from None
    if (parsed.scheme != "https" or not host
            or parsed.username is not None or parsed.password is not None
            or parsed.path not in ("", "/") or parsed.query or parsed.fragment
            or "?" in value or "#" in value
            or (port is not None and not 1 <= port <= 65535)):
        raise ValueError(message)
    if ":" in host:
        try:
            ipaddress.IPv6Address(host)
        except ValueError:
            raise ValueError(message) from None
        if "%" in host:
            raise ValueError(message)
        authority = "[" + host + "]"
    else:
        if len(host) > 253 or any(not DNS_NAME.fullmatch(label)
                                  for label in host.split(".")):
            raise ValueError(message)
        authority = host
    if port is not None and port != 443:
        authority += ":" + str(port)
    # Empty ports and noncanonical port spellings are unnecessary ambiguity at
    # the Host boundary. A written :443 is accepted and canonicalised away.
    if parsed.netloc.lower() not in (authority, authority + ":443"):
        raise ValueError(message)
    return "https://" + authority
