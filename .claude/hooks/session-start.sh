#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Cloud sessions: install what the CMake build and tests need (the newest
# CMake, FFTW, libsndfile, the newest LLVM release's clang++ with its sanitizer
# runtimes, latest stable Clang tools and ruff, and the LV2 headers, lilv and
# serdi; CI pins the LV2 dependencies), start installing the plug-in host
# tests' tools, and install the pre-commit Git hook so every commit runs the
# lint checks, formatting included. What it installed and every step that
# failed go to ~/.cache/convolver-setup.txt, which agents read before building.
# Local machines are left alone (CONTRIBUTING.md, "Lint checks").
set -euo pipefail
[ "${CLAUDE_CODE_REMOTE:-}" = "true" ] || exit 0
[ "$(uname -s)" = "Linux" ] || exit 0

status="${HOME}/.cache/convolver-setup.txt"
mkdir -p "$(dirname "$status")"
printf 'Convolver cloud setup, %s (.claude/hooks/session-start.sh)\n' "$(date -u '+%Y-%m-%d %H:%M UTC')" > "$status"

# A failed step warns on standard error and in the status file, where the
# session's agent reads it; the session itself still starts.
warn() {
  echo "$*" >&2
  echo "FAILED: $*" >> "$status"
}

install_build_tools() {
  command -v apt-get >/dev/null || return 0
  if command -v cmake >/dev/null && [ -f /usr/include/fftw3.h ] && [ -f /usr/include/sndfile.h ] &&
     [ -f /usr/include/lilv-0/lilv/lilv.h ] && command -v lv2info >/dev/null && command -v serdi >/dev/null &&
     ls /usr/lib/llvm-*/lib/clang/*/lib/linux/libclang_rt.asan-x86_64.a >/dev/null 2>&1; then
    return 0
  fi
  ver=$(clang++ --version 2>/dev/null | sed -n 's/.*clang version \([0-9]*\).*/\1/p' | head -1 || true)
  ver=${ver:-18}
  SUDO=""; [ "$(id -u)" = 0 ] || SUDO="sudo"
  pkgs=(cmake libfftw3-dev libsndfile1-dev "libclang-rt-${ver}-dev")
  # serdi (a Turtle parser) also lets plugins.presets check LV2 preset syntax.
  lv2_pkgs=(lv2-dev liblilv-dev lilv-utils serdi)
  $SUDO apt-get install -y "${pkgs[@]}" >/dev/null 2>&1 || {
    $SUDO apt-get update -qq >/dev/null 2>&1
    $SUDO apt-get install -y "${pkgs[@]}" >/dev/null 2>&1
  } || warn "Could not install: ${pkgs[*]}; the CMake build or sanitizer tests may fail."
  # Separate, so a missing LV2 package cannot stop the core tools installing.
  $SUDO apt-get install -y "${lv2_pkgs[@]}" >/dev/null 2>&1 ||
    warn "Could not install: ${lv2_pkgs[*]}; LV2 work needs them."
}

# The newest CMake release, from PyPI, linked as cmake, ctest and cpack in
# /usr/local/bin ahead of Ubuntu's older CMake, which stays in use if the
# download fails.
install_newest_cmake() {
  local venv="${HOME}/.cache/convolver-cmake" bin=/usr/local/bin SUDO="" tool
  [ "$(id -u)" = 0 ] || SUDO="sudo"
  if ! { { [ -x "${venv}/bin/python" ] || python3 -m venv "$venv"; } &&
         "${venv}/bin/python" -m pip install -q --upgrade cmake; } >/dev/null 2>&1; then
    warn "Could not install the newest CMake from PyPI; using $(cmake --version 2>/dev/null | head -1 || echo 'no CMake')."
    return 0
  fi
  for tool in cmake ctest cpack; do
    $SUDO ln -sf "${venv}/bin/${tool}" "${bin}/${tool}" || {
      warn "Could not link ${bin}/${tool}; using $(command -v "$tool" || echo "no ${tool}")."
      return 0
    }
  done
  "${bin}/cmake" --version | head -1
}

