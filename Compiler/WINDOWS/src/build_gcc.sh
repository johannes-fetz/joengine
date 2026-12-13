#!/bin/bash
#
# Build of the sh-elf-gcc compilers of the Jo Engine for Windows and Linux (GCC 16.2.0, binutils 2.42, C and C++,
# link time optimization). macOS: see Compiler/MACOS/build_toolchain.sh
#
# Runs on Linux (Ubuntu 24.04):
#   - Windows: a "Canadian cross" build, the compiler runs on Windows (i686-w64-mingw32, 32 bits, no DLL needed)
#   - Linux: built with "zig cc" for glibc 2.17, so it runs on almost every Linux distribution (x86-64)
#   Both make code for the Saturn (sh-elf, SH-2).
#
# Requirements (Ubuntu): gcc-mingw-w64-i686 g++-mingw-w64-i686 gcc g++ make texinfo flex bison libgmp-dev libmpfr-dev
# libmpc-dev binutils-source, zig 0.17, the sources of gcc 16.2.0 and of gmp, mpfr4, mpclib3
# (apt-get source gmp mpfr4 mpclib3)
#
# Usage: build_gcc.sh <directory of the sources> <work directory>
#   sources: gcc-16.2.0/, binutils-2.42/, gmp-6.3.0+dfsg/, mpfr4-4.2.1/, mpclib3-1.3.1/
#   output: <work>/windows and <work>/linux (the files to copy into Compiler/WINDOWS and Compiler/LINUX)
# The C library is the newlib of the engine (Compiler/WINDOWS/sh-elf: headers and libc.a, shared by every platform).
# The C++ standard library is built with it and goes into Compiler/WINDOWS/sh-elf too.
#
set -e
SRC=$(realpath "$1")
WORK=$(realpath "$2")
GCC_VERSION=16.2.0
GCC_SRC=$SRC/gcc-$GCC_VERSION
BINUTILS_SRC=$SRC/binutils-2.42
TARGET=sh-elf
WINDOWS_HOST=i686-w64-mingw32
LINUX_HOST=x86_64-linux-gnu
JOBS=$(nproc)
NATIVE=$WORK/native
JO_WINDOWS=$(dirname "$(realpath "$0")")/..
GCC_TARGET_OPTIONS="--target=$TARGET --enable-languages=c,c++ --disable-nls --disable-libssp --without-headers
    --with-newlib --enable-lto --disable-multilib --with-cpu=m2 --disable-shared --disable-threads
    --disable-libquadmath --disable-libgomp --disable-libatomic"
BINUTILS_OPTIONS="--target=$TARGET --disable-nls --disable-werror --disable-gdb --disable-gdbserver --disable-sim
    --disable-gprofng --enable-plugins"
mkdir -p "$WORK/build" "$WORK/bin"

# zig cc for Linux: the compilers only need glibc 2.17
printf '#!/bin/sh\nexec python3 -m ziglang cc -target %s.2.17 "$@"\n' $LINUX_HOST > "$WORK/bin/zig-cc"
# (a .c file compiled by the C++ compiler is C++, as with g++: libgcov-util.c)
cat > "$WORK/bin/zig-c++" << EOF
#!/bin/sh
c_file=0; compile=0
for a; do case "\$a" in *.c) c_file=1;; -c) compile=1;; esac; done
if [ \$c_file = 1 ] && [ \$compile = 1 ]; then set -- -x c++ "\$@"; fi
exec python3 -m ziglang c++ -target $LINUX_HOST.2.17 "\$@"
EOF
for tool in ar ranlib; do
    printf '#!/bin/sh\nexec python3 -m ziglang %s "$@"\n' $tool > "$WORK/bin/zig-$tool"
done
chmod +x "$WORK/bin/"zig-*
ZIG="CC=$WORK/bin/zig-cc CXX=$WORK/bin/zig-c++ AR=$WORK/bin/zig-ar RANLIB=$WORK/bin/zig-ranlib"

