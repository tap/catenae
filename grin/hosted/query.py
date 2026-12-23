# Copyright 2026 Timothy Place
"""Optional OSCQuery adapter. A fixed catalogue, live values and explicit authorization."""
import asyncio
from contextlib import asynccontextmanager
from ipaddress import ip_address
import inspect
import json

import re

from aiohttp import ClientSession, ClientTimeout, TraceConfig, WSMsgType, web
from yarl import URL

from .transport import MAX_PACKET

MAX_JSON = 256 * 1024
MAX_METHODS = 1024


def _unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("Duplicate object member")
    return result


def _json(data):
    try:
        value = json.loads(data, object_pairs_hook=_unique)
        if type(value) is not dict:
            raise ValueError("Expected a JSON object")
        return value
    except RecursionError as error:
        raise ValueError("Excessive JSON depth") from error


def _path(path):
    # Restricted components avoid URL normalization aliases.
    if (
        type(path) is not str
        or len(path) > 64
        or not re.fullmatch(r"(/[a-zA-Z0-9_~.-]+)+", path)
        or any(c in (".", "..") for c in path.split("/"))
    ):
        raise ValueError("Invalid literal query path")
    return path


def _dumps(document):
    data = json.dumps(
        document, separators=(",", ":"), allow_nan=False, sort_keys=True
    ).encode()
    if len(data) > MAX_JSON:
        raise ValueError("Query representation too large")
    return data


def _number(n):
    return (
        type(n) in (int, float) and -3.4028234663852886e38 <= n <= 3.4028234663852886e38
    )


class Catalogue:
    """Read the version 1 scalar export once. Values come from a serialized snapshot."""

    def __init__(self, export, *, origin, revision, framing):
        if (
            type(export.get("version")) is not int
            or export["version"] != 1
            or type(origin) is not int
            or not 0 <= origin <= 0x7FFFFFFF
            or not isinstance(revision, str)
            or not 0 < len(revision) <= 64
            or framing not in ("datagram", "length")
            or len(export["parameters"]) > MAX_METHODS
        ):
            raise ValueError("Invalid profile")
        self.profile = dict(
            ORIGIN=origin,
            REVISION=revision,
            FRAMING=framing,
            MAX_PACKET=MAX_PACKET,
            VERSION=1,
        )
        self.methods = {}
        for p in export["parameters"]:
            path = _path(p["path"])
            lo, hi = p["limits"]["MIN"], p["limits"]["MAX"]
            if (
                path in self.methods
                or p["tags"] != "f"
                or type(p["access"]) is not int
                or p["access"] not in (1, 2, 3)
                or not isinstance(p["unit"], str)
                or not 0 < len(p["unit"]) <= 64
                or p["policy"] not in ("reject", "clamp")
                or not all(map(_number, (lo, p["default"], hi)))
                or not lo <= p["default"] <= hi
            ):
                raise ValueError("Unsupported or ambiguous parameter")
            self.methods[path] = dict(
                FULL_PATH=path,
                TYPE="f",
                ACCESS=p["access"],
                UNIT=[p["unit"]],
                RANGE=[dict(MIN=lo, MAX=hi)],
                GRIN=dict(self.profile, DEFAULT=p["default"], POLICY=p["policy"]),
            )
        # Reject an oversized tree or an ambiguous container during configuration.
        _dumps(
            self.build({k: v["GRIN"]["DEFAULT"] for k, v in self.methods.items()})["/"]
        )

    def build(self, values):
        index = {"/": dict(FULL_PATH="/", CONTENTS={})}
        for path, metadata in self.methods.items():
            parent = index["/"]
            prefix = ""
            for part in path.split("/")[1:]:
                prefix += "/" + part
                if prefix in self.methods and prefix != path:
                    raise ValueError("Method cannot contain children in this profile")
                if prefix not in index:
                    entry = (
                        dict(metadata)
                        if prefix == path
                        else dict(FULL_PATH=prefix, CONTENTS={})
                    )
                    index[prefix] = parent["CONTENTS"][part] = entry
                parent = index[prefix]
            if metadata["ACCESS"] & 1:
                value = values[path]
                limits = metadata["RANGE"][0]
                if not _number(value) or not limits["MIN"] <= value <= limits["MAX"]:
                    raise ValueError("Out of range snapshot")
                parent["VALUE"] = [value]
        return index

    def compatibility(self, path, remote):
        """Exact semantic match is necessary for automatic writes. No grant of authority."""
        expected = self.methods[path]
        if not expected["ACCESS"] & 2 or not isinstance(remote, dict):
            return "incompatible"
        missing = False
        for key, value in expected.items():
            if key not in remote:
                missing = True
            elif _dumps(remote[key]) != _dumps(value):
                return "incompatible"
        return "indeterminate" if missing else "compatible"


