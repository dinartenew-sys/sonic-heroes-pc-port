# Source checkpoints through the GitHub connector

Use this workflow when the authenticated GitHub connector can publish repository
objects but native Git has no usable credential helper. `scripts/github_checkpoint.py`
does local Git plumbing only. It never authenticates, contacts a remote, stages
files, resets a worktree, or rewrites history.

Review the staged source diff before preparing a packet. The explicit path list
must match every staged addition, modification, and deletion, with exact case.
Renames, symlinks, submodules, case collisions, original/generated directories,
and known asset/binary extensions are refused. Review remains necessary: an
extension cannot establish that a file contains authored source rather than
decoded assets, proprietary code, credentials, or another excluded payload.

Run from the repository root with Python 3.9 or later and Git supporting
`update-ref --stdin` transactions:

```powershell
python scripts/github_checkpoint.py prepare --paths CMakeLists.txt src/example.cpp docs/EXAMPLE.md
python scripts/github_checkpoint.py entry --packet build/github-checkpoint/packet.json --path src/example.cpp
```

`prepare` writes only the ignored, untracked
`build/github-checkpoint/packet.json`, replacing it atomically. It refuses linked
paths and nonregular existing files. It reads blobs from the staged Git objects,
preserving exact bytes, line endings, and executable modes. A temporary index
copy provides `git write-tree` without changing the real index. Its packet has
`base_commit`, `base_tree`, `new_tree`, and `entries`. Each entry has `path`,
`status`, `mode`, `sha`, and `content_base64`; deletions have null SHA/content and
retain the old mode. `entry` emits one validated entry as JSON. Consume that JSON
internally; avoid printing complete packet contents into a chat or log.

Publish through the authenticated connector in this order:

1. Confirm the remote branch still equals `base_commit`.
2. Create each nondeleted blob using the entry's base64 content. Require every
   returned blob SHA to match the packet SHA.
3. Create a tree from `base_tree` with all packet entries, using null SHA for
   deletions. Require the returned tree SHA to equal `new_tree`.
4. Create an unsigned commit with that tree and exactly one parent,
   `base_commit`. Save the GitHub REST Git Commit JSON under the ignored
   `build/github-checkpoint/` directory.
5. Reconstruct and materialize the exact commit locally, then update the remote
   branch only while its expected old SHA remains `base_commit`. Do not force an
   update or infer that a failed request succeeded.
6. After verifying the remote branch equals the new commit, adopt it locally.

```powershell
python scripts/github_checkpoint.py materialize --metadata build/github-checkpoint/commit.json --expected-base BASE_SHA --expected-tree TREE_SHA --dry-run
python scripts/github_checkpoint.py materialize --metadata build/github-checkpoint/commit.json --expected-base BASE_SHA --expected-tree TREE_SHA
# Perform and verify the guarded connector remote-branch update here.
python scripts/github_checkpoint.py adopt --metadata build/github-checkpoint/commit.json --expected-base BASE_SHA --expected-tree TREE_SHA
```

`materialize` converts the metadata's author/committer timestamps to Unix seconds
with `+0000`, reconstructs the raw commit with zero or one final message newline,
and requires its computed Git SHA-1 to match the metadata before writing it.
Signed commits, extra commit headers, multiple parents, and mismatched metadata
are refused. `--dry-run` writes no commit object. Parent and tree objects must
already exist locally.

`adopt` requires a symbolic current branch at the expected base, the unchanged
staged tree, the expected `origin/main` base, and the exact materialized commit
object. One `git update-ref --stdin` transaction advances the current branch and
`refs/remotes/origin/main`, comparing both old SHAs to the expected base. It
preserves index and worktree bytes. Keep other Git operations stopped during
this workflow; the helper does not coordinate with concurrent checkout/staging.
If a precondition fails, inspect it and prepare a fresh reviewed checkpoint.

Use `--repo PATH` before the subcommand when running outside the repository.
Repository/index/object environment overrides and non-SHA-1 repositories are
unsupported. Packets and metadata are local build records, not commit inputs.
