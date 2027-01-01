"""Bundle the native CLI and matching PC resources, then verify the complete ZIP."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
RESOURCES = """main.pak pvz_zh.pak pvz-lan-host.exe bass.dll concrt140.dll
msvcp140.dll msvcp140_1.dll msvcp140_2.dll msvcp140_atomic_wait.dll
msvcp140_codecvt_ids.dll vccorlib140.dll vcruntime140.dll vcruntime140_threads.dll
properties/LawnStrings_zh.txt properties/Layout.xml properties/default.xml
properties/partner.xml properties/partner.xml.sig properties/partner_logo.jpg""".split()


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--pc", type=Path, required=True, help="matching full PC player folder")
    parser.add_argument("--output", type=Path, default=ROOT/"dist")
    args = parser.parse_args()
    pc = args.pc.resolve()
    engine = args.build_dir.resolve()/"pvz-cli-engine.exe"
    out = args.output.resolve()
    header = (ROOT/"re-plants-vs-zombies/Lawn/Online/NetProtocol.h").read_text(encoding="utf8")
    build = int(re.search(r"const\s+uint16_t\s+MOD_BUILD\s*=\s*(\d+)", header)[1])
    front = (HERE/"pvz-cli.py").read_text(encoding="utf8")
    if not re.search(rf"^BUILD = {build}$", front, re.M) or not engine.is_file():
        parser.error("build the matching native adapter and check the front end version first")
    if f"MOD{build}" not in (pc/"玩家说明.txt").read_text(encoding="utf-8-sig").splitlines()[0]:
        parser.error("PC release and native game build do not match")
    name = f"PvZ-Online-MOD{build}-Model-CLI-Windows"
    out.mkdir(exist_ok=True, parents=True)
    target, archive = out/name, out/(name+".zip")
    if target.exists() or archive.exists():
        parser.error("output already exists, choose a separate --output directory")
    expected = {row[66:]: row[:64] for row in (pc/"SHA256.txt").read_text(encoding="utf-8-sig").splitlines() if row}
    for file in [*RESOURCES, "LICENSE.txt"]:
        if expected.get(file) != sha(pc/file):
            raise RuntimeError(f"PC checksum mismatch for {file}")
    with tempfile.TemporaryDirectory(prefix=".cli-", dir=out) as temp:
        stage = Path(temp)
        subprocess.run([sys.executable, "-m", "PyInstaller", "--onedir", "--console",
            "--name", "pvz-cli", "--distpath", str(stage/"bundle"), "--workpath", str(stage/"build"),
            "--specpath", str(stage), str(HERE/"pvz-cli.py")], check=True)
        folder = stage/"bundle/pvz-cli"
        for file in RESOURCES:
            dest = folder/"resources"/file
            dest.parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(pc/file, dest)
        for path in [engine, pc/"LICENSE.txt", HERE/"README.md", HERE/"example_agent.py", HERE/"pvz-cli.py"]:
            shutil.copyfile(path, folder/path.name)
        # Run the packaged executable once with a fresh, disposable profile.
        test = subprocess.run([folder/"pvz-cli.exe", "--data-root", stage/"test"], cwd=folder,
            input=b'{"cmd":"quit"}\n', capture_output=True, timeout=240, check=True)
        ready, bye = map(json.loads, test.stdout.splitlines())
        if not (ready["event"] == "ready" and ready["state"]["build"] == build and bye["ok"]):
            raise RuntimeError("package startup check failed")
        files = {p.relative_to(folder).as_posix(): sha(p) for p in sorted(folder.rglob("*")) if p.is_file()}
        if any(set(Path(fn).parts) & {"userdata", "cli-data", "cli-backups", "cached"} for fn in files):
            raise RuntimeError("unexpected writable data in distribution")
        manifest = folder/"SHA256SUMS.txt"
        manifest.write_text("".join(f"{digest}  {key}\n" for key,digest in files.items()), encoding="utf8")
        files[manifest.name] = sha(manifest)
        with zipfile.ZipFile(stage/archive.name, "x", zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            for fn in files:
                z.write(folder/fn, name+"/"+fn)
        with zipfile.ZipFile(stage/archive.name) as z:
            if z.testzip() or len(z.namelist()) != len(files):
                raise RuntimeError("broken ZIP")
            for fn, digest in files.items():
                if hashlib.sha256(z.read(name+"/"+fn)).hexdigest() != digest:
                    raise RuntimeError("ZIP content mismatch: "+fn)
        folder.rename(target)
        (stage/archive.name).rename(archive)
        print("Verified", archive, len(files), "files", sha(archive))


if __name__ == "__main__":
    main()
