"""Build a separate Win32 Release target using the active PC game sources."""
import argparse
from pathlib import Path
import os
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=6)
    args = parser.parse_args()
    out = args.build_dir.resolve()
    if not 1 <= args.jobs <= 64:
        parser.error("--jobs must be in 1..64")
    out.mkdir(exist_ok=True, parents=True)
    cache = out / "CMakeCache.txt"
    if cache.exists() and not any(
        line.startswith("CMAKE_PROJECT_INCLUDE:") and Path(line.split("=", 1)[1]).resolve() == HERE/"cli.cmake"
        for line in cache.read_text(encoding="utf8").splitlines()
    ):
        parser.error("select a dedicated CLI build directory")
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    location = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
        "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "Microsoft.VisualStudio.Component.VC.CMake.Project",
        "-property", "installationPath", "-utf8"], encoding="utf8").strip()
    if not location:
        parser.error("Visual Studio x86 build tools and CMake are required")
    vc = Path(location)/"VC/Auxiliary/Build/vcvarsall.bat"
    cm = Path(location)/"Common7/IDE/CommonExtensions/Microsoft/CMake"
    env = dict(os.environ, CLI_SRC=str(ROOT/"re-plants-vs-zombies"), CLI_INCLUDE=(HERE/"cli.cmake").as_posix(),
               CLI_VC=str(vc), CLI_CMAKE=str(cm))
    commands = [
        "@echo off", 'call "%CLI_VC%" x64_x86 >nul || exit /b 1',
        r'set "PATH=%CLI_CMAKE%\Ninja;%PATH%"',
        r'"%CLI_CMAKE%\CMake\bin\cmake.exe" -S "%CLI_SRC%" -B . -G Ninja -DCMAKE_PROJECT_INCLUDE="%CLI_INCLUDE%" -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON || exit /b 1',
        rf'"%CLI_CMAKE%\CMake\bin\cmake.exe" --build . --target LawnProject --parallel {args.jobs}',
        "exit /b %errorlevel%"]
    (out/"build-cli.cmd").write_text("\n".join(commands)+"\n", encoding="ascii")
    subprocess.run(["cmd.exe", "/d", "/c", "build-cli.cmd"], cwd=out, env=env, check=True)
    exe = out/"pvz-cli-engine.exe"
    if not exe.is_file():
        raise RuntimeError("native CLI executable is missing")
    print(exe)


if __name__ == "__main__":
    main()
