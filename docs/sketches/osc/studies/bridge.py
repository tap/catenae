# Copyright 2026 Timothy Place
"""Hosted model. Real loopback sockets, simulated peers and serial link."""
import socket, struct

def string(s):
    b=s.encode("ascii")+b"\0"
    return b+b"\0"*(-len(b)%4)

def get(i):
    return string("/grin/get")+string(",is")+struct.pack(">i",i)+string("/channel/3/gain")

def value(i):
    return string("/grin/value")+string(",isif")+struct.pack(">i",i)+string("/channel/3/gain")+struct.pack(">if",8,-6.0)

class Prefix:
    def __init__(self):
        self.buf=bytearray()
        self.length=0
        self.closed=False
    def feed(self,b):
        if self.closed: raise ValueError
        for c in b:
            self.buf.append(c)
            if not self.length and len(self.buf)==4:
                self.length=int.from_bytes(self.buf,"big")
                self.buf.clear()
                if not 0<self.length<=1024 or self.length%4:
                    self.closed=True
                    raise ValueError
            elif len(self.buf)==self.length:
                packet=bytes(self.buf)
                self.buf.clear()
                self.length=0
                yield packet

def framed(p):
    return struct.pack(">I",len(p))+p

def slip(p):
    return b"\xc0"+p.replace(b"\xdb",b"\xdb\xdd").replace(b"\xc0",b"\xdb\xdc")+b"\xc0"

def serial(data):
    escaped=bad=False
    buf=bytearray()
    for c in data:
        if c==192:
            if buf and not bad and not escaped: yield bytes(buf)
            escaped=bad=False
            buf.clear()
        elif bad: continue
        elif len(buf)==1024: bad=True
        elif escaped:
            escaped=False
            if c not in (220,221): bad=True
            else: buf.append(192 if c==220 else 219)
        elif c==219: escaped=True
        else: buf.append(c)

class Bridge:
    def __init__(self):
        self.pending={}
        self.serial_id=0
    def forward(self,peer,session,packet):
        assert packet==get(7)
        if len(self.pending)>=2 or self.serial_id>=2147483647: return None
        self.serial_id+=1
        self.pending[self.serial_id]=(peer,session,7)
        return get(self.serial_id)
    def ret(self,session,i,packet):
        if session!=1 or i not in self.pending or packet!=value(i): return None
        peer,generation,original=self.pending.pop(i)
        return peer,generation,value(original)

def checks():
    bridge=Bridge()
    a=bridge.forward("A",1,get(7))
    b=bridge.forward("B",2,get(7))
    assert a!=b and bridge.forward("C",3,get(7)) is None
    assert bridge.ret(0,1,value(1)) is None
    assert bridge.ret(1,2,value(2))==("B",2,value(7))
    assert bridge.ret(1,1,value(1))==("A",1,value(7))
    assert bridge.ret(1,1,value(1)) is None
    assert bridge.forward("A",1,get(7))==get(3)
    data=framed(a)+framed(b)
    for cut in range(len(data)+1):
        state=Prefix()
        assert list(state.feed(data[:cut]))+list(state.feed(data[cut:]))==[a,b]
    for n in (0,3,1028,0xffffffff):
        d=Prefix()
        try: list(d.feed(struct.pack(">I",n)))
        except ValueError: assert d.closed
        else: raise AssertionError
    p=bytes(range(256))*4
    assert list(serial(slip(p)+b"x\xdbX\xc0"+slip(p+b"x")+slip(b)))==[p,b]
    # A selected suffix stays with the adapter across zero-progress steps.
    remaining=memoryview(data)
    sent=bytearray()
    releases=0
    for quota in (0,1,0,5,1000):
        sent.extend(remaining[:quota])
        remaining=remaining[quota:]
        if not remaining:
            releases+=1
            break
    assert sent==data and releases==1
    print("prefix splits",len(data)+1,"SLIP recovery and bridge correlation passed")
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as host, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as client:
        host.bind(("127.0.0.1",0))
        host.settimeout(2)
        client.settimeout(2)
        client.sendto(get(7),host.getsockname())
        received,source=host.recvfrom(1025)
        assert received==get(7)
        host.sendto(value(7),source)
        assert client.recv(1025)==value(7)
    with socket.socket() as server, socket.socket() as client:
        server.bind(("127.0.0.1",0))
        server.listen(1)
        client.settimeout(2)
        server.settimeout(2)
        client.connect(server.getsockname())
        with server.accept()[0] as host:
            host.settimeout(2)
            client.sendall(data)
            client.shutdown(socket.SHUT_WR)
            d=Prefix()
            assert [p for chunk in iter(lambda:host.recv(3),b"") for p in d.feed(chunk)]==[a,b]
    print("IPv4 UDP query/reply and TCP stream passed")
if __name__=="__main__": checks()
