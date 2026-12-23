# Makes a CPack run package one product (ADR-0203): DAI_PRODUCT, which the package presets set.
if(NOT DAI_PRODUCT MATCHES "^(manor|factory|engine)$")
    message(FATAL_ERROR "Say what to package: a package preset, or -D DAI_PRODUCT=manor, factory or engine")
endif()
if(DAI_PRODUCT STREQUAL "engine")
    set(dai_name "daidalos-engine-next")
else()
    set(dai_name "daidalos-${DAI_PRODUCT}")
endif()
set(CPACK_PACKAGE_FILE_NAME "${dai_name}-${CPACK_PACKAGE_VERSION}-${CPACK_DAI_SYSTEM}")
# Two CPack runs side by side unpack nothing over each other.
set(CPACK_TOPLEVEL_TAG "${CPACK_DAI_SYSTEM}-${DAI_PRODUCT}")
set(CPACK_TOPLEVEL_DIRECTORY
    "${CPACK_PACKAGE_DIRECTORY}/_CPack_Packages/${CPACK_TOPLEVEL_TAG}/${CPACK_GENERATOR}")
set(CPACK_TEMPORARY_DIRECTORY "${CPACK_TOPLEVEL_DIRECTORY}/${CPACK_PACKAGE_FILE_NAME}")
# The build's install rules, of this product only.
list(GET CPACK_INSTALL_CMAKE_PROJECTS 0 dai_build)
list(GET CPACK_INSTALL_CMAKE_PROJECTS 1 dai_project)
set(CPACK_INSTALL_CMAKE_PROJECTS "${dai_build};${dai_project};${DAI_PRODUCT};/")
