set(VCPKG_POLICY_EMPTY_INCLUDE_FOLDER enabled)

vcpkg_download_distfile(archive
    URLS "https://github.com/XTLS/Xray-core/releases/download/v${VERSION}/Xray-windows-64.zip"
    FILENAME "Xray-${VERSION}-windows-64.zip"
    SHA512 bd0792a946f2d65c3a01d411f85fa4437d2a11b6159da20b754f464545991a3ff07eac4828a92808f8a7a26495dd097cd3de7708688067d6b4955228a17c65a0
)
vcpkg_extract_source_archive(source ARCHIVE "${archive}" NO_REMOVE_ONE_LEVEL)
file(INSTALL
    "${source}/xray.exe"
    "${source}/wintun.dll"
    "${source}/geoip.dat"
    "${source}/geosite.dat"
    "${source}/LICENSE"
    "${source}/LICENSE-Wintun"
    DESTINATION "${CURRENT_PACKAGES_DIR}/tools/${PORT}"
)
vcpkg_install_copyright(FILE_LIST "${source}/LICENSE" "${source}/LICENSE-Wintun")
