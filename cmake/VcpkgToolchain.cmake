# cmake/VcpkgToolchain.cmake — the toolchain shim the presets point at.
#
# WHY A SHIM. The presets used to name `$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake`
# directly, so configuring a FRESH clone or worktree failed unless VCPKG_ROOT happened to be
# exported in that shell — and the failure mode was a CMake error about an unreadable
# toolchain file, which says nothing about vcpkg. A toolchain file is the earliest hook CMake
# offers, so resolving the root here (and then including the real toolchain) is the only
# place a sensible default can be applied before anything else runs.
#
# Resolution order — most explicit first:
#   1. -DVCPKG_ROOT=...            (an explicit override always wins)
#   2. $ENV{VCPKG_ROOT}            (the documented convention; what RUN.md exports)
#   3. $ENV{VCPKG_INSTALLATION_ROOT} (GitHub-hosted runners pre-install vcpkg and set this)
#   4. ~/vcpkg, ~/.vcpkg, /opt/vcpkg, /usr/local/vcpkg  (conventional local checkouts)
# Nothing is guessed beyond those: a wrong vcpkg is worse than a clear error, so an
# unresolvable root fails here with the one instruction that fixes it.

if(NOT DEFINED VCPKG_ROOT OR VCPKG_ROOT STREQUAL "")
  foreach(_candidate
      "$ENV{VCPKG_ROOT}"
      "$ENV{VCPKG_INSTALLATION_ROOT}"
      "$ENV{HOME}/vcpkg"
      "$ENV{HOME}/.vcpkg"
      "/opt/vcpkg"
      "/usr/local/vcpkg")
    if(_candidate AND EXISTS "${_candidate}/scripts/buildsystems/vcpkg.cmake")
      set(VCPKG_ROOT "${_candidate}" CACHE PATH "vcpkg checkout used for the manifest deps")
      break()
    endif()
  endforeach()
endif()

if(NOT VCPKG_ROOT OR NOT EXISTS "${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
  message(FATAL_ERROR
    "No vcpkg checkout found. Clone it and either export VCPKG_ROOT or pass -DVCPKG_ROOT=<path>:\n"
    "  git clone https://github.com/microsoft/vcpkg.git \"$ENV{HOME}/vcpkg\"\n"
    "  \"$ENV{HOME}/vcpkg/bootstrap-vcpkg.sh\" -disableMetrics")
endif()

message(STATUS "vcpkg root: ${VCPKG_ROOT}")
include("${VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
