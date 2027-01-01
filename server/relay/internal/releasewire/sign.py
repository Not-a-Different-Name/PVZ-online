"""Sign release manifests on the maintenance PC. No private material in either project."""
from pathlib import Path
import argparse, ctypes, json, os, re, struct, time, datetime
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

HERE = Path(__file__).resolve().parent
PREFIXES = ("https://pan.quark.cn/s/", "https://pan.baidu.com/s/", "https://www.123pan.com/s/")
KEY_FILE = Path(os.environ["LOCALAPPDATA"])/"PvZOnline"/"keys"/"release-v1.dpapi"

def protect(data, decrypt=False):
    class Blob(ctypes.Structure):
        _fields_ = [("length", ctypes.c_uint32), ("data", ctypes.c_void_p)]
    memory = ctypes.create_string_buffer(data)
    src, dst = Blob(len(data), ctypes.addressof(memory)), Blob()
    crypt = ctypes.windll.crypt32
    function = crypt.CryptUnprotectData if decrypt else crypt.CryptProtectData
    if not function(ctypes.byref(src), None, None, None, None, 1, ctypes.byref(dst)):
        raise ctypes.WinError()
    try:
        return ctypes.string_at(dst.data, dst.length)
    finally:
        ctypes.windll.kernel32.LocalFree(ctypes.c_void_p(dst.data))

def key(init):
    if init:
        if (HERE/"public.hex").exists():
            raise ValueError("This checkout already has a pinned public key.")
        KEY_FILE.parent.mkdir(parents=True, exist_ok=True)
        private = Ed25519PrivateKey.generate()
        sealed = protect(private.private_bytes_raw())
        with KEY_FILE.open("xb") as f:
            f.write(sealed)
        with (HERE/"public.hex").open("x", encoding="ascii") as f:
            f.write(private.public_key().public_bytes_raw().hex()+"\n")
    private = Ed25519PrivateKey.from_private_bytes(protect(KEY_FILE.read_bytes(), True))
    if private.public_key().public_bytes_raw().hex() != (HERE/"public.hex").read_text().strip():
        raise ValueError("Local signing key does not match this project")
    return private

def text(value, limit, optional=False):
    data = value.encode("utf-8")
    if len(data)>limit or (not optional and not data) or any(ord(c)<32 or ord(c)==127 for c in value):
        raise ValueError("Invalid text length or control character")
    return struct.pack("<H",len(data))+data

def encode(config):
    expiry = int(datetime.datetime.strptime(config["expiresUTC"],"%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=datetime.timezone.utc).timestamp())
    if expiry <= time.time() or not 1 <= config["revision"] < 2**63:
        raise ValueError("A positive revision and future UTC expiry are required")
    entries = config["downloads"]
    if not 2<=len(entries)<=6 or {e["platform"] for e in entries}!={"pc","android"}:
        raise ValueError("Provide 1 to 3 mirrors for each platform")
    if any(sum(e["platform"]==name for e in entries)>3 for name in ("pc","android")):
        raise ValueError("Too many mirrors")
    body = b"PVZLINK1"+struct.pack("<QQI",config["revision"],expiry,config["build"])
    body += text(config["version"],48)+text(config["notes"],320,True)+bytes([len(entries)])
    seen = set()
    for item in entries:
        url, code = item["url"], item.get("code","")
        if url in seen or not any(url.startswith(p) and re.fullmatch("[a-zA-Z0-9_-]+",url[len(p):]) for p in PREFIXES):
            raise ValueError("Use a unique HTTPS share link, no query. Put the extraction code in code.")
        seen.add(url)
        if not re.fullmatch("[a-zA-Z0-9_-]{0,32}",code):
            raise ValueError("Invalid extraction code")
        body+=bytes([int(item["platform"]=="android")])+text(item["filename"],128)+text(url,256)+text(code,32,True)
    if len(body)+64>4096:
        raise ValueError("Manifest too large")
    return body

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("json",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--init",action="store_true",help="one-time setup only")
    args=parser.parse_args()
    config=json.loads(args.json.read_text(encoding="utf-8-sig"))
    content=encode(config)
    signer=key(args.init)
    signed=content+signer.sign(content)
    signer.public_key().verify(signed[-64:],signed[:-64])
    if args.output.exists():
        prev=args.output.read_bytes()
        signer.public_key().verify(prev[-64:],prev[:-64])
        if prev!=signed and struct.unpack_from("<Q",prev,8)[0]>=config["revision"]:
            raise ValueError("Increase revision before changing links")
    tmp=args.output.with_suffix(".bin.tmp")
    with tmp.open("xb") as output:
        output.write(signed)
    os.replace(tmp,args.output)
    print("Signed", config["version"],"revision",config["revision"],len(signed),"bytes")