class Server:
    def __init__(
        self,
        codec,
        catalogue,
        snapshot,
        authorize,
        *,
        name,
        osc_host,
        osc_port,
        clients=8,
        watches=32,
        queue=8,
        timeout=5,
    ):
        if min(clients, watches, queue, timeout) <= 0 or not 1 <= osc_port <= 65535:
            raise ValueError("Invalid server limits")
        if (
            not callable(authorize)
            or inspect.iscoroutinefunction(authorize)
            or inspect.iscoroutinefunction(authorize.__call__)
        ):
            raise TypeError("Expected a synchronous authorization predicate")
        self.codec, self.catalogue, self.snapshot, self.authorize = (
            codec,
            catalogue,
            snapshot,
            authorize,
        )
        self.host_info = dict(
            NAME=name,
            OSC_IP=str(ip_address(osc_host)),
            OSC_PORT=osc_port,
            OSC_TRANSPORT=(
                "UDP" if catalogue.profile["FRAMING"] == "datagram" else "TCP"
            ),
            EXTENSIONS={
                k: True for k in ("ACCESS", "RANGE", "UNIT", "VALUE", "LISTEN", "GRIN")
            },
        )
        self.clients, self.watches, self.queue, self.timeout = (
            clients,
            watches,
            queue,
            timeout,
        )
        self.subscribers = {}
        self.overflow = 0
        self.runner = None
        self.closing = False

    async def start(self, host, port=0, *, ssl_context=None):
        ip_address(host)
        if self.runner or self.closing:
            raise RuntimeError("Server already used")
        app = web.Application(client_max_size=MAX_PACKET)
        app.router.add_get("/{path:.*}", self._get, allow_head=False)
        self.runner = web.AppRunner(
            app,
            access_log=None,
            shutdown_timeout=self.timeout,
            keepalive_timeout=self.timeout,
            max_line_size=2048,
            max_field_size=2048,
        )
        await self.runner.setup()
        try:
            await web.TCPSite(
                self.runner, host, port, ssl_context=ssl_context, backlog=self.clients
            ).start()
        except BaseException:
            await self.close()
            raise
        return self.runner.addresses[0]

    def _allowed(self, request):
        decision = self.authorize(request)
        if inspect.iscoroutine(decision):
            decision.close()
        return decision is True

    async def _get(self, request):
        if self.closing or not self._allowed(request):
            raise web.HTTPForbidden()
        if request.can_read_body:
            raise web.HTTPBadRequest()
        if request.headers.get("Upgrade", "").lower() == "websocket":
            return await self._listen(request)
        attribute = request.query_string
        if attribute == "HOST_INFO":
            result = self.host_info
        else:
            try:
                node = self.catalogue.build(self.snapshot()).get(request.path)
            except (KeyError, ValueError):
                raise web.HTTPServiceUnavailable() from None
            if node is None:
                raise web.HTTPNotFound()
            if attribute and attribute not in node:
                raise web.HTTPNoContent()
            result = {attribute: node[attribute]} if attribute else node
        try:
            data = _dumps(result)
        except ValueError:
            raise web.HTTPServiceUnavailable() from None
        return web.Response(
            body=data,
            content_type="application/json",
            headers={"Cache-Control": "no-store"},
        )

    async def _listen(self, request):
        if len(self.subscribers) >= self.clients:
            raise web.HTTPServiceUnavailable()
        ws = web.WebSocketResponse(
            max_msg_size=MAX_PACKET,
            compress=False,
            timeout=self.timeout,
            heartbeat=self.timeout,
        )
        paths, queue = set(), asyncio.Queue(self.queue)
        self.subscribers[ws] = (paths, queue)
        sender = None
        try:
            await ws.prepare(request)
            sender = asyncio.create_task(self._send(ws, queue, request))
            async for frame in ws:
                try:
                    if frame.type != WSMsgType.TEXT:
                        raise ValueError()
                    command = _json(frame.data)
                    path = _path(command["DATA"])
                    method = self.catalogue.methods.get(path)
                    if (
                        not method
                        or not method["ACCESS"] & 1
                        or not self._allowed(request)
                    ):
                        raise ValueError()
                    if command["COMMAND"] == "LISTEN":
                        if path not in paths and len(paths) >= self.watches:
                            raise ValueError()
                        paths.add(path)
                    elif command["COMMAND"] == "IGNORE":
                        paths.discard(path)
                    else:
                        raise ValueError()
                except (ValueError, KeyError):
                    await ws.close(code=1008)
                    break
        finally:
            del self.subscribers[ws]
            if sender:
                sender.cancel()
                await asyncio.gather(sender, return_exceptions=True)
        return ws

    async def _send(self, ws, queue, request):
        try:
            while True:
                packet = await queue.get()
                if packet is None or not self._allowed(request):
                    await ws.close(code=1008)
                    return
                async with asyncio.timeout(self.timeout):
                    await ws.send_bytes(packet)
        except (TimeoutError, OSError):
            await ws.close(code=1011)

    def publish(self, packet):
        """Call once per admitted, concrete method message, never for speculative changes."""
        path, tags = self.codec.method(packet)
        method = self.catalogue.methods.get(path)
        if not method or method["TYPE"] != tags:
            raise ValueError("Unknown method or signature")
        for paths, queue in tuple(self.subscribers.values()):
            if path in paths:
                if queue.full():
                    self.overflow = min(self.overflow + 1, 0x7FFFFFFF)
                    paths.clear()
                    while not queue.empty():
                        queue.get_nowait()
                    queue.put_nowait(None)
                else:
                    queue.put_nowait(packet)

    async def close(self):
        self.closing = True
        await asyncio.gather(
            *(ws.close(code=1001) for ws in tuple(self.subscribers) if ws.prepared),
            return_exceptions=True,
        )
        if self.runner:
            await self.runner.cleanup()


