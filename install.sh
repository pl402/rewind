#!/usr/bin/env bash
#
# Installs rewind from this repository's GitHub releases.
#
#   curl -fsSL https://raw.githubusercontent.com/pl402/rewind/main/install.sh | bash
#   REWIND_VERSION=v0.1.0 bash install.sh     # pin a release tag
#   REWIND_REPO=owner/fork bash install.sh    # install from another repository
#   bash install.sh --uninstall
#
# The package format follows the distro: Arch and Omarchy build the PKGBUILD
# from source, Debian/Ubuntu and Fedora/RHEL install the release .deb/.rpm, and
# anything else gets the AppImage under ~/.local.

set -euo pipefail

REPO="${REWIND_REPO:-pl402/rewind}"
PINNED_VERSION="${REWIND_VERSION:-}"
MODE="install"

# AppImage installs live under ~/.local so they need no root. Package installs
# go to system paths and are removed by the package manager instead.
BIN_DIR="$HOME/.local/bin"
DESKTOP_DIR="$HOME/.local/share/applications"
ICON_DIR="$HOME/.local/share/icons/hicolor/scalable/apps"

OS_FAMILY=""
RELEASE_JSON=""
RELEASE_TAG=""
TMP_DIR=""

die() {
  echo "error: $*" >&2
  exit 1
}

info() {
  echo "==> $*"
}

usage() {
  cat <<EOF
Usage: install.sh [--uninstall]

Environment:
  REWIND_VERSION  release tag to install (default: latest release)
  REWIND_REPO     GitHub repository to install from (default: pl402/rewind)
EOF
}

detect_family() {
  [[ -r /etc/os-release ]] || die "/etc/os-release not found, cannot detect the distro"
  # shellcheck disable=SC1091
  . /etc/os-release
  # ID_LIKE is space-separated; padding both sides lets one pattern match any word.
  case " ${ID:-} ${ID_LIKE:-} " in
    *" arch "* | *" omarchy "*) OS_FAMILY="arch" ;;
    *" debian "* | *" ubuntu "*) OS_FAMILY="debian" ;;
    *" fedora "* | *" rhel "*) OS_FAMILY="fedora" ;;
    *) OS_FAMILY="other" ;;
  esac
}

confirm() {
  # Read from the terminal: when run through `curl | bash`, stdin is the script.
  local reply=""
  printf '%s [y/N] ' "$1" >&2
  if ! read -r reply </dev/tty; then
    die "cannot read a confirmation from the terminal; run the script interactively"
  fi
  [[ "$reply" =~ ^[yY]$ ]]
}

# Extracts a top-level string field of the release JSON. jq is used when present;
# the grep/sed fallback only needs to handle the flat fields read here.
json_string() {
  if command -v jq >/dev/null 2>&1; then
    jq -r --arg k "$1" '.[$k] // empty' <<<"$RELEASE_JSON"
  else
    grep -oE "\"$1\": *\"[^\"]*\"" <<<"$RELEASE_JSON" | head -n 1 \
      | sed -E 's/.*: *"([^"]*)"$/\1/' || true
  fi
}

# Prints the download URL of the first release asset whose name matches the
# regex $1, or nothing when there is no such asset.
asset_url() {
  if command -v jq >/dev/null 2>&1; then
    jq -r --arg re "$1" '.assets[] | select(.name | test($re)) | .browser_download_url' \
      <<<"$RELEASE_JSON" | head -n 1 || true
  else
    grep -oE 'https://[^"]+' <<<"$RELEASE_JSON" | grep -E "$1" | head -n 1 || true
  fi
}

fetch_release() {
  local url
  if [[ -n "$PINNED_VERSION" ]]; then
    url="https://api.github.com/repos/$REPO/releases/tags/$PINNED_VERSION"
  else
    url="https://api.github.com/repos/$REPO/releases/latest"
  fi
  info "Looking up the release in $REPO"
  RELEASE_JSON="$(curl -fsSL -H 'Accept: application/vnd.github+json' "$url")" \
    || die "no release found at $url (has a release been published?)"
  RELEASE_TAG="$(json_string tag_name)"
  [[ -n "$RELEASE_TAG" ]] || die "unexpected response from $url"
}

download() {
  # $1 = URL, $2 = destination file
  info "Downloading $(basename "$2")"
  curl -fL --progress-bar -o "$2" "$1" || die "download failed: $1"
}

