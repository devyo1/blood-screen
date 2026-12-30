#!/usr/bin/env bash
# Installs a pushed commit from GitHub into a new project and links it there. Installed packages are
# built differently from ones in the same workspace, so the other tests can't catch mistakes in this.
# Usage: bash tests/installed.sh COMMIT
set -eu
project=$(mktemp -d)
trap 'rm -rf "${project:?}"' EXIT
cd "$project"
printf 'Workspace {\n    members: ["."]\n    toolchain: "0.0.28"\n}\n' > workspace.blood
printf 'Package {\n    name: "consumer"\n    version: "0.1.0"\n    caps: [.Clock]\n}\n' > package.blood
cat > consumer.blood <<'B'
namespace consumer

test "the installed package links and works" {
    provide { screen.Fake } {
        screen.FakeControl.write("Hello", 10, 10)
        assert screen.take(.MainMonitor, .{})?.find_text("hello", .{})?.is_some()
    }
}
B
blood pkg add https://github.com/devyo1/blood-screen.git --rev="$1" --name=screen --caps=Clock --allow-ffi
blood test 'consumer.the installed package links and works'
