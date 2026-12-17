find_path(PSCM_CBLAS_INCLUDE_DIR cblas.h PATH_SUFFIXES openblas REQUIRED)
find_path(PSCM_LAPACKE_INCLUDE_DIR lapacke.h PATH_SUFFIXES openblas REQUIRED)
find_library(PSCM_LAPACKE_LIBRARY NAMES lapacke openblas REQUIRED)
find_library(PSCM_CBLAS_LIBRARY NAMES cblas openblas blas REQUIRED)

# Embed the same declaration pscm reads with -L, so an embedded VM needs no file resolver.
set(declaration "${PROJECT_SOURCE_DIR}/lib/plague/linalg.sld")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${declaration}")
file(READ "${declaration}" source)
string(REPLACE "\\" "\\\\" source "${source}")
string(REPLACE "\"" "\\\"" source "${source}")
string(REPLACE "\n" "\\n\"\n\"" source "${source}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/linalg-declaration.inc" CONTENT "\"${source}\"\n")

add_library(plague_scheme_linalg STATIC linalg.c)
target_include_directories(plague_scheme_linalg PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
    "${PSCM_CBLAS_INCLUDE_DIR}" "${PSCM_LAPACKE_INCLUDE_DIR}")
target_link_libraries(plague_scheme_linalg PUBLIC plague_scheme_embed
    PRIVATE "${PSCM_LAPACKE_LIBRARY}" "${PSCM_CBLAS_LIBRARY}")

function(add_plague_linalg_program target source)
    get_filename_component(source "${source}" ABSOLUTE)
    set(binding "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(libraries "${binding}/../../lib")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/${target}.c")
    add_custom_command(OUTPUT "${generated}"
        COMMAND pscm --host -L "${libraries}" -o "${generated}" "${source}"
        DEPENDS pscm "${source}" "${libraries}/plague/linalg.sld" ${ARGN} VERBATIM)
    add_executable(${target} "${generated}" "${binding}/compiled-main.c")
    target_link_libraries(${target} PRIVATE plague_scheme_linalg)
endfunction()
