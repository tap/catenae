# Copyright 2026 Timothy Place
"""Optional DNS-SD on one explicitly selected interface."""
import asyncio
from contextlib import asynccontextmanager
from ipaddress import ip_address
from zeroconf import IPVersion, ServiceInfo, ServiceStateChange
from zeroconf.asyncio import AsyncServiceBrowser, AsyncZeroconf

SERVICE = "_oscjson._tcp.local."


def _network(interface):
    address = ip_address(interface)
    if address.is_unspecified or address.is_multicast:
        raise ValueError("Select a specific local interface")
    return AsyncZeroconf(
        interfaces=[interface],
        ip_version=IPVersion.V4Only if address.version == 4 else IPVersion.V6Only,
    )


@asynccontextmanager
async def advertise(name, interface, port):
    if not 1 <= port <= 65535 or not name or len(name.encode()) > 63 or "." in name:
        raise ValueError("Invalid service")
    info = ServiceInfo(
        SERVICE, f"{name}.{SERVICE}", parsed_addresses=[interface], port=port
    )
    async with _network(interface) as zc:
        sent = await zc.async_register_service(info)
        try:
            await sent
            yield info
        finally:
            sent = await zc.async_unregister_service(info)
            await sent


async def browse(interface, *, duration=2, capacity=16):
    """Bounded snapshot of untrusted candidates. Never contacts the advertised services."""
    if capacity <= 0 or duration <= 0:
        raise ValueError("Invalid browse limits")
    names = {}
    async with _network(interface) as zc:

        def changed(zeroconf, service_type, name, state_change):
            if state_change == ServiceStateChange.Removed:
                names.pop(name, None)
            elif len(names) < capacity:
                names[name] = None

        browser = AsyncServiceBrowser(zc.zeroconf, SERVICE, handlers=[changed])
        try:
            await asyncio.sleep(duration)
            selected = tuple(names)
            infos = await asyncio.gather(
                *(
                    zc.async_get_service_info(SERVICE, name, timeout=1000)
                    for name in selected
                )
            )
            return [
                info
                for info in infos
                if info and info.name in names and info.parsed_addresses() and info.port
            ]
        finally:
            await browser.async_cancel()
