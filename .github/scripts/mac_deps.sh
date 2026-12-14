#!/bin/bash
set -e

if [ "$1" = "x86_64" ]; then
  export HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_UPGRADE=1 HOMEBREW_NO_INSTALLED_DEPENDENTS_CHECK=1
  missing=""
  for tool in automake:automake libtool:glibtoolize cmake:cmake wget:wget pkg-config:pkg-config gnu-tar:gtar ninja:ninja nasm:nasm; do
    command -v "${tool#*:}" >/dev/null || missing="$missing ${tool%%:*}"
  done
  echo "Missing:${missing:- none}"
  if [ -n "$missing" ]; then brew install $missing; fi
  cmake --version && ninja --version && nasm --version
  exit 0
fi

export HOMEBREW_NO_AUTO_UPDATE=1
brew install automake libtool cmake wget pkg-config gnu-tar ninja nasm meson || true
brew link --overwrite python@3.15 || true
brew link --overwrite meson ninja || true
meson --version && ninja --version && nasm --version
