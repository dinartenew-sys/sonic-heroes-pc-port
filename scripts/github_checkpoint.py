#!/usr/bin/env python3
"""Exact staged-source packets and verified local adoption of connector commits."""
import argparse
import base64
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def need(condition, message):
    if not condition:
        raise ValueError(message)


def sha(value):
    need(isinstance(value, str) and re.fullmatch(r"[0-9a-f]{40}", value), "invalid SHA-1")
    return value


def git(*args, data=None, env=None):
    result = subprocess.run(["git", "-C", str(ROOT), *args], input=data, capture_output=True, env=os.environ | {"GIT_OPTIONAL_LOCKS": "0", "GIT_NO_REPLACE_OBJECTS": "1"} | (env or {}))
    need(result.returncode == 0, result.stderr.decode("utf-8", "replace").strip() or "git failed")
    return result.stdout


def oid(*args, data=None, env=None):
    return sha(git(*args, data=data, env=env).decode("ascii").strip())


def index_tree():
    index = plain(ROOT / git("rev-parse", "--git-path", "index").decode("utf-8").strip())
    original = index.read_bytes()
    with tempfile.TemporaryDirectory(prefix="github-checkpoint-") as directory:
        copy = Path(directory) / "index"
        copy.write_bytes(original)
        tree = oid("write-tree", env={"GIT_INDEX_FILE": str(copy)})
    need(index.read_bytes() == original, "index changed during tree calculation")
    return tree


def source_path(value):
    need(isinstance(value, str) and value and "\\" not in value, "use exact Git relative paths")
    parts = value.split("/")
    need(all(p and p not in (".", "..") and not re.search(r'[\x00-\x1f:<>"|?*]', p)
             and p == p.rstrip(" .") and not re.fullmatch(r"(?i)(con|prn|aux|nul|com[1-9]|lpt[1-9])(\..*)?", p)
             for p in parts), "unsafe source path: " + value)
    need(parts[0].casefold() not in {"orig", "local", "build", "out", "upstream", ".git", ".codex", ".aws", ".ssh", ".gnupg"}, "excluded path: " + value)
    allowed = {".c", ".cc", ".cpp", ".h", ".hpp", ".inl", ".py", ".ps1", ".md", ".json", ".txt", ".yaml", ".yml", ".toml", ".cmake", ".cs", ".rs", ".asm", ".s", ".hlsl", ".hlsli"}
    need(Path(value).suffix.casefold() in allowed or parts[-1] in {".gitignore", ".gitattributes", "LICENSE", "NOTICE"}, "unreviewable source type: " + value)
    need(Path(value).suffix.casefold() not in {".cl", ".rvz", ".iso", ".dol", ".rel", ".txd", ".dff", ".bsp", ".rg1", ".one", ".exe", ".dll", ".bmp", ".png", ".zip", ".bin", ".dat"}, "excluded extension: " + value)
    return value


def plain(path, exists=True):
    path = Path(os.path.abspath(path))
    for part in (path, *path.parents):
        need(not part.is_symlink() and not (hasattr(part, "is_junction") and part.is_junction()), "linked path refused: " + str(part))
    need((path.is_file() if exists else not path.exists() or path.is_file()), "regular file required: " + str(path))
    need(not path.exists() or path.stat().st_nlink == 1, "hard-linked file refused: " + str(path))
    return path


def read_json(path):
    return json.loads(plain(path).read_text(encoding="utf-8"))


def packet_path(value=None):
    target = ROOT / "build" / "github-checkpoint" / "packet.json"
    need(value is None or os.path.normcase(os.path.abspath(value)) == os.path.normcase(str(target)), "packet must be the project's build/github-checkpoint/packet.json")
    return plain(target, exists=False)


