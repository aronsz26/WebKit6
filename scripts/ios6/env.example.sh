# copy to env.sh, fill in the paths, then: . env.sh
export WEBKIT6_ROOT=$HOME/webkit6             # everything built lands in here, keep this checkout inside it
export WEBKIT6_LD_HOST=user@linuxbox          # linux machine with theos, reached over ssh, links the armv7 binary
export WEBKIT6_LD='~/theos/toolchain/linux/iphone/bin/ld'

export WEBSIX_TC=$WEBKIT6_ROOT/tc             # clang, clang++, ld, lipo, ldid, strip, libtool, llvm-ar, llvm-nm, llvm-ranlib
export WEBSIX_SDK_V7=$WEBKIT6_ROOT/sdk/iPhoneOS6.1.sdk
export WEBSIX_SDK_V64=$WEBKIT6_ROOT/sdk/none  # not used, armv7 only
export PATH=$WEBSIX_TC:$PATH

W=$WEBKIT6_ROOT/work
export WEBSIX_CORE_SOURCES=$W/sources WEBSIX_CORE_CACHE=$W/cache WEBSIX_WEB_CACHE=$W/cache
export WEBSIX_CORE_DEPS=$W/deps WEBSIX_CORE_TOOLS=$W/deps/host/tools WEBSIX_TOOLS_BUILD=$W/tools-build
export WEBSIX_TEXT_BUILD=$W/text-build WEBSIX_WEB_DEPS_BUILD=$W/web-build WEBSIX_WEBCORE_IOS_BUILD=$W/webcore
export WEBSIX_CORE_JOBS=8 WEBSIX_FETCH_JOBS=8
export WEBSIX_SLICES=armv7 WEBSIX_WEB_DEPS_ARCHES=armv7
export WEBSIX_WEBGL=OFF WEBSIX_JXL=OFF WEBSIX_MALLOC=mimalloc
