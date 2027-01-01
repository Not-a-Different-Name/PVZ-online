"""Read and verify the public, pre-room release response. Does not use the management port."""
import argparse, json, socket, struct, time
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

ROOT = Path(__file__).resolve().parent
PUBLIC = Ed25519PublicKey.from_public_bytes(bytes.fromhex((ROOT/"public.hex").read_text()))
DEFAULTS = ["101.200.131.182:97", "101.201.226.1:97"]

def read_exact(conn, length):
    data = bytearray()
    while len(data)<length:
        chunk=conn.recv(length-len(data))
        if not chunk:
            raise RuntimeError("incomplete download reply")
        data.extend(chunk)
    return bytes(data)

def query(address):
    host, port=address.rsplit(":",1)
    result=bytearray()
    with socket.create_connection((host,int(port)),timeout=4) as conn:
        conn.sendall(struct.pack("<HHH",0xf030,2,1))
        total=None
        for i in range(18):
            kind,n=struct.unpack("<HH",read_exact(conn,4))
            if kind!=0xf031 or not 8<=n<=248:
                raise RuntimeError("unexpected download response")
            version,index,count,length=struct.unpack("<4H",read_exact(conn,8))
            if version!=1 or i!=index or (total is not None and count!=total) or not 1<=count<=18 or length!=n-8:
                raise RuntimeError("missing or invalid download manifest")
            total=count
            result.extend(read_exact(conn,length))
            if i+1==total:break
    return bytes(result)

def verify(data):
    if not 93<=len(data)<=4096 or data[:8]!=b"PVZLINK1":
        raise ValueError("invalid release header")
    PUBLIC.verify(data[-64:],data[:-64])
    revision,expires,build=struct.unpack_from("<QQI",data,8)
    if not revision or expires<=time.time():
        raise ValueError("release expired or not versioned")
    i=28
    def field():
        nonlocal i
        size,=struct.unpack_from("<H",data,i)
        i+=2+size
        return data[i-size:i].decode()
    version,notes=field(),field()
    count=data[i]
    i+=1
    downloads=[]
    for _ in range(count):
        platform=data[i]
        i+=1
        downloads.append(dict(platform=("pc","android")[platform],filename=field(),url=field(),hasCode=bool(field())))
    if i!=len(data)-64:
        raise ValueError("bad manifest length")
    return dict(revision=revision,version=version,expires=expires,build=build,notes=notes,downloads=downloads)

if __name__=="__main__":
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument("--expect",type=Path,help="require exact publication bytes")
    args.add_argument("--local",type=Path,help="check one signed file without network")
    args.add_argument("address",nargs="*",help="host:port, defaults to both public relays")
    a=args.parse_args()
    expected=a.expect.read_bytes() if a.expect else None
    failures=0
    for name in ([str(a.local)] if a.local else a.address or DEFAULTS):
        try:
            blob=a.local.read_bytes() if a.local else query(name)
            print(name,json.dumps(verify(blob),ensure_ascii=False))
            if expected is None:expected=blob
            if blob!=expected:raise ValueError("release differs from expected bytes")
        except Exception as err:
            failures+=1
            print(name,type(err).__name__,str(err))
    raise SystemExit(1 if failures else 0)