def prepare(args):
    paths = [source_path(p) for p in args.paths]
    need(len({p.casefold() for p in paths}) == len(paths), "duplicate or case-aliased requested path")
    base = oid("rev-parse", "HEAD")
    diff_args = ("diff", "--cached", "--raw", "-z", "--no-abbrev", "--find-renames", base, "--")
    reviewed = git(*diff_args)
    fields = reviewed.split(b"\0")
    entries = []
    while fields and fields[0]:
        header = fields.pop(0).decode("ascii").split()
        need(len(header) == 5 and header[4] in ("A", "M", "D"), "only staged A/M/D changes are supported; rename/copy/unmerged change refused")
        path = source_path(fields.pop(0).decode("utf-8"))
        oldmode, mode, oldsha, blob, status = header
        oldmode = oldmode.lstrip(":")
        need(oldmode in ("000000", "100644", "100755") and mode in ("000000", "100644", "100755"), "symlink/submodule or unsupported mode: " + path)
        content = None if status == "D" else base64.b64encode(git("cat-file", "blob", sha(blob))).decode("ascii")
        entries.append(dict(path=path, status=status, mode=oldmode if status == "D" else mode, sha=None if status == "D" else sha(blob), content_base64=content))
    need(entries and {e["path"] for e in entries} == set(paths) and len(entries) == len(paths), "--paths must exactly match every staged change, including case")
    need(len({e["path"].casefold() for e in entries}) == len(entries), "case-colliding staged paths")
    tree = index_tree()
    need(git(*diff_args) == reviewed and oid("rev-parse", "HEAD") == base, "staged changes or HEAD changed during preparation")
    tree_paths = git("ls-tree", "-rz", "--name-only", tree).decode("utf-8").split("\0")[:-1]
    need(len({p.casefold() for p in tree_paths}) == len(tree_paths), "case-colliding paths in resulting tree")
    packet = dict(base_commit=base, base_tree=oid("rev-parse", base + "^{tree}"), new_tree=tree, entries=entries)
    target = packet_path()
    need(git("check-ignore", "--no-index", str(target.relative_to(ROOT))).strip(), "packet output must be ignored")
    need(not git("ls-files", "-z", "--", target.relative_to(ROOT).as_posix()), "packet output must not be tracked")
    target.parent.mkdir(parents=True, exist_ok=True)
    plain(target, exists=False)
    fd, temporary = tempfile.mkstemp(prefix=".packet-", dir=target.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as stream:
            json.dump(packet, stream, ensure_ascii=True, separators=(",", ":"))
            stream.write("\n")
        os.replace(temporary, target)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)
    print(json.dumps(dict(packet=str(target), base_commit=base, new_tree=packet["new_tree"], paths=paths)))


def entry(args):
    packet = read_json(packet_path(args.packet))
    wanted = source_path(args.path)
    matches = [e for e in packet["entries"] if e["path"] == wanted]
    need(len(matches) == 1, "packet must contain the exact requested path once")
    item = matches[0]
    need(item["status"] in ("A", "M", "D") and item["mode"] in ("100644", "100755"), "invalid packet entry")
    if item["status"] == "D":
        need(item["sha"] is None and item["content_base64"] is None, "invalid deletion")
    else:
        content = base64.b64decode(item["content_base64"], validate=True)
        need(hashlib.sha1(b"blob " + str(len(content)).encode() + b"\0" + content).hexdigest() == sha(item["sha"]), "packet blob hash mismatch")
    print(json.dumps(item, ensure_ascii=True, separators=(",", ":")))