# The newest formal LLVM release from apt.llvm.org, as CI's newest-compiler
# action installs it, linked as clang and clang++ in /usr/local/bin so the
# documented `-DCMAKE_CXX_COMPILER=clang++` uses it. The network must allow
# apt.llvm.org; if the install fails, the image's Clang stays in use.
install_newest_clang() {
  command -v apt-get >/dev/null || return 0
  local llvm_root=/usr/lib bin=/usr/local/bin major codename key suite SUDO=""
  [ "$(id -u)" = 0 ] || SUDO="sudo"
  major=$(git ls-remote --tags --refs https://github.com/llvm/llvm-project 'llvmorg-*' |
    sed -n 's|.*refs/tags/llvmorg-\([0-9]*\)\.[0-9]*\.[0-9]*$|\1|p' | sort -n | tail -1) || major=
  if [ -z "$major" ]; then
    warn "Could not find the newest LLVM release; using the image's Clang."
    return 0
  fi
  if [ ! -x "${llvm_root}/llvm-${major}/bin/clang++" ]; then
    # shellcheck source=/dev/null
    codename=$(. /etc/os-release && echo "$VERSION_CODENAME")
    suite="llvm-toolchain-${codename}-${major}"
    # Download the key first, so a blocked host changes nothing on the machine.
    if ! key=$(curl -fsSL --retry 2 --max-time 60 https://apt.llvm.org/llvm-snapshot.gpg.key) ||
       ! { $SUDO install -d -m 0755 /etc/apt/keyrings &&
           printf '%s\n' "$key" | $SUDO tee /etc/apt/keyrings/apt.llvm.org.asc >/dev/null &&
           echo "deb [signed-by=/etc/apt/keyrings/apt.llvm.org.asc] https://apt.llvm.org/${codename}/ ${suite} main" |
             $SUDO tee /etc/apt/sources.list.d/apt.llvm.org.list >/dev/null &&
           $SUDO apt-get update -qq -o Dir::Etc::sourcelist=sources.list.d/apt.llvm.org.list \
             -o Dir::Etc::sourceparts=- -o APT::Get::List-Cleanup=0 >/dev/null 2>&1 &&
           $SUDO apt-get install -y --no-install-recommends \
             "clang-${major}" "llvm-${major}" "libclang-rt-${major}-dev" >/dev/null 2>&1; }; then
      warn "Could not install LLVM ${major} from apt.llvm.org (the network must allow it);" \
        "using the image's Clang $(clang++ -dumpversion 2>/dev/null || echo '(none)')."
      return 0
    fi
  fi
  local tool
  for tool in clang clang++ llvm-symbolizer; do
    $SUDO ln -sf "${llvm_root}/llvm-${major}/bin/${tool}" "${bin}/${tool}" || {
      warn "Could not link ${bin}/${tool}; using $(command -v "$tool" || echo "no ${tool}")."
      return 0
    }
  done
  "${bin}/clang++" --version | head -1
}

# What makes a rebuild fast (docs/develop/build.md#faster-rebuilds): LLVM's
# linker, from the same release as clang++, and a compiler cache. A failure
# leaves builds as they were without the two options, so it only warns.
install_build_speedups() {
  command -v apt-get >/dev/null || return 0
  local major SUDO=""
  [ "$(id -u)" = 0 ] || SUDO="sudo"
  major=$(clang++ -dumpversion 2>/dev/null | cut -d. -f1) || major=
  if ! command -v ccache >/dev/null || ! clang++ -print-prog-name=ld.lld | grep -q /; then
    $SUDO apt-get install -y --no-install-recommends ccache "lld-${major:-18}" >/dev/null 2>&1 || {
      warn "Could not install ccache and LLD; leave out the faster-rebuild options (docs/develop/build.md)."
      return 0
    }
  fi
  # Share the cache between worktrees: paths count from each build folder.
  mkdir -p "${HOME}/.config/ccache"
  printf 'base_dir = /\nhash_dir = false\n' > "${HOME}/.config/ccache/ccache.conf"
  echo "Faster rebuilds: add -DCMAKE_LINKER_TYPE=LLD -DCMAKE_CXX_COMPILER_LAUNCHER=ccache" >> "$status"
}

# Pedalboard loads the Release bundle in a separate Python environment.
install_pedalboard() {
  local venv="${HOME}/.cache/convolver-pedalboard"
  if { [ -x "${venv}/bin/python" ] || python3 -m venv "$venv"; } &&
     "${venv}/bin/python" -m pip install -q --only-binary=:all: --upgrade pedalboard numpy; then
    echo "For vst3.pedalboard configure with -DPython3_EXECUTABLE=${venv}/bin/python" >> "$status"
  else
    warn "Could not install Pedalboard and NumPy. The optional vst3.pedalboard test may skip."
  fi
}

# The plug-in host tests' tools: xvfb and ALSA for pluginval (JUCE needs an X
# server), and Qt 6 and GTK 4 with the X11 test tools for the Linux window prototype
# (PLUG-112). They install in the background. The Ardour test needs Ardour's
# newest release, which no package has: a session that needs it builds it
# (about 20 minutes; docs/develop/plugin-testing.md#ardour-headless).
install_host_test_tools() {
  command -v apt-get >/dev/null || return 0
  if command -v xvfb-run >/dev/null && command -v xdotool >/dev/null &&
     dpkg -s qt6-base-dev >/dev/null 2>&1 && dpkg -s libgtk-4-dev >/dev/null 2>&1; then
    return 0
  fi
  SUDO=""; [ "$(id -u)" = 0 ] || SUDO="sudo"
  # As install_build_tools does, refresh stale package lists once if the
  # install fails. The outcome goes to /tmp/convolver-host-test-tools.log.
  nohup $SUDO bash -c '
    install() {
      DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        -o DPkg::Lock::Timeout=300 xvfb libasound2t64
    }
    # The Linux window prototype (PLUG-112): its Qt 6 and GTK 4 faces, and
    # what their test in a real X11 window uses. Separate, so that neither
    # set stops the other.
    window() {
      DEBIAN_FRONTEND=noninteractive apt-get install -y -o DPkg::Lock::Timeout=300 \
        qt6-base-dev qt6-gtk-platformtheme libgtk-4-dev libx11-dev libx11-xcb-dev \
        openbox mutter xdotool x11-utils x11-xserver-utils dbus at-spi2-core python3-gi \
        gir1.2-atspi-2.0 imagemagick fonts-noto-core
    }
    install || { apt-get update -qq -o DPkg::Lock::Timeout=300 && install; } ||
      echo "Could not install xvfb and ALSA; the pluginval tests need them." >&2
    window || { apt-get update -qq -o DPkg::Lock::Timeout=300 && window; } ||
      echo "Could not install Qt 6, GTK 4 and the X11 test tools; the Linux window prototype needs them." >&2' \
    >/tmp/convolver-host-test-tools.log 2>&1 </dev/null &
}

# The Git hook runs `pre-commit run` on the staged files before each commit,
# the same checks as the lint workflow. Hook environments are installed in the
# background so the first commit does not wait for the downloads.
install_lint_hook() {
  local venv="${HOME}/.cache/convolver-lint"
  if [ ! -x "${venv}/bin/pre-commit" ]; then
    if ! { python3 -m venv "$venv" && "${venv}/bin/python" -m pip install -q --upgrade pre-commit; } >/dev/null 2>&1; then
      warn "Could not install pre-commit; run the lint checks by hand (CONTRIBUTING.md)."
      return 0
    fi
  fi
  # Upgrade tools without letting a download failure disable the commit hook.
  if "${venv}/bin/python" -m pip install -q --upgrade clang-format clang-tidy ruff; then
    "${venv}/bin/clang-format" --version
    "${venv}/bin/clang-tidy" --version
    "${venv}/bin/ruff" --version
    # Refresh cached hook environments only when a formatter release changes.
    local formatter_version
    formatter_version=$("${venv}/bin/clang-format" --version; "${venv}/bin/ruff" --version)
    if [ ! -f "${venv}/formatter-version" ] || [ "$(cat "${venv}/formatter-version")" != "$formatter_version" ]; then
      if "${venv}/bin/pre-commit" clean; then
        printf '%s\n' "$formatter_version" > "${venv}/formatter-version"
      fi
    fi
  else
    warn "Could not update the Clang tools and ruff; retaining cached hooks, not latest-tool validation."
  fi
  cd "$(dirname "$0")/../.." || return 0
  if ! "${venv}/bin/pre-commit" install >/dev/null; then
    warn "Could not install the pre-commit Git hook; run 'pre-commit run --all-files' before each push."
    return 0
  fi
  nohup "${venv}/bin/pre-commit" install-hooks >/dev/null 2>&1 </dev/null &
}

# What the session builds and checks with, after every step has run.
report_tools() {
  local lint="${HOME}/.cache/convolver-lint/bin/pre-commit" result="Result: every step succeeded."
  if grep -q '^FAILED:' "$status"; then
    result="Result: some steps failed; each FAILED line says what is used instead or what will not work."
  fi
  {
    echo "clang++: $(clang++ --version 2>/dev/null | head -1 || echo missing)"
    echo "cmake: $(cmake --version 2>/dev/null | head -1 || echo missing)"
    if [ -x "$lint" ]; then echo "pre-commit: $lint"; else echo "pre-commit: missing"; fi
    echo "xvfb and the Linux window tools install in the background; their outcome: /tmp/convolver-host-test-tools.log"
    echo "Ardour test: build the newest Ardour first (docs/develop/plugin-testing.md#ardour-headless)"
    echo "$result"
  } >> "$status"
}

# No step may stop another or fail the session. The PyPI steps run beside
# apt's, which follow each other because apt takes one at a time. The host
# test tools come last: they stay in the background, and nothing waits for them.
{ install_newest_cmake || true; } &
{ install_pedalboard || true; } &
{ install_lint_hook || true; } &
install_build_tools || true
install_newest_clang || true
install_build_speedups || true
wait
install_host_test_tools || true
report_tools || true
