#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

# Tells whether a nightly run of a workflow has nothing to do: prints "true" if
# an earlier run of the same workflow on this branch succeeded for the same
# commit, else "false". With JOB it is enough that this job succeeded: a run
# also fails if GitHub has no runner for macOS, which the job "Build" accepts.
# Runs for pull requests do not count. If GitHub does not answer, the result is
# "false": when in doubt, everything is checked again.
#
# Usage: already-checked.sh WORKFLOW_FILE [JOB] (such as build.yml Build)
# Needs GH_TOKEN with "actions: read", and GITHUB_REPOSITORY, GITHUB_REF_NAME
# and GITHUB_SHA.

set -euo pipefail

api="repos/$GITHUB_REPOSITORY/actions"
filter='.workflow_runs[] | select(.event != "pull_request")'
[ $# -gt 1 ] || filter="$filter | select(.conclusion == \"success\")"
runs=$(gh api "$api/workflows/$1/runs?branch=$GITHUB_REF_NAME&head_sha=$GITHUB_SHA&status=completed&per_page=100" \
	--jq "$filter | .id") || runs=
for run in $runs; do
	if [ $# -gt 1 ]; then
		result=$(gh api --paginate "$api/runs/$run/jobs?per_page=100" \
			--jq '.jobs[] | "\(.name)=\(.conclusion)"') || continue
		grep -qxF "$2=success" <<<"$result" || continue
	fi
	echo true
	exit 0
done
echo false
