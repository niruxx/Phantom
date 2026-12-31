# Local checkout build. Run makepkg in the project root.
pkgname=phantom-displays
pkgver=2026.12
pkgrel=1
pkgdesc='Native virtual display manager for Plasma Wayland'
arch=('x86_64')
license=('LicenseRef-Unknown' 'LGPL-2.1-or-later' 'MIT')
depends=('qt6-base' 'qt6-svg' 'libkscreen' 'kwin' 'wayland' 'pipewire' 'gcc-libs' 'glibc')
makedepends=('cmake' 'ninja' 'pkgconf')
build() {
    cmake -S "$startdir" -B "$srcdir/build" -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=None
    cmake --build "$srcdir/build"
}
check() {
    ctest --test-dir "$srcdir/build" --output-on-failure
}
package() {
    DESTDIR="$pkgdir" cmake --install "$srcdir/build"
    install -Dm644 "$startdir"/{screencast,presentation-time,xdg-shell}.xml \
        -t "$pkgdir/usr/share/licenses/$pkgname"
}
