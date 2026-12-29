#!/usr/bin/env bash
# Resolve the fork source pin without publishing or pulling a compiler image.
set -euo pipefail
cd "$(dirname "$0")"
image=$(cat retro68.lock)
if [[ ! $image =~ ^sheepstation-retro68:([0-9a-f]{40})$ ]]; then
    echo "Expected a Retro68 source revision in retro68.lock" >&2
    exit 1
fi
revision=${BASH_REMATCH[1]}
repository=https://github.com/khawkins98/Retro68
verify() {
    local identity
    identity=$(docker image inspect --format '{{.Os}}/{{.Architecture}} {{index .Config.Labels "org.opencontainers.image.source"}} {{index .Config.Labels "org.opencontainers.image.revision"}}' "$image") || return 1
    [[ $identity == "linux/amd64 $repository $revision" ]]
}

if verify 2>/dev/null; then
    echo "Verified $image"
    exit 0
fi
if [[ ${1:-} != --build ]]; then
    echo "Missing or mismatched $image. Start Docker and run make toolchain." >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git init -q "$work/source"
cd "$work/source"
git fetch --depth 1 "$repository.git" "$revision"
git checkout -q --detach FETCH_HEAD
test "$(git rev-parse HEAD)" = "$revision"
git submodule update --init --depth 1 -- multiversal
test "$(git -C multiversal rev-parse HEAD)" = "$(git rev-parse HEAD:multiversal)"
# Exclude Git metadata and discard intermediate compiler trees on small runners.
printf '.git\nmultiversal/.git\n' >>.dockerignore
sed 's|bash /Retro68/build-toolchain.bash"|bash /Retro68/build-toolchain.bash --multiversal --clean-after-build"|' Dockerfile > "$work/Dockerfile"
docker build --platform linux/amd64 --target release -f "$work/Dockerfile" \
    --label "org.opencontainers.image.source=$repository" \
    --label "org.opencontainers.image.revision=$revision" -t "$image" .
verify