def commit(args):
    metadata = read_json(args.metadata)
    need(isinstance(metadata, dict), "commit metadata must be an object")
    need(not (set(metadata) - {"sha", "node_id", "url", "html_url", "author", "committer", "tree", "message", "parents", "verification"}), "unknown commit metadata/header")
    base, tree, target = sha(args.expected_base), sha(args.expected_tree), sha(metadata["sha"])
    need(len(metadata["parents"]) == 1 and metadata["parents"][0]["sha"] == base and metadata["tree"]["sha"] == tree, "parent/tree differs from expected values")
    verification = metadata.get("verification", {})
    need(not verification.get("verified") and verification.get("signature") is None and verification.get("payload") is None, "signed commits are unsupported")
    lines = ["tree " + tree, "parent " + base]
    for role in ("author", "committer"):
        identity = metadata[role]
        need(set(identity) == {"name", "email", "date"}, "unknown identity metadata")
        need(all(isinstance(identity[k], str) and identity[k] and not re.search(r"[\r\n\x00<>]", identity[k]) for k in ("name", "email")), "invalid commit identity")
        need(isinstance(identity["date"], str), "invalid commit date")
        date = datetime.datetime.fromisoformat(identity["date"].replace("Z", "+00:00"))
        need(date.tzinfo is not None and date.microsecond == 0, "timezone and whole-second date required")
        lines.append(f"{role} {identity['name']} <{identity['email']}> {int(date.timestamp())} +0000")
    message = metadata["message"]
    need(isinstance(message, str) and "\x00" not in message and not message.endswith("\n\n"), "unsupported commit message")
    candidates = [message] if message.endswith("\n") else [message, message + "\n"]
    objects = [("\n".join(lines) + "\n\n" + m).encode("utf-8") for m in candidates]
    matching = [raw for raw in objects if hashlib.sha1(b"commit " + str(len(raw)).encode() + b"\0" + raw).hexdigest() == target]
    need(len(matching) == 1, "metadata cannot reconstruct the exact Git commit SHA-1")
    need(git("cat-file", "-t", base).strip() == b"commit" and git("cat-file", "-t", tree).strip() == b"tree", "expected parent/tree objects are unavailable")
    raw = matching[0]
    if args.command == "materialize":
        if not args.dry_run:
            need(oid("hash-object", "-w", "-t", "commit", "--stdin", data=raw) == target, "commit write hash mismatch")
    else:
        branch = git("symbolic-ref", "-q", "HEAD").decode("utf-8").strip()
        need(branch.startswith("refs/heads/") and oid("rev-parse", "HEAD") == base, "current symbolic branch is not at expected base")
        need(index_tree() == tree and oid("rev-parse", "refs/remotes/origin/main") == base, "index tree or origin/main changed")
        need(not git("for-each-ref", "--format=%(symref)", branch, "refs/remotes/origin/main").strip(), "symbolic branch/tracking targets are unsupported")
        need(git("cat-file", "commit", target) == raw, "verified commit object must already exist")
        transaction = f"start\nupdate {branch} {target} {base}\nupdate refs/remotes/origin/main {target} {base}\nprepare\ncommit\n"
        git("update-ref", "--no-deref", "--stdin", data=transaction.encode("utf-8"))
    print(json.dumps(dict(sha=target, tree=tree, base=base, action=args.command, dry_run=getattr(args, "dry_run", False))))


def main():
    global ROOT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", default=".")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("prepare").add_argument("--paths", nargs="+", required=True)
    one = sub.add_parser("entry")
    one.add_argument("--packet", required=True)
    one.add_argument("--path", required=True)
    for name in ("materialize", "adopt"):
        command = sub.add_parser(name)
        for key in ("metadata", "expected-base", "expected-tree"):
            command.add_argument("--" + key, required=True)
        if name == "materialize":
            command.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    need(not any(os.environ.get(k) for k in ("GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES")), "repository/index/object environment overrides are unsupported")
    ROOT = Path(args.repo).absolute()
    ROOT = Path(git("rev-parse", "--show-toplevel").decode("utf-8").strip()).resolve()
    need(git("rev-parse", "--show-object-format").strip() == b"sha1", "only SHA-1 repositories are supported")
    {"prepare": prepare, "entry": entry, "materialize": commit, "adopt": commit}[args.command](args)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, TypeError, IndexError, AttributeError, OverflowError, UnicodeError) as error:
        sys.exit("github_checkpoint: " + str(error))