install_arch() {
  # Prefer the official repositories when the package is there; otherwise build
  # the PKGBUILD from the repository, which is what makepkg is designed for.
  if pacman -Si rewind >/dev/null 2>&1; then
    info "Installing rewind from the official repositories"
    if sudo pacman -S --needed rewind; then
      return 0
    fi
    info "pacman failed, building from source instead"
  fi

  command -v makepkg >/dev/null 2>&1 || die "makepkg not found, install base-devel first"
  command -v git >/dev/null 2>&1 || die "git not found"
  info "Building the PKGBUILD from $REPO with makepkg"
  if [[ -n "$PINNED_VERSION" ]]; then
    git clone --depth 1 --branch "$PINNED_VERSION" \
      "https://github.com/$REPO.git" "$TMP_DIR/src"
  else
    git clone --depth 1 "https://github.com/$REPO.git" "$TMP_DIR/src"
  fi
  (cd "$TMP_DIR/src" && makepkg -si --noconfirm)
}

install_deb() {
  fetch_release
  local url file
  url="$(asset_url '\.deb$')"
  [[ -n "$url" ]] || die "release $RELEASE_TAG has no .deb asset"
  file="$TMP_DIR/$(basename "$url")"
  download "$url" "$file"
  info "Installing with apt (needs sudo)"
  # apt, not dpkg: it resolves the runtime dependencies the package declares.
  sudo apt-get install -y "$file"
}

install_rpm() {
  fetch_release
  local url file
  url="$(asset_url '\.rpm$')"
  [[ -n "$url" ]] || die "release $RELEASE_TAG has no .rpm asset"
  file="$TMP_DIR/$(basename "$url")"
  download "$url" "$file"
  info "Installing with dnf (needs sudo)"
  sudo dnf install -y "$file"
}

install_appimage() {
  [[ "$(uname -m)" == "x86_64" ]] || die "no prebuilt rewind for $(uname -m); build from source (see README)"
  fetch_release
  local url raw
  url="$(asset_url 'x86_64\.AppImage$')"
  [[ -n "$url" ]] || die "release $RELEASE_TAG has no AppImage asset"

  mkdir -p "$BIN_DIR" "$DESKTOP_DIR" "$ICON_DIR"
  download "$url" "$BIN_DIR/rewind"
  chmod +x "$BIN_DIR/rewind"

  # The desktop entry and icon are not inside the AppImage. They are taken from
  # the same tag as the binary so the three stay in sync.
  raw="https://raw.githubusercontent.com/$REPO/$RELEASE_TAG/share"
  download "$raw/rewind.desktop" "$TMP_DIR/rewind.desktop"
  download "$raw/rewind.svg" "$ICON_DIR/rewind.svg"
  # Launchers only search PATH, and ~/.local/bin is often not on it for them,
  # so Exec points at the binary directly.
  sed "s|^Exec=rewind|Exec=$BIN_DIR/rewind|" "$TMP_DIR/rewind.desktop" > "$DESKTOP_DIR/rewind.desktop"
  update-desktop-database "$DESKTOP_DIR" >/dev/null 2>&1 || true

  info "Installed AppImage $RELEASE_TAG to $BIN_DIR/rewind"
  case ":$PATH:" in
    *":$BIN_DIR:"*) ;;
    *) echo "note: $BIN_DIR is not in PATH; run it with the full path or add it to PATH" ;;
  esac
}

uninstall() {
  confirm "Remove rewind from this system?" || {
    info "Aborted, nothing was removed"
    return 0
  }

  # Only the package manager that matches the distro can own a package install;
  # the AppImage files are removed in every case, since either path may have been used.
  case "$OS_FAMILY" in
    arch)
      if pacman -Qi rewind >/dev/null 2>&1; then sudo pacman -R rewind; fi
      ;;
    debian)
      if dpkg -s rewind >/dev/null 2>&1; then sudo apt-get remove -y rewind; fi
      ;;
    fedora)
      if rpm -q rewind >/dev/null 2>&1; then sudo dnf remove -y rewind; fi
      ;;
  esac

  rm -f "$BIN_DIR/rewind" "$DESKTOP_DIR/rewind.desktop" "$ICON_DIR/rewind.svg"
  update-desktop-database "$DESKTOP_DIR" >/dev/null 2>&1 || true
  info "rewind removed. Your configuration in ~/.config/rewind was kept."
}

main() {
  case "${1:-}" in
    --uninstall) MODE="uninstall" ;;
    -h | --help)
      usage
      exit 0
      ;;
    "") ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac

  command -v curl >/dev/null 2>&1 || die "curl is required"
  detect_family
  TMP_DIR="$(mktemp -d)"
  trap 'rm -rf "$TMP_DIR"' EXIT

  if [[ "$MODE" == "uninstall" ]]; then
    uninstall
    exit 0
  fi

  info "Detected distro family: $OS_FAMILY"
  case "$OS_FAMILY" in
    arch) install_arch ;;
    debian) install_deb ;;
    fedora) install_rpm ;;
    *) install_appimage ;;
  esac
  info "Done. Launch rewind from your application menu or run: rewind"
}

main "$@"