class Client:
    """A static, caller-approved numeric endpoint. No automatic use of discovered URLs."""

    def __init__(self, codec, host, port, *, timeout=5, tls=False, headers=None):
        self.codec, self.timeout = codec, timeout
        self.base = URL.build(
            scheme="https" if tls else "http", host=str(ip_address(host)), port=port
        )
        self.headers = headers

    async def __aenter__(self):
        async def reject_redirect(session, context, parameters):
            raise ValueError("Unexpected peer redirect")

        trace = TraceConfig()
        trace.on_request_redirect.append(reject_redirect)
        self.session = ClientSession(
            headers=self.headers,
            trace_configs=[trace],
            timeout=ClientTimeout(total=self.timeout),
            auto_decompress=False,
            raise_for_status=False,
        )
        return self

    async def __aexit__(self, *_):
        await self.session.close()

    async def get(self, path="/", attribute=""):
        if path != "/":
            _path(path)
        url = self.base.with_path(path).with_query(attribute)
        async with self.session.get(
            url, allow_redirects=False, headers={"Accept-Encoding": "identity"}
        ) as response:
            if response.status == 204:
                return None
            if response.status != 200 or response.content_type not in (
                "application/json",
                "text/json",
            ):
                raise ValueError(f"Unexpected response {response.status}")
            data = bytearray()
            async for chunk in response.content.iter_chunked(4096):
                if len(data) + len(chunk) > MAX_JSON:
                    raise ValueError("Response exceeds limit")
                data.extend(chunk)
            value = _json(data)
            if not attribute and value.get("FULL_PATH") != path:
                raise ValueError("Unexpected method")
            return value

    @asynccontextmanager
    async def listen(self, path):
        _path(path)
        async with self.session.ws_connect(
            self.base.with_path("/"), max_msg_size=MAX_PACKET, compress=0
        ) as ws:
            await ws.send_json(dict(COMMAND="LISTEN", DATA=path))

            async def receive():
                async with asyncio.timeout(self.timeout):
                    packet = await ws.receive_bytes()
                if self.codec.method(packet) != (path, "f"):
                    raise ValueError("Unexpected method")
                return packet

            try:
                yield receive
            finally:
                if not ws.closed:
                    await ws.send_json(dict(COMMAND="IGNORE", DATA=path))
