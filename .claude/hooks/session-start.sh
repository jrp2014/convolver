#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Cloud sessions: install what the CMake build and tests need (CMake, FFTW,
# libsndfile, the newest LLVM release's clang++ with its sanitizer runtimes,
# latest stable Clang tools and ruff, and the LV2 headers, lilv and serdi; CI
# pins the LV2 dependencies), start
# installing the plug-in host tests' tools, and install the pre-commit Git
# hook so every commit runs the lint checks, formatting included. Local
# machines are left alone (CONTRIBUTING.md, "Lint checks").
set -euo pipefail
[ "${CLAUDE_CODE_REMOTE:-}" = "true" ] || exit 0
[ "$(uname -s)" = "Linux" ] || exit 0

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
  } || echo "Could not install: ${pkgs[*]}; the CMake build or sanitizer tests may fail." >&2
  # Separate, so a missing LV2 package cannot stop the core tools installing.
  $SUDO apt-get install -y "${lv2_pkgs[@]}" >/dev/null 2>&1 ||
    echo "Could not install: ${lv2_pkgs[*]}; LV2 work needs them." >&2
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
    echo "Could not find the newest LLVM release; using the image's Clang." >&2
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
      echo "Could not install LLVM ${major} from apt.llvm.org (the network must allow it);" \
        "using the image's Clang $(clang++ -dumpversion 2>/dev/null || echo '(none)')." >&2
      return 0
    fi
  fi
  local tool
  for tool in clang clang++ llvm-symbolizer; do
    $SUDO ln -sf "${llvm_root}/llvm-${major}/bin/${tool}" "${bin}/${tool}" || return 0
  done
  "${bin}/clang++" --version | head -1
}

# The plug-in host tests' tools: xvfb for pluginval (JUCE needs an X server)
# and Ardour's headless tools (the Ardour test of the LV2 and VST3 plug-ins). They are large and
# few changes need them, so they install in the background.
install_host_test_tools() {
  command -v apt-get >/dev/null || return 0
  if command -v xvfb-run >/dev/null && command -v ardour8-lua >/dev/null; then
    return 0
  fi
  SUDO=""; [ "$(id -u)" = 0 ] || SUDO="sudo"
  # As install_build_tools does, refresh stale package lists once if the
  # install fails. The outcome goes to /tmp/convolver-host-test-tools.log.
  nohup $SUDO bash -c '
    install() {
      DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        -o DPkg::Lock::Timeout=300 xvfb libasound2t64 ardour
    }
    install || { apt-get update -qq -o DPkg::Lock::Timeout=300 && install; } ||
      echo "Could not install xvfb and Ardour; the pluginval and Ardour tests need them." >&2' \
    >/tmp/convolver-host-test-tools.log 2>&1 </dev/null &
}

# The Git hook runs `pre-commit run` on the staged files before each commit,
# the same checks as the lint workflow. Hook environments are installed in the
# background so the first commit does not wait for the downloads.
install_lint_hook() {
  local venv="${HOME}/.cache/convolver-lint"
  if [ ! -x "${venv}/bin/pre-commit" ]; then
    if ! { python3 -m venv "$venv" && "${venv}/bin/python" -m pip install -q --upgrade pre-commit; } >/dev/null 2>&1; then
      echo "Could not install pre-commit; run the lint checks by hand (CONTRIBUTING.md)." >&2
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
    echo "Could not update the Clang tools and ruff; retaining cached hooks, not latest-tool validation." >&2
  fi
  cd "$(dirname "$0")/../.." || return 0
  if ! "${venv}/bin/pre-commit" install >/dev/null; then
    echo "Could not install the pre-commit Git hook; run 'pre-commit run --all-files' before each push." >&2
    return 0
  fi
  nohup "${venv}/bin/pre-commit" install-hooks >/dev/null 2>&1 </dev/null &
}

# No step may stop another or fail the session.
install_build_tools || true
install_newest_clang || true
install_host_test_tools || true
install_lint_hook || true