# The Debian gmp sources have no documentation
mkdir -p "$SRC/gmp-6.3.0+dfsg/doc"
[ -f "$SRC/gmp-6.3.0+dfsg/doc/Makefile.in" ] || printf 'all:\ninstall:\ncheck:\nclean:\ndistclean:\n' > "$SRC/gmp-6.3.0+dfsg/doc/Makefile.in"

# 1. gmp, mpfr, mpc for Windows and Linux (static)
build_gmp()
{
    local name=$1 deps=$2; shift 2
    [ -f "$deps/lib/libmpc.a" ] && return
    cd "$WORK/build" && rm -rf gmp-$name mpfr-$name mpc-$name && mkdir gmp-$name mpfr-$name mpc-$name
    (cd gmp-$name && "$SRC/gmp-6.3.0+dfsg/configure" "$@" --prefix="$deps" --disable-shared --enable-static --disable-assembly && make -j$JOBS && make install)
    (cd mpfr-$name && "$SRC/mpfr4-4.2.1/configure" "$@" --prefix="$deps" --with-gmp="$deps" --disable-shared --enable-static --disable-float128 && make -j$JOBS && make install)
    (cd mpc-$name && "$SRC/mpclib3-1.3.1/configure" "$@" --prefix="$deps" --with-gmp="$deps" --with-mpfr="$deps" --disable-shared --enable-static && make -j$JOBS && make install)
}
build_gmp windows "$WORK/deps-windows" --host=$WINDOWS_HOST
build_gmp linux "$WORK/deps-linux" --host=$LINUX_HOST --build=$LINUX_HOST $ZIG

# 2. binutils and gcc for this computer: needed to build the other compilers, libgcc and libstdc++
cd "$WORK/build" && rm -rf binutils-native gcc-native && mkdir binutils-native gcc-native
(cd binutils-native && "$BINUTILS_SRC/configure" $BINUTILS_OPTIONS --prefix="$NATIVE" && make -j$JOBS && make install)
export PATH="$NATIVE/bin:$PATH"
mkdir -p "$NATIVE/$TARGET/include" "$NATIVE/$TARGET/lib"
cp -r "$JO_WINDOWS/$TARGET/include/." "$NATIVE/$TARGET/include/"
rm -rf "$NATIVE/$TARGET/include/c++"
cp "$JO_WINDOWS/$TARGET/lib/libc.a" "$NATIVE/$TARGET/lib/"
cd gcc-native
"$GCC_SRC/configure" $GCC_TARGET_OPTIONS --prefix="$NATIVE" --disable-libstdcxx-pch --disable-libstdcxx-verbose \
    --disable-libstdcxx-threads --disable-libstdcxx-filesystem-ts --enable-libstdcxx-allocator=new \
    CFLAGS_FOR_TARGET="-O2" CXXFLAGS_FOR_TARGET="-O2 -ffunction-sections -fdata-sections"
make -j$JOBS all-gcc all-target-libgcc
make install-gcc install-target-libgcc

# 3. The C++ standard library (libstdc++: the templates of <vector>, <algorithm>...), built with the newlib of the engine
make -j$JOBS all-target-libstdc++-v3
make install-target-libstdc++-v3

