#!/usr/bin/env bash
# Run in Git Bash or MSYS2 with UCRT64 GCC, NASM, pkgconf and binutils on PATH.
# See docs/Lite.md. The assembly and audio DSP optimizations stay enabled.
set -eu
script="$(realpath "$0")"
cd "$(dirname "$script")/../.build/lite-codecs"
base="$PWD"
deps="$(cygpath -am "$base/ucrt64")"
export PATH="$base/usr/bin:$PATH"
export PKG_CONFIG_LIBDIR="$deps/lib/pkgconfig"
export LC_ALL=C
unset PKG_CONFIG_PATH
mkdir -p build runtime/bin runtime/notices/libsoxr
# A single-threaded resampler avoids a second worker pool per audio track.
if [[ ! -f ucrt64/lib/libsoxr.a || ! -f soxr-build/install_manifest.txt ]]; then
    cmake -S soxr-0.1.3-Source -B soxr-build -G Ninja -DCMAKE_C_COMPILER=gcc \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$deps" \
        -DBUILD_SHARED_LIBS=OFF -DWITH_OPENMP=OFF -DWITH_LSR_BINDINGS=OFF -DWITH_DEV_TRACE=OFF \
        -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF -DCMAKE_C_FLAGS="-std=gnu17 -ffp-contract=off"
    cmake --build soxr-build --target install --parallel
fi
cp soxr-0.1.3-Source/{COPYING.LGPL,LICENCE,AUTHORS} runtime/notices/libsoxr/
cd build
src=../ffmpeg-8.1.4
# PCM and ADPCM come in many bit depths and byte orders.
pcm="$(sed -nE 's/^extern const FFCodec ff_((pcm|adpcm)_[a-z0-9_]+)_decoder;.*/\1/p' "$src/libavcodec/allcodecs.c" | grep -v '_at$' | paste -sd, -)"
decoders="aac,aac_latm,ac3,alac,als,amrnb,amrwb,apac,ape,aptx,aptx_hd,atrac1,atrac3,atrac3al,atrac3p,atrac3pal,atrac9,bonk,cook,dca,dolby_e,dsd_lsbf,dsd_msbf,dsd_lsbf_planar,dsd_msbf_planar,dst,eac3,flac,g723_1,g728,g729,gsm,gsm_ms,ilbc,mace3,mace6,mlp,mp1float,mp2float,mp3float,mp3adufloat,mp3on4float,mpc7,mpc8,nellymoser,opus,osq,qcelp,qdm2,qdmc,qoa,ra_144,ra_288,ralf,sbc,shorten,sipr,speex,tak,truehd,truespeech,tta,twinvq,vorbis,wavarc,wavpack,wmalossless,wmapro,wmav1,wmav2,wmavoice,xma1,xma2"
demuxers="aac,ac3,ac4,aiff,amr,amrnb,amrwb,apac,ape,asf,asf_o,au,avi,bonk,caf,dsf,dts,dtshd,eac3,flac,flv,live_flv,gsm,hls,iamf,iff,ilbc,ircam,loas,matroska,mlp,mov,mp3,mpc,mpc8,mpegps,mpegts,mpegtsraw,nistsphere,ogg,oma,osq,pcm_s16le,qcp,qoa,rm,rtp,rtsp,sbc,sdp,shorten,sox,spdif,tak,truehd,tta,voc,vqf,w64,wavarc,wav,wsd,wv,xwma"
parsers="aac,aac_latm,ac3,amr,cook,dca,dolby_e,flac,g723_1,g729,gsm,mlp,mpegaudio,opus,sbc,sipr,tak,vorbis,xma"

if [[ ! -f ffbuild/config.mak || "$script" -nt ffbuild/config.mak ]]; then
    bash "$src/configure" --prefix=../runtime --target-os=mingw32 --arch=x86_64 --enable-version3 \
        --enable-shared --disable-static --disable-programs --disable-doc --disable-debug \
        --disable-avdevice --disable-avfilter --disable-swscale \
        --disable-autodetect --disable-everything --disable-pthreads --enable-w32threads \
        --enable-network --enable-schannel --enable-zlib \
        --enable-libsoxr --enable-libmp3lame --enable-libopus --enable-libvorbis \
        --enable-protocol=file,http,https,tcp,tls,udp,rtp,crypto,icecast \
        --enable-demuxer="$demuxers" --enable-parser="$parsers" \
        --enable-decoder="$decoders,$pcm" --enable-encoder=aac,alac,flac,libmp3lame,libopus,libvorbis \
        --enable-muxer=flac,ipod,mp3,opus,ogg --enable-bsf=aac_adtstoasc,mp3_header_decompress \
        --pkg-config=pkgconf --pkg-config-flags="--static --define-prefix" \
        --extra-cflags="-I../ucrt64/include -ffunction-sections -fdata-sections" --optflags=-Os \
        --extra-ldflags="-L../ucrt64/lib -static-libgcc -Wl,--gc-sections" \
        --extra-libs="-Wl,-Bstatic -lwinpthread -Wl,-Bdynamic"
fi
make -j"${1:-12}"
make install-libs
cp ../ucrt64/bin/libwebpdecoder-3.dll ../runtime/bin/
cp -R ../ucrt64/share/licenses/. ../runtime/notices/
cp "$src/COPYING.LGPLv2.1" ../runtime/notices/FFmpeg-LGPL-2.1.txt
cp "$src/COPYING.LGPLv3" ../runtime/notices/FFmpeg-LGPL-3.txt
for dll in ../runtime/bin/*.dll; do
    echo "$dll"
    imports="$(objdump -p "$dll" | grep 'DLL Name' | grep -vi 'api-ms-win')"
    echo "$imports"
    if echo "$imports" | grep -Eiq 'libwinpthread|libgcc_s|libgomp|msys-'; then
        echo "Unexpected build-machine dependency in $dll" >&2
        exit 1
    fi
done
