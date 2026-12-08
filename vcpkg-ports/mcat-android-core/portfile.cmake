set(VCPKG_POLICY_EMPTY_INCLUDE_FOLDER enabled)

vcpkg_download_distfile(aar
    URLS "https://github.com/2dust/AndroidLibXrayLite/releases/download/v${VERSION}/libv2ray.aar"
    FILENAME "AndroidLibXrayLite-${VERSION}.aar"
    SHA512 efc2796bcc28091388dd05769270f096bea3deb9ba1ee22b5d46382922f88e1c60b0cd0b50e4736b3c0edbfc80e52b6ac5db21ff835c4479df2ba2f21ac964f6
)
vcpkg_download_distfile(license
    URLS "https://raw.githubusercontent.com/2dust/AndroidLibXrayLite/v${VERSION}/LICENSE"
    FILENAME "AndroidLibXrayLite-${VERSION}-LICENSE"
    SHA512 6a21e9f6706dacb99162dd4c70ec704e3fdf283b93ca2cc1521e08e55e0727db4c7384d027d54739f100cd26c8d3d5be717715c6b21086a9bb22efb893c34fcf
)
file(INSTALL "${aar}" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}" RENAME libv2ray.aar)
vcpkg_install_copyright(FILE_LIST "${license}")
