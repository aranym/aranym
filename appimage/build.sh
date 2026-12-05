
top_srcdir=${top_srcdir:-`cd ..; pwd`}

GLIBC_NEEDED=2.11
STATIC_FILES=${top_srcdir}/appimage

case $CPU_TYPE in
	x86_64) ARCH=x86_64 ;;
	i[3456]86) ARCH=i686 ;;
	aarch64 | arm64) ARCH=aarch64 ;;
	arm*) ARCH=armhf ;;
	*) echo "unsupported architecture $CPU_TYPE for AppImage" >&2; exit 1 ;;
esac

. ${top_srcdir}/appimage/functions.sh


for EXE in aranym aranym-mmu aranym-jit
do
	case $EXE in
		aranym-mmu) APP="ARAnyM-MMU" ;;
		aranym-jit) APP="ARAnyM-JIT" ;;
		*) APP="ARAnyM" ;;
	esac
	LOWERAPP="$EXE"
	
	test -x "$BUILDROOT/usr/bin/$EXE" || continue
	
	rm -rf "$APP.AppDir"
	mkdir -p "$APP.AppDir/usr"

	cd "./$APP.AppDir/"

	cp -a "$BUILDROOT/." .
	rm -f usr/bin/aranym*
	cp -a "$BUILDROOT/usr/bin/$EXE" usr/bin
	
	get_desktop
	get_icon
	get_apprun
	test -x ./AppRun || exit 1
	copy_deps
	delete_blacklisted
	move_lib
	
	patch_usr
	
	# no point in making aratapif suid root here: AppImages are
	# mounted nosuid, so it would not get root privileges anyway
	
	get_desktopintegration "$LOWERAPP"

# Go out of AppImage
	cd ..

	# VERSION_SUFFIX ("-dev") and SNAPSHOT_ID (the short commit id)
	# mark snapshot builds
	# (arch right after the name, so that the update pattern below
	# for ARAnyM does not also match ARAnyM-MMU or ARAnyM-JIT)
	APPNAME=`echo $APP | tr ' ' '_'`-${ARCH}
	APPIMAGE=${APPNAME}-${VERSION}${VERSION_SUFFIX}${SNAPSHOT_ID:+-$SNAPSHOT_ID}.AppImage
	# AppImageUpdate looks for the newest file matching this name in
	# the GitHub release given by UPDATE_RELEASE (if set)
	if test -n "$UPDATE_REPO" && test -n "$UPDATE_RELEASE"; then
		UPDATE_INFO="gh-releases-zsync|${UPDATE_REPO%%/*}|${UPDATE_REPO#*/}|${UPDATE_RELEASE}|${APPNAME}-*.AppImage.zsync"
	else
		UPDATE_INFO=
	fi
	generate_type2_appimage
done	
