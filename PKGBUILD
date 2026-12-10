# Maintainer: Elias Portugal
#
# Arch/Omarchy package. On Omarchy this file must be copied to
# omarchy-pkgs/pkgbuilds/rewind/PKGBUILD to be published there; this copy in the
# repository is the one that gets tested against the tagged source.

pkgname=rewind
pkgver=0.1.0
pkgrel=1
pkgdesc="Time Machine-style explorer for Restic backups"
arch=('x86_64')
url="https://github.com/pl402/rewind"
license=('MIT')
# qt6-svg provides the SVG image plugin the icon set is rendered with.
depends=('qt6-base' 'qt6-declarative' 'qt6-svg' 'restic' 'rsync' 'openssh' 'xdg-desktop-portal')
makedepends=('cmake' 'git')
# dbus-run-session is only needed by the optional check() below.
checkdepends=('qt6-base' 'dbus')
source=("git+$url.git#tag=v$pkgver")
sha256sums=('SKIP')

# makepkg runs every function from $srcdir, not from the checkout, so each
# step enters the checkout explicitly.

build() {
  cd "$srcdir/$pkgname"
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
  cmake --build build
}

# Left disabled: the suite runs Qt Quick offscreen and uses the DBus module,
# so it needs a session bus. Enable it only once it passes in a clean chroot,
# because a failing check() would block every install from source.
# check() {
#   cd "$srcdir/$pkgname"
#   QT_QPA_PLATFORM=offscreen dbus-run-session -- ctest --test-dir build --output-on-failure
# }

package() {
  cd "$srcdir/$pkgname"
  # The prefix is baked in at configure time, so DESTDIR only redirects the
  # files into the package tree and the paths stay /usr/bin, /usr/share, ...
  DESTDIR="$pkgdir" cmake --install build
}
