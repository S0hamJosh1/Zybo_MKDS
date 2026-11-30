"""Fetch exactly the reviewed source revisions. Never overwrite a dirty checkout."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def git(*args, cwd=None):
    return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="Verify without downloading or changing anything")
    args = parser.parse_args()
    deps = json.loads((ROOT / "dependencies.lock.json").read_text())["dependencies"]
    for dep in deps:
        path = ROOT / dep["path"]
        if not (path / ".git").exists():
            if args.check:
                raise SystemExit(f"Missing {path}; run scripts/fetch_dependencies.py")
            subprocess.run(["git", "clone", dep["url"], str(path)], check=True)
        if git("status", "--porcelain", cwd=path):
            raise SystemExit(f"Dirty dependency: {path}. Preserve your edits before updating.")
        if git("rev-parse", "HEAD", cwd=path) != dep["commit"]:
            if args.check:
                raise SystemExit(f"Revision mismatch: {path}")
            subprocess.run(["git", "fetch", "origin", dep["commit"]], cwd=path, check=True)
            subprocess.run(["git", "checkout", "--detach", dep["commit"]], cwd=path, check=True)
        if not args.check and dep.get("submodules"):
            subprocess.run(["git", "submodule", "update", "--init", "--recursive"], cwd=path, check=True)
        if dep.get("submodules"):
            for line in subprocess.check_output(["git", "submodule", "status", "--recursive"], cwd=path, text=True).splitlines():
                if not line.startswith(" "):
                    raise SystemExit(f"Submodule mismatch in {path}: {line}")
        print(f"OK {dep['path']} {dep['commit'][:12]}")

if __name__ == "__main__":
    main()