# 4. binutils and gcc for Windows and Linux
build_host()
{
    local name=$1 host=$2 deps=$3 ldflags=$4 plugin_ldflags=$5; shift 5
    cd "$WORK/build" && rm -rf binutils-$name gcc-$name lto-plugin-$name && mkdir binutils-$name gcc-$name lto-plugin-$name
    (cd binutils-$name && "$BINUTILS_SRC/configure" $BINUTILS_OPTIONS --build=$LINUX_HOST --host=$host --prefix=/jo \
        --with-gmp="$deps" --with-mpfr="$deps" "$@" LDFLAGS="$ldflags" && make -j$JOBS && make install DESTDIR="$WORK/install-$name")
    cd gcc-$name
    "$GCC_SRC/configure" $GCC_TARGET_OPTIONS --build=$LINUX_HOST --host=$host --prefix=/jo --with-gmp="$deps" \
        --with-mpfr="$deps" --with-mpc="$deps" --disable-win32-registry --with-gnu-ld --with-gnu-as "$@" LDFLAGS="$ldflags"
    # The linker supports the plugins: the driver passes the LTO plugin to the linker. configure doesn't find it when
    # the compiler is built for another computer
    make -j$JOBS configure-gcc
    sed -i 's/^#define HAVE_LTO_PLUGIN 0$/#define HAVE_LTO_PLUGIN 2/' gcc/auto-host.h
    make -j$JOBS all-gcc
    cd ../lto-plugin-$name
    "$GCC_SRC/lto-plugin/configure" --build=$LINUX_HOST --host=$host --target=$TARGET --prefix=/jo --enable-shared \
        --disable-static --with-libiberty="$WORK/build/gcc-$name/libiberty" "$@" LDFLAGS="$plugin_ldflags"
    make -j$JOBS
}
# (the LTO plugin is a DLL: not -static)
build_host windows $WINDOWS_HOST "$WORK/deps-windows" "-static -static-libgcc -static-libstdc++" "-static-libgcc"
build_host linux $LINUX_HOST "$WORK/deps-linux" "" "" $ZIG

# 5. The files of Compiler/WINDOWS and Compiler/LINUX
LIBGCC=$NATIVE/lib/gcc/$TARGET/$GCC_VERSION
copy_host()
{
    local name=$1 exe=$2 strip=$3 plugin=$4
    local out=$WORK/$name gcc=$WORK/build/gcc-$name/gcc
    rm -rf "$out" && mkdir -p "$out/bin" "$out/$TARGET/bin" "$out/libexec/gcc/$TARGET/$GCC_VERSION" "$out/lib/gcc/$TARGET/$GCC_VERSION"
    $strip -o "$out/bin/$TARGET-gcc$exe" "$gcc/xgcc$exe"
    $strip -o "$out/bin/$TARGET-objcopy$exe" "$WORK/install-$name/jo/bin/$TARGET-objcopy$exe"
    for f in cc1 cc1plus lto1 lto-wrapper collect2; do
        $strip -o "$out/libexec/gcc/$TARGET/$GCC_VERSION/$f$exe" "$gcc/$f$exe"
    done
    $strip -o "$out/libexec/gcc/$TARGET/$GCC_VERSION/$plugin" "$WORK/build/lto-plugin-$name/.libs/$plugin"
    for f in ar as ld nm objcopy objdump ranlib readelf strip; do
        $strip -o "$out/$TARGET/bin/$f$exe" "$WORK/install-$name/jo/$TARGET/bin/$f$exe"
    done
    cp "$out/$TARGET/bin/ld$exe" "$out/$TARGET/bin/ld.bfd$exe"
    cp -r "$LIBGCC/include" "$LIBGCC/include-fixed" "$LIBGCC/libgcc.a" "$LIBGCC/libgcc-Os-4-200.a" \
        "$out/lib/gcc/$TARGET/$GCC_VERSION/"
}
copy_host windows .exe $WINDOWS_HOST-strip liblto_plugin.dll
copy_host linux "" strip liblto_plugin.so

# The C++ headers and library, for every platform, without the folders of headers that a Saturn game doesn't use
# (pstl stays: <algorithm>, <memory> and <numeric> include it)
OUT=$WORK/windows
mkdir -p "$OUT/$TARGET/include/c++" "$OUT/$TARGET/lib"
cp -r "$NATIVE/$TARGET/include/c++/$GCC_VERSION" "$OUT/$TARGET/include/c++/"
for d in ext/pb_ds parallel tr2 decimal experimental; do
    rm -rf "$OUT/$TARGET/include/c++/$GCC_VERSION/$d"
done
# (installed in the folder of the multilib m2: lib/!m2, the driver also looks in lib)
cp "$NATIVE/$TARGET/lib/!m2/libstdc++.a" "$OUT/$TARGET/lib/"
echo "Done: $WORK/windows $WORK/linux"
