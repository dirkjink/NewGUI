# The port of the vcpkg baseline (ports/plutovg), with NewGUI's patches
# far-coordinates.patch, font-cache-lock.patch and bounded-dashes.patch;
# drop the overlay once plutovg has the fixes.

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO sammycage/plutovg
    REF "v${VERSION}"
    SHA512 57349751bfc9020e63042f472d828ddc509f724d0c82cdaf34e2047f6333de192c5a4cc6aed376e98a000bd68b3b05f1c00ca84bf7163a16c6c2860bc33fb8d0
    HEAD_REF main
    PATCHES
        # coordinates, stroke widths and miter limits far beyond any surface
        # overflowed the fixed-point conversion and, with 32-bit long, the
        # rasterizer (found by NewGUI's defect analysis, finding 18)
        far-coordinates.patch
        # without C11 threads (macOS) the font cache's lock did nothing
        # (open question Q5 of NewGUI's defect analysis)
        font-cache-lock.patch
        # a long or finely dashed stroke took gigabytes and crashed: dashes
        # only where they can be seen, at most 100 000 of them
        # (sammycage/plutovg#98, found by the fuzz target VectorIcon)
        bounded-dashes.patch
)

vcpkg_check_features(OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    INVERTED_FEATURES
        font-face-cache        PLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DPLUTOVG_BUILD_EXAMPLES=OFF
        ${FEATURE_OPTIONS}
)
vcpkg_cmake_install()
vcpkg_copy_pdbs()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/plutovg)
vcpkg_fixup_pkgconfig()

if(VCPKG_LIBRARY_LINKAGE STREQUAL "static")
    vcpkg_replace_string("${CURRENT_PACKAGES_DIR}/include/plutovg/plutovg.h" "defined(PLUTOVG_BUILD_STATIC)" "1")
endif()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
