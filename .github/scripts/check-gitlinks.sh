#!/usr/bin/env bash
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT

# Checks that every gitlink (a tree entry of mode 160000, which is all git
# stores for a submodule) has an entry with a URL in .gitmodules, and that
# every entry in .gitmodules has a gitlink. A repository cloned into the work
# tree and committed is a gitlink without an entry: git only warns ("adding
# embedded git repository"), and a clone with --recurse-submodules leaves
# its directory empty and still exits with 0. Taken over from the
# cmake-canonical template; only the copyright line and this sentence differ.
# Reads the index only; the submodules need not be checked out.

set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

# NUL-separated throughout: a path or a submodule name may hold spaces or
# non-ASCII characters, which git otherwise quotes.
gitlinks=()
while IFS= read -r -d '' entry; do
	# <mode> <object> <stage>\t<path>
	if [[ ${entry%% *} == 160000 ]]; then
		gitlinks+=("${entry#*$'\t'}")
	fi
done < <(git ls-files -z --stage)
declare -A entries=()
if [[ -f .gitmodules ]]; then
	# -z: each entry is "<key>\n<value>\0"; the key is
	# submodule.<name>.path, and the name may contain spaces and dots.
	while IFS= read -r -d '' entry; do
		key=${entry%%$'\n'*}
		path=${entry#*$'\n'}
		name=${key#submodule.}
		entries[$path]=${name%.path}
	done < <(git config -z --file .gitmodules --get-regexp '^submodule\..*\.path$' || true)
fi

status=0
declare -A seen=()
for path in "${gitlinks[@]}"; do
	seen[$path]=1
	if [[ -z ${entries[$path]+set} ]]; then
		echo "error: $path is a gitlink without an entry in .gitmodules (an embedded repository?)" >&2
		status=1
	elif [[ -z $(git config --file .gitmodules --get "submodule.${entries[$path]}.url" || true) ]]; then
		echo "error: the entry for $path in .gitmodules has no url, or an empty one" >&2
		status=1
	fi
done
for path in "${!entries[@]}"; do
	if [[ -z ${seen[$path]+set} ]]; then
		echo "error: .gitmodules lists $path, but the tree has no gitlink there" >&2
		status=1
	fi
done
if ((status == 0)); then
	echo "${#gitlinks[@]} gitlink(s), all listed in .gitmodules"
fi
exit "$status"
