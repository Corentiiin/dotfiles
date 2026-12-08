#!/bin/sh
# Rebuilds yabai from source with the *.patch files of this folder (macOS 27
# support for the scripting addition), puts it in place of the Homebrew binary
# and restarts yabai. Run it again after every `brew upgrade yabai`.
# Undo: brew reinstall yabai, then sudo yabai --uninstall-sa
#
# The patches are written against the upstream commit below. When upstream
# moves on, `git apply` may refuse them: then try YABAI_COMMIT=<newer commit>,
# or drop the patch once upstream supports macOS 27 itself.
set -eu

commit=${YABAI_COMMIT:-b96339d1f8c2bbb45387154da830e96c987a116c}
here=$(cd "$(dirname "$0")" && pwd)
binary="$(brew --prefix yabai)/bin/yabai"

build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT

echo "Building yabai at ${commit%"${commit#???????}"} with: $(cd "$here" && ls *.patch | tr '\n' ' ')"
git init --quiet "$build/src"
git -C "$build/src" fetch --quiet --depth 1 https://github.com/asmvik/yabai.git "$commit"
git -c advice.detachedHead=false -C "$build/src" checkout --quiet FETCH_HEAD
for patch in "$here"/*.patch; do
  git -C "$build/src" apply "$patch"
done
make -C "$build/src" install >/dev/null

# The Homebrew binary is read-only. Ad-hoc signed with yabai's own identifier,
# like the Homebrew build.
chmod u+w "$binary"
cp "$build/src/bin/yabai" "$binary"
codesign --force --sign - --identifier com.asmvik.yabai "$binary" 2>/dev/null
chmod 555 "$binary"
echo "Installed: $binary"

# yabai only compares the version number of the installed scripting addition:
# remove it so that --load-sa installs the payload of this build.
echo "Removing the installed scripting addition and updating the sudoers rule (password needed)"
sudo "$binary" --uninstall-sa
echo "$(whoami) ALL=(root) NOPASSWD: sha256:$(shasum -a 256 "$binary" | cut -d " " -f 1) $(which yabai) --load-sa" | sudo tee /private/etc/sudoers.d/yabai >/dev/null

cat <<'EOF'

The new binary has a new signature, so macOS no longer trusts the old one:
  System Settings > Privacy & Security > Accessibility
  remove yabai with "-", add it again with "+" (Cmd+Shift+G, /opt/homebrew/bin/yabai)
EOF
printf 'Press Enter once yabai is checked again... '
read -r _

launchctl kickstart -k "gui/$(id -u)/com.asmvik.yabai"
echo "Done: yabai restarted, the scripting addition loads from yabairc"
