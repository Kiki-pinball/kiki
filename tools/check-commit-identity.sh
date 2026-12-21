#!/bin/sh
# For maintainers making project commits. Never replace contributor metadata.
set -eu

check_identity() {
    ident=$(git var "GIT_${1}_IDENT")
    case "$ident" in
        'Kiki Project <anon@localhost> '*) return 0 ;;
    esac
    echo "Expected Kiki Project <anon@localhost> for $1. Check git var GIT_${1}_IDENT." >&2
    exit 1
}

check_identity COMMITTER
if [ "$(git config --bool --get kiki.preserveAuthor || echo false)" != true ]; then
    check_identity AUTHOR
fi
